#include "vayu/engine/Engine.h"

#include "vayu/core/Log.h"
#include "vayu/scene/SceneGraph.h"

#include <algorithm>
#include <cmath>

namespace vayu {

namespace {
double sanitizedHz(f32 hz) { return hz > 1.0f ? static_cast<double>(hz) : 60.0; }
}  // namespace

Engine::Engine(const EngineConfig& config, gfx::GraphicsDevice& device, IFileSystem& files, AudioDevice* audio)
    : config_(config),
      device_(device),
      files_(files),
      audioDevice_(audio),
      jobs_(config.workerThreads),
      renderer_(device),
      assets_(device, files, jobs_),
      audio_(),
      world_(),
      physics_(config.physics),
      physicsSystem_(world_, physics_),
      input_(),
      events_(),
      random_(config.randomSeed),
      fixed_(sanitizedHz(config.fixedHz), std::max(1, config.maxStepsPerFrame)),
      frameTimer_() {}

Engine::~Engine() { shutdown(); }

bool Engine::init(Game& game, u32 surfaceWidth, u32 surfaceHeight) {
    if (initialized_) return false;
    if (!renderer_.init()) {
        VAYU_LOGE("engine", "the renderer could not be initialised");
        return false;
    }
    if (!audio_.init(audioDevice_)) VAYU_LOGW("engine", "continuing without audio output");
    input_.setDensityScale(config_.densityScale);
    game_ = &game;
    initialized_ = true;
    if (surfaceWidth > 0 && surfaceHeight > 0) {  // the game already sees the surface size in onInit
        surfaceW_ = surfaceWidth;
        surfaceH_ = surfaceHeight;
    }

    if (!game.onInit(*this)) {
        VAYU_LOGE("engine", "Game::onInit failed");
        game_ = nullptr;  // a game that did not come up is not shut down either
        shutdown();
        return false;
    }
    if (surfaceW_ > 0 && surfaceH_ > 0) game.onResize(*this, surfaceW_, surfaceH_);
    VAYU_LOGI("engine", "initialised (%s, %.0f Hz simulation)", device_.name(), 1.0 / fixed_.step());
    return true;
}

void Engine::shutdown() {
    if (!initialized_) return;
    initialized_ = false;
    jobs_.waitIdle();  // finish asynchronous loads: their results are dropped below
    if (game_) game_->onShutdown(*this);
    game_ = nullptr;
    world_.clear();  // releases the textures and meshes that components hold
    assets_.releaseAll();
    audio_.shutdown();
    renderer_.shutdown();
}

void Engine::pause() {
    if (!initialized_ || paused_) return;
    paused_ = true;
    audio_.pause();
    if (game_) game_->onPause(*this);
}

void Engine::resume() {
    if (!initialized_ || !paused_) return;
    paused_ = false;
    fixed_.reset();  // the time spent in the background is not simulated
    audio_.resume();
    if (game_) game_->onResume(*this);
}

void Engine::restoreGraphics() {
    if (!initialized_) return;
    VAYU_LOGW("engine", "graphics context was recreated: restoring GPU resources");
    device_.onContextLost();
    renderer_.recreateResources();
    assets_.reloadGraphics();
    if (game_) game_->onGraphicsRestored(*this);
}

void Engine::key(KeyCode code, bool down) {
    input_.keyEvent(code, down);
    if (down && (code == KeyCode::Back || code == KeyCode::Escape) && initialized_ && game_) {
        if (!game_->onBackPressed(*this)) requestQuit();
    }
}

void Engine::stepSimulation() {
    const f32 dt = static_cast<f32>(fixed_.step());
    game_->onFixedUpdate(*this, dt);
    physicsSystem_.fixedStep(dt);
    for (const ContactEvent& c : physics_.beginContacts()) {
        events_.enqueue(ContactBegan{physicsSystem_.entityOf(c.a), physicsSystem_.entityOf(c.b), c});
    }
    for (const ContactEvent& c : physics_.endContacts()) {
        events_.enqueue(ContactEnded{physicsSystem_.entityOf(c.a), physicsSystem_.entityOf(c.b), c});
    }
}

void Engine::tick(f64 realSeconds, u32 surfaceWidth, u32 surfaceHeight) {
    if (!initialized_ || paused_ || !game_) return;
    if (surfaceWidth == 0 || surfaceHeight == 0) return;

    f64 dt = realSeconds > 0.0 ? realSeconds : 0.0;  // also turns NaN into 0
    dt = std::min(dt, static_cast<f64>(config_.maxFrameSeconds));
    time_ += dt;
    frameTimer_.tick(dt);

    if (surfaceWidth != surfaceW_ || surfaceHeight != surfaceH_) {
        surfaceW_ = surfaceWidth;
        surfaceH_ = surfaceHeight;
        game_->onResize(*this, surfaceW_, surfaceH_);
    }

    input_.beginFrame(time_);
    assets_.update();

    const int steps = fixed_.advance(dt);
    for (int i = 0; i < steps; ++i) stepSimulation();
    events_.flush();

    const f32 alpha = static_cast<f32>(fixed_.alpha());
    physicsSystem_.interpolate(alpha);
    game_->onUpdate(*this, static_cast<f32>(dt));
    world_.flushDestroyed();
    scene::updateWorldTransforms(world_);
    audio_.update(static_cast<f32>(dt));
    events_.flush();

    renderer_.beginFrame(surfaceW_, surfaceH_, config_.clearColor);
    game_->onRender(*this, alpha);
    renderer_.endFrame();

    input_.endFrame();
}

}  // namespace vayu
