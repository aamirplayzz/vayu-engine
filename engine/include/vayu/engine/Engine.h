#pragma once
// The engine object: owns every subsystem and runs the frame loop.
//
// A platform host (Android activity, headless runner, ...) creates the graphics device, the file
// system and optionally an audio device, then drives the engine:
//
//   Engine engine(config, device, files, &audioDevice);
//   engine.init(game, width, height);
//   while (running) {
//       engine.touch(...);                          // forward platform events whenever they arrive
//       engine.tick(frameSeconds, width, height);   // simulate + render one frame
//       present();                                  // swap buffers: the host's job
//   }
//   engine.shutdown();
//
// Inside tick() the order is always:
//   input.beginFrame -> assets.update -> N x { Game::onFixedUpdate, physics step } -> contact events
//   -> physics interpolation -> Game::onUpdate -> deferred entity destruction -> world transforms
//   -> audio.update -> queued events -> Renderer::beginFrame -> Game::onRender -> Renderer::endFrame
//   -> input.endFrame
//
// The host must destroy the Engine before the GraphicsDevice it was given.
#include "vayu/assets/AssetManager.h"
#include "vayu/audio/AudioEngine.h"
#include "vayu/core/EventBus.h"
#include "vayu/core/FileSystem.h"
#include "vayu/core/JobSystem.h"
#include "vayu/core/Time.h"
#include "vayu/ecs/World.h"
#include "vayu/gfx/Renderer.h"
#include "vayu/input/Input.h"
#include "vayu/math/Random.h"
#include "vayu/physics/PhysicsSystem.h"

#include <memory>

namespace vayu {

class Engine;

struct EngineConfig {
    f32 fixedHz = 60.0f;         // simulation rate (Game::onFixedUpdate and the physics step)
    i32 maxStepsPerFrame = 5;    // a slower device drops simulation time instead of spiralling
    f32 maxFrameSeconds = 0.25f; // longer frames (debugger, app resumed) are clamped to this
    /// Job system threads. 0 runs every job inline on the calling thread (deterministic).
    unsigned workerThreads = 0;
    Physics2DConfig physics;
    Color clearColor{0.07f, 0.08f, 0.11f, 1.0f};
    /// Screen density relative to 160 dpi (Android: dpi / 160). Scales gesture thresholds and UI.
    f32 densityScale = 1.0f;
    u64 randomSeed = 0x9E3779B97F4A7C15ULL;
};

/// Published on the EventBus after the physics step in which two bodies started / stopped touching.
/// An entity is kNullEntity for a body that was created directly on Physics2D.
struct ContactBegan {
    Entity a;
    Entity b;
    ContactEvent contact;
};
struct ContactEnded {
    Entity a;
    Entity b;
    ContactEvent contact;
};

/// The game implements this. Every callback is optional.
class Game {
public:
    virtual ~Game() = default;

    /// After every subsystem is ready. Return false to abort start-up.
    virtual bool onInit(Engine&) { return true; }
    /// Once per simulation step, before the physics step. `dt` is constant.
    virtual void onFixedUpdate(Engine&, f32 dt) { (void)dt; }
    /// Once per rendered frame, after the simulation. `dt` is the (clamped) frame time.
    virtual void onUpdate(Engine&, f32 dt) { (void)dt; }
    /// Between Renderer::beginFrame and endFrame: submit draw calls here.
    virtual void onRender(Engine&, f32 alpha) { (void)alpha; }
    /// The drawable surface changed size (also called once before the first frame).
    virtual void onResize(Engine&, u32 width, u32 height) { (void)width; (void)height; }
    virtual void onPause(Engine&) {}
    virtual void onResume(Engine&) {}
    /// The GPU context was lost and rebuilt. The engine has already restored every texture and mesh
    /// created through AssetManager; recreate anything you uploaded to the device yourself.
    virtual void onGraphicsRestored(Engine&) {}
    /// The back button / escape key. Return true if the game handled it; otherwise the engine quits.
    virtual bool onBackPressed(Engine&) { return false; }
    virtual void onShutdown(Engine&) {}
};

class Engine {
public:
    Engine(const EngineConfig& config, gfx::GraphicsDevice& device, IFileSystem& files, AudioDevice* audio = nullptr);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    /// Initialises the renderer, audio and finally the game. `game` must outlive the engine's use.
    bool init(Game& game, u32 surfaceWidth, u32 surfaceHeight);
    void shutdown();
    bool initialized() const { return initialized_; }

    /// Runs one frame. Does nothing while paused or when the surface has no area.
    void tick(f64 realSeconds, u32 surfaceWidth, u32 surfaceHeight);

    /// The app moved to the background: stops audio and ticking until resume().
    void pause();
    void resume();
    bool paused() const { return paused_; }

    /// Call after the host created a new GL context (the old one was destroyed) and made it current.
    void restoreGraphics();

    void requestQuit() { quitRequested_ = true; }
    bool quitRequested() const { return quitRequested_; }

    // ---- platform events (may arrive at any time between ticks)
    void touch(i32 id, TouchPhase phase, Vec2 positionPx) { input_.touchEvent(id, phase, positionPx, time_); }
    void key(KeyCode code, bool down);
    void accelerometer(Vec3 gravity) { input_.accelerometerEvent(gravity); }

    // ---- subsystems
    World& world() { return world_; }
    Physics2D& physics() { return physics_; }
    PhysicsSystem& physicsSystem() { return physicsSystem_; }
    Renderer& renderer() { return renderer_; }
    AssetManager& assets() { return assets_; }
    AudioEngine& audio() { return audio_; }
    Input& input() { return input_; }
    EventBus& events() { return events_; }
    JobSystem& jobs() { return jobs_; }
    Random& random() { return random_; }
    gfx::GraphicsDevice& device() { return device_; }
    const EngineConfig& config() const { return config_; }

    // ---- frame information
    f64 time() const { return time_; }  // seconds simulated so far (sum of the clamped frame times)
    u64 frameCount() const { return frameTimer_.frameCount(); }
    f64 fps() const { return frameTimer_.fps(); }
    Vec2 screenSize() const { return {static_cast<f32>(surfaceW_), static_cast<f32>(surfaceH_)}; }
    /// Density independent pixels -> screen pixels.
    f32 dp(f32 value) const { return value * config_.densityScale; }

private:
    void stepSimulation();

    EngineConfig config_;
    gfx::GraphicsDevice& device_;
    IFileSystem& files_;
    AudioDevice* audioDevice_;

    JobSystem jobs_;
    Renderer renderer_;
    AssetManager assets_;
    AudioEngine audio_;
    World world_;
    Physics2D physics_;
    PhysicsSystem physicsSystem_;
    Input input_;
    EventBus events_;
    Random random_;
    FixedTimestep fixed_;
    FrameTimer frameTimer_;

    Game* game_ = nullptr;
    bool initialized_ = false;
    bool paused_ = false;
    bool quitRequested_ = false;
    f64 time_ = 0.0;
    u32 surfaceW_ = 0;
    u32 surfaceH_ = 0;
};

}  // namespace vayu
