// Engine: frame protocol, events, component rendering, UI, pause/resume and GPU context restore.
#include "TestFramework.h"

#include "vayu/audio/AudioDevice.h"
#include "vayu/engine/Engine.h"
#include "vayu/engine/RenderComponents.h"
#include "vayu/engine/Ui.h"
#include "vayu/gfx/SoftwareDevice.h"
#include "vayu/scene/SceneGraph.h"

#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <vector>

using namespace vayu;

namespace {

constexpr u32 kW = 100;
constexpr u32 kH = 50;
constexpr u32 kRed = 0xFF0000FFu;  // packed RGBA8: red lives in the low byte
constexpr u32 kGreen = 0xFF00FF00u;
constexpr u32 kBlue = 0xFFFF0000u;
constexpr f64 kFrame = 1.0 / 60.0;

class ScriptedGame final : public Game {
public:
    std::vector<std::string> calls;
    std::function<void(Engine&)> initHook, updateHook, renderHook;
    std::function<bool(Engine&)> backHook;
    bool initResult = true;
    int fixedSteps = 0, updates = 0, renders = 0, resizes = 0, restores = 0, pauses = 0, resumes = 0, shutdowns = 0;
    f32 lastFixedDt = 0.0f;
    f32 lastUpdateDt = 0.0f;
    f32 lastAlpha = -1.0f;
    u32 lastW = 0;
    u32 lastH = 0;

    bool onInit(Engine& e) override {
        calls.push_back("init");
        if (initHook) initHook(e);
        return initResult;
    }
    void onFixedUpdate(Engine&, f32 dt) override {
        calls.push_back("fixed");
        ++fixedSteps;
        lastFixedDt = dt;
    }
    void onUpdate(Engine& e, f32 dt) override {
        calls.push_back("update");
        ++updates;
        lastUpdateDt = dt;
        if (updateHook) updateHook(e);
    }
    void onRender(Engine& e, f32 alpha) override {
        calls.push_back("render");
        ++renders;
        lastAlpha = alpha;
        if (renderHook) renderHook(e);
    }
    void onResize(Engine&, u32 w, u32 h) override {
        calls.push_back("resize");
        ++resizes;
        lastW = w;
        lastH = h;
    }
    void onPause(Engine&) override { ++pauses; }
    void onResume(Engine&) override { ++resumes; }
    void onGraphicsRestored(Engine&) override { ++restores; }
    bool onBackPressed(Engine& e) override { return backHook ? backHook(e) : false; }
    void onShutdown(Engine&) override { ++shutdowns; }
};

struct Rig {
    gfx::SoftwareDevice device{kW, kH};
    MemoryFileSystem files;
    NullAudioDevice audioDevice;
    ScriptedGame game;
    Engine engine;

    explicit Rig(const EngineConfig& config = {}) : engine(config, device, files, &audioDevice) {}

    bool start() { return engine.init(game, kW, kH); }
    void tick(f64 dt = kFrame) { engine.tick(dt, kW, kH); }
    u32 pixel(u32 x, u32 y) const { return device.colorBuffer()[y * kW + x]; }
    u32 clear() const { return engine.config().clearColor.pack(); }
};

int count(const std::vector<std::string>& calls, const char* name) {
    int n = 0;
    for (const std::string& c : calls) n += (c == name) ? 1 : 0;
    return n;
}

Entity spawnSprite(World& world, Vec2 position, Vec2 size, const Color& color, i32 layer = 0) {
    const Entity e = world.create();
    Transform t;
    t.position = {position.x, position.y, 0.0f};
    world.add<Transform>(e, t);
    SpriteRenderer s;
    s.size = size;
    s.color = color;
    s.layer = layer;
    world.add<SpriteRenderer>(e, s);
    return e;
}

/// Camera that maps 1 world unit to 5 pixels on the 100x50 target (10 units tall, centred on 0,0).
void useTestCamera(Engine& e) {
    Camera2D cam;
    cam.viewHeight = 10.0f;
    cam.aspect = static_cast<f32>(kW) / static_cast<f32>(kH);
    e.renderer().setCamera(cam);
}

}  // namespace

// ============================================================================ lifecycle

TEST(Engine_InitRunsTheGameThenReportsTheSurface) {
    Rig rig;
    REQUIRE(rig.start());
    CHECK(rig.engine.initialized());
    REQUIRE(rig.game.calls.size() == 2u);
    CHECK(rig.game.calls[0] == "init");
    CHECK(rig.game.calls[1] == "resize");
    CHECK_EQ(rig.game.lastW, kW);
    CHECK_EQ(rig.game.lastH, kH);
    CHECK(!rig.start());  // a second init is refused
    CHECK_EQ(count(rig.game.calls, "init"), 1);
}

TEST(Engine_FailedGameInitAbortsStartupAndReleasesTheGpu) {
    Rig rig;
    rig.game.initResult = false;
    CHECK(!rig.start());
    CHECK(!rig.engine.initialized());
    CHECK_EQ(rig.game.shutdowns, 0);  // the game never came up, so it is not shut down either
    CHECK_EQ(rig.device.stats().textures, 0u);
    CHECK_EQ(rig.device.stats().buffers, 0u);
    rig.tick();  // ticking an engine that is not running is harmless
    CHECK_EQ(rig.game.updates, 0);
}

TEST(Engine_ShutdownReleasesEveryGpuResource) {
    Rig rig;
    REQUIRE(rig.start());
    const u8 white[16] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
    const Entity e = rig.engine.world().create();
    rig.engine.world().add<Transform>(e, Transform{});
    {
        SpriteRenderer s;
        s.texture = rig.engine.assets().createTexture(2, 2, white);
        rig.engine.world().add<SpriteRenderer>(e, s);
        MeshRenderer m;
        m.mesh = rig.engine.assets().createMesh(MeshData::cube());
        rig.engine.world().add<MeshRenderer>(e, m);
    }  // from here on the world holds the only references
    rig.tick();
    CHECK(rig.device.stats().textures > 0u);
    CHECK(rig.device.stats().buffers > 0u);

    rig.engine.shutdown();
    CHECK(!rig.engine.initialized());
    CHECK_EQ(rig.game.shutdowns, 1);
    CHECK_EQ(rig.device.stats().textures, 0u);
    CHECK_EQ(rig.device.stats().buffers, 0u);
    rig.engine.shutdown();  // idempotent
    CHECK_EQ(rig.game.shutdowns, 1);
}

// ============================================================================ frame protocol

TEST(Engine_FrameOrderIsFixedUpdateRender) {
    Rig rig;
    REQUIRE(rig.start());
    rig.game.calls.clear();
    rig.tick(kFrame * 1.01);
    REQUIRE(rig.game.calls.size() == 3u);
    CHECK(rig.game.calls[0] == "fixed");
    CHECK(rig.game.calls[1] == "update");
    CHECK(rig.game.calls[2] == "render");
}

TEST(Engine_RunsAFixedNumberOfStepsAndReportsTheLeftover) {
    Rig rig;
    REQUIRE(rig.start());
    rig.tick(0.0335);  // 2.01 steps of 1/60 s
    CHECK_EQ(rig.game.fixedSteps, 2);
    CHECK_NEAR(rig.game.lastFixedDt, 1.0 / 60.0, 1e-6);
    CHECK_NEAR(rig.game.lastUpdateDt, 0.0335, 1e-6);
    CHECK_NEAR(rig.game.lastAlpha, 0.01, 0.005);
    CHECK_NEAR(rig.engine.time(), 0.0335, 1e-9);
    CHECK_EQ(rig.engine.frameCount(), 1u);

    rig.tick(kFrame * 0.5);  // less than a step: no simulation, render still runs
    CHECK_EQ(rig.game.fixedSteps, 2);
    CHECK_EQ(rig.game.renders, 2);
}

TEST(Engine_ClampsLongFramesAndSpiralsNoFurtherThanTheStepLimit) {
    Rig rig;
    REQUIRE(rig.start());
    rig.tick(10.0);  // a long stall
    CHECK_NEAR(rig.game.lastUpdateDt, 0.25, 1e-6);
    CHECK_EQ(rig.game.fixedSteps, 5);  // maxStepsPerFrame
    CHECK_NEAR(rig.engine.time(), 0.25, 1e-9);

    const f64 before = rig.engine.time();
    rig.tick(-1.0);
    rig.tick(std::numeric_limits<f64>::quiet_NaN());
    CHECK_NEAR(rig.engine.time(), before, 1e-12);
    CHECK_EQ(rig.game.fixedSteps, 5);
    CHECK_EQ(rig.game.renders, 3);  // frames still render
}

TEST(Engine_ReportsSurfaceChangesOnce) {
    Rig rig;
    REQUIRE(rig.start());
    CHECK_EQ(rig.game.resizes, 1);
    rig.tick();
    rig.tick();
    CHECK_EQ(rig.game.resizes, 1);
    rig.engine.tick(kFrame, 60, 40);
    CHECK_EQ(rig.game.resizes, 2);
    CHECK_EQ(rig.game.lastW, 60u);
    CHECK_EQ(rig.game.lastH, 40u);
    CHECK_NEAR(rig.engine.screenSize().x, 60.0, 1e-6);
    rig.engine.tick(kFrame, 60, 40);
    CHECK_EQ(rig.game.resizes, 2);

    const int rendered = rig.game.renders;
    rig.engine.tick(kFrame, 0, 40);  // no drawable surface (Android: window not ready): skipped
    CHECK_EQ(rig.game.renders, rendered);
    CHECK_EQ(rig.game.resizes, 2);
}

TEST(Engine_PauseSuspendsTheFrameAndResumeDoesNotCatchUp) {
    Rig rig;
    REQUIRE(rig.start());
    rig.tick();
    CHECK(rig.audioDevice.running());

    rig.engine.pause();
    rig.engine.pause();  // repeated calls are ignored
    CHECK(rig.engine.paused());
    CHECK_EQ(rig.game.pauses, 1);
    CHECK(!rig.audioDevice.running());
    const int updates = rig.game.updates;
    rig.tick();
    rig.tick();
    CHECK_EQ(rig.game.updates, updates);  // nothing runs while paused

    rig.engine.resume();
    CHECK(!rig.engine.paused());
    CHECK_EQ(rig.game.resumes, 1);
    CHECK(rig.audioDevice.running());
    const int steps = rig.game.fixedSteps;
    rig.tick(0.0);  // the time spent in the background is not simulated
    CHECK_EQ(rig.game.fixedSteps, steps);
    CHECK_EQ(rig.game.updates, updates + 1);
}

TEST(Engine_BackKeyQuitsUnlessTheGameHandlesIt) {
    Rig rig;
    REQUIRE(rig.start());
    bool handled = true;
    rig.game.backHook = [&](Engine&) { return handled; };
    rig.engine.key(KeyCode::Back, true);
    CHECK(!rig.engine.quitRequested());
    handled = false;
    rig.engine.key(KeyCode::Back, false);  // key release never counts
    CHECK(!rig.engine.quitRequested());
    rig.engine.key(KeyCode::Back, true);
    CHECK(rig.engine.quitRequested());
}

// ============================================================================ rendering

TEST(Engine_RenderCallbackDrawsIntoTheFrame) {
    Rig rig;
    REQUIRE(rig.start());
    rig.game.renderHook = [](Engine& e) {
        useTestCamera(e);
        e.renderer().drawQuad({0.0f, 0.0f}, {4.0f, 4.0f}, 0.0f, Color(0.0f, 1.0f, 0.0f, 1.0f));
    };
    rig.tick();
    CHECK_EQ(rig.pixel(50, 25), kGreen);
    CHECK_EQ(rig.pixel(2, 2), rig.clear());
    CHECK_EQ(rig.pixel(97, 47), rig.clear());
}

TEST(Engine_SpriteComponentsFollowTheirParentsAndScale) {
    Rig rig;
    REQUIRE(rig.start());
    World& w = rig.engine.world();
    const Entity parent = spawnSprite(w, {-2.0f, 0.0f}, {2.0f, 2.0f}, Color(1.0f, 0.0f, 0.0f, 1.0f));
    const Entity child = spawnSprite(w, {4.0f, 0.0f}, {2.0f, 2.0f}, Color(0.0f, 1.0f, 0.0f, 1.0f));
    REQUIRE(scene::setParent(w, child, parent));
    rig.game.renderHook = [](Engine& e) {
        useTestCamera(e);
        renderScene(e.world(), e.renderer());
    };
    rig.tick();
    CHECK_EQ(rig.pixel(40, 25), kRed);    // parent at x = -2 -> pixel 40
    CHECK_EQ(rig.pixel(60, 25), kGreen);  // child at -2 + 4 = +2 -> pixel 60
    CHECK_EQ(rig.pixel(50, 25), rig.clear());

    // Scaling the parent scales the child's offset and size with it.
    w.get<Transform>(parent).scale = {2.0f, 2.0f, 1.0f};
    rig.tick();
    CHECK_EQ(rig.pixel(40, 25), kRed);
    CHECK_EQ(rig.pixel(36, 25), kRed);  // parent is now 4 units (20 px) wide: 30..50
    CHECK_EQ(rig.pixel(70, 25), kGreen);  // child at -2 + 8 = +6 -> pixel 80, 20 px wide: 70..90
    CHECK_EQ(rig.pixel(88, 25), kGreen);
    CHECK_EQ(rig.pixel(60, 25), rig.clear());
}

TEST(Engine_SpriteLayersAndVisibility) {
    Rig rig;
    REQUIRE(rig.start());
    World& w = rig.engine.world();
    const Entity top = spawnSprite(w, {0.0f, 0.0f}, {4.0f, 4.0f}, Color(0.0f, 1.0f, 0.0f, 1.0f), 5);
    spawnSprite(w, {0.0f, 0.0f}, {4.0f, 4.0f}, Color(1.0f, 0.0f, 0.0f, 1.0f), 1);  // created later, lower layer
    SceneDrawStats stats;
    rig.game.renderHook = [&](Engine& e) {
        useTestCamera(e);
        stats = renderScene(e.world(), e.renderer());
    };
    rig.tick();
    CHECK_EQ(stats.sprites, 2u);
    CHECK_EQ(rig.pixel(50, 25), kGreen);

    w.get<SpriteRenderer>(top).visible = false;
    rig.tick();
    CHECK_EQ(stats.sprites, 1u);
    CHECK_EQ(rig.pixel(50, 25), kRed);
}

TEST(Engine_TexturedSpritesAndMeshesRender) {
    Rig rig;
    REQUIRE(rig.start());
    World& w = rig.engine.world();
    u8 blue[4 * 4];
    for (int i = 0; i < 4; ++i) {
        blue[i * 4 + 0] = 0;
        blue[i * 4 + 1] = 0;
        blue[i * 4 + 2] = 255;
        blue[i * 4 + 3] = 255;
    }
    const Entity sprite = spawnSprite(w, {-3.0f, 0.0f}, {2.0f, 2.0f}, colors::white);
    w.get<SpriteRenderer>(sprite).texture = rig.engine.assets().createTexture(2, 2, blue);

    const Entity cube = w.create();
    Transform t;
    t.position = {3.0f, 0.0f, 0.0f};
    w.add<Transform>(cube, t);
    MeshRenderer mr;
    mr.mesh = rig.engine.assets().createMesh(MeshData::cube(1.0f));
    w.add<MeshRenderer>(cube, mr);

    SceneDrawStats stats;
    rig.game.renderHook = [&](Engine& e) {
        useTestCamera(e);
        stats = renderScene(e.world(), e.renderer());
    };
    rig.tick();
    CHECK_EQ(stats.sprites, 1u);
    CHECK_EQ(stats.meshes, 1u);
    CHECK_EQ(rig.pixel(35, 25), kBlue);

    // The mesh is drawn with the perspective camera.
    rig.game.renderHook = [&](Engine& e) {
        Camera3D cam;
        cam.aspect = static_cast<f32>(kW) / static_cast<f32>(kH);
        cam.position = {3.0f, 0.0f, 4.0f};
        cam.target = {3.0f, 0.0f, 0.0f};
        e.renderer().setCamera(cam);
        stats = renderScene(e.world(), e.renderer());
    };
    rig.tick();
    CHECK(rig.pixel(50, 25) != rig.clear());  // the cube fills the middle of the view
    CHECK_EQ(rig.pixel(2, 2), rig.clear());
}

// ============================================================================ simulation

TEST(Engine_PhysicsEntitiesFallAndContactsReachTheEventBus) {
    Rig rig;
    REQUIRE(rig.start());
    Engine& e = rig.engine;

    BodyDesc groundDesc;
    groundDesc.type = BodyType::Static;
    groundDesc.shape = Shape::box(20.0f, 0.5f);
    const Entity ground = e.world().create();
    Transform gt;
    gt.position = {0.0f, -0.5f, 0.0f};
    e.world().add<Transform>(ground, gt);
    e.physicsSystem().attach(ground, groundDesc);

    BodyDesc ballDesc;
    ballDesc.shape = Shape::circle(0.5f);
    const Entity ball = e.world().create();
    Transform bt;
    bt.position = {0.0f, 2.0f, 0.0f};
    e.world().add<Transform>(ball, bt);
    const BodyId body = e.physicsSystem().attach(ball, ballDesc);

    int began = 0;
    int ended = 0;
    ContactBegan first;
    e.events().subscribe<ContactBegan>([&](const ContactBegan& c) {
        if (began++ == 0) first = c;
    });
    e.events().subscribe<ContactEnded>([&](const ContactEnded&) { ++ended; });

    for (int i = 0; i < 100; ++i) rig.tick();
    CHECK(began >= 1);
    CHECK((first.a == ball && first.b == ground) || (first.a == ground && first.b == ball));
    CHECK_NEAR(e.world().get<Transform>(ball).position.y, 0.5, 0.05);
    CHECK_NEAR(e.world().get<WorldTransform>(ball).matrix.at(1, 3), e.world().get<Transform>(ball).position.y, 1e-5);

    e.physics().applyImpulse(body, {0.0f, 10.0f});
    for (int i = 0; i < 6; ++i) rig.tick();
    CHECK(ended >= 1);
}

TEST(Engine_DestroyLaterIsAppliedAfterTheUpdate) {
    Rig rig;
    REQUIRE(rig.start());
    World& w = rig.engine.world();
    const Entity doomed = spawnSprite(w, {0.0f, 0.0f}, {1.0f, 1.0f}, colors::white);
    bool aliveInsideUpdate = false;
    rig.game.updateHook = [&](Engine& e) {
        if (e.world().alive(doomed)) {
            e.world().destroyLater(doomed);
            aliveInsideUpdate = e.world().alive(doomed);
        }
    };
    rig.tick();
    CHECK(aliveInsideUpdate);
    CHECK(!w.alive(doomed));
}

// ============================================================================ input and UI

TEST(Engine_TouchesAndTapsReachTheGame) {
    Rig rig;
    REQUIRE(rig.start());
    size_t touchesSeen = 0;
    int tapsSeen = 0;
    Vec2 tapAt;
    rig.game.updateHook = [&](Engine& e) {
        touchesSeen = e.input().touches().size();
        for (const Gesture& g : e.input().gestures()) {
            if (g.type == GestureType::Tap) {
                ++tapsSeen;
                tapAt = g.position;
            }
        }
    };
    rig.engine.touch(7, TouchPhase::Began, {30.0f, 20.0f});
    rig.tick();
    CHECK_EQ(touchesSeen, 1u);
    CHECK_EQ(tapsSeen, 0);
    rig.engine.touch(7, TouchPhase::Ended, {30.0f, 20.0f});
    rig.tick();
    CHECK_EQ(tapsSeen, 1);
    CHECK_NEAR(tapAt.x, 30.0, 1e-4);
    rig.tick();
    CHECK_EQ(tapsSeen, 1);  // gestures last one frame
    CHECK_EQ(touchesSeen, 0u);
}

TEST(Engine_UiButtonsReportTapsAndShowPressedState) {
    Rig rig;
    REQUIRE(rig.start());
    const Rect button{10.0f, 5.0f, 40.0f, 20.0f};
    int taps = 0;
    bool covered = false;
    bool outside = true;
    rig.game.renderHook = [&](Engine& e) {
        Ui ui(e.renderer(), e.input(), 1.0f);
        if (ui.button(button, "")) ++taps;
        covered = ui.coversPoint({20.0f, 10.0f});
        outside = ui.coversPoint({80.0f, 40.0f});
    };
    rig.tick();
    const u32 idle = rig.pixel(12, 7);
    CHECK(idle != rig.clear());  // the button background is drawn
    CHECK(covered);
    CHECK(!outside);

    rig.engine.touch(1, TouchPhase::Began, {20.0f, 10.0f});
    rig.tick();
    CHECK(rig.pixel(12, 7) != idle);  // pressed look
    CHECK_EQ(taps, 0);
    rig.engine.touch(1, TouchPhase::Ended, {20.0f, 10.0f});
    rig.tick();
    CHECK_EQ(taps, 1);
    CHECK_EQ(rig.pixel(12, 7), idle);

    // A tap elsewhere does not press it.
    rig.engine.touch(2, TouchPhase::Began, {80.0f, 40.0f});
    rig.engine.touch(2, TouchPhase::Ended, {80.0f, 40.0f});
    rig.tick();
    CHECK_EQ(taps, 1);
}

// ============================================================================ GPU context loss

TEST(Engine_RestoreGraphicsKeepsAssetsUsable) {
    Rig rig;
    REQUIRE(rig.start());
    World& w = rig.engine.world();
    u8 blue[4 * 4];
    for (int i = 0; i < 4; ++i) {
        blue[i * 4 + 0] = 0;
        blue[i * 4 + 1] = 0;
        blue[i * 4 + 2] = 255;
        blue[i * 4 + 3] = 255;
    }
    const Entity sprite = spawnSprite(w, {0.0f, 0.0f}, {4.0f, 4.0f}, colors::white);
    TextureOptions options;
    options.keepCpuCopy = true;
    w.get<SpriteRenderer>(sprite).texture = rig.engine.assets().createTexture(2, 2, blue, options);
    rig.game.renderHook = [](Engine& e) {
        useTestCamera(e);
        renderScene(e.world(), e.renderer());
    };
    rig.tick();
    CHECK_EQ(rig.pixel(50, 25), kBlue);
    const auto before = rig.device.stats();

    rig.engine.restoreGraphics();
    CHECK_EQ(rig.game.restores, 1);
    rig.tick();
    CHECK_EQ(rig.pixel(50, 25), kBlue);
    CHECK_EQ(rig.device.stats().textures, before.textures);
    CHECK_EQ(rig.device.stats().buffers, before.buffers);
}

TEST(Engine_DensityScaleAndDpHelper) {
    EngineConfig config;
    config.densityScale = 2.5f;
    Rig rig(config);
    REQUIRE(rig.start());
    CHECK_NEAR(rig.engine.dp(10.0f), 25.0, 1e-5);
}

