#include "vayu/platform/AndroidHost.h"

#include "vayu/audio/AAudioDevice.h"
#include "vayu/core/Log.h"
#include "vayu/gfx/GLES3Device.h"
#include "vayu/platform/AndroidFileSystem.h"

#include <EGL/egl.h>
#include <android/configuration.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <string>

#ifndef EGL_OPENGL_ES3_BIT
#define EGL_OPENGL_ES3_BIT 0x00000040
#endif

namespace vayu {

namespace {

constexpr const char* kTag = "host";

void androidLogSink(LogLevel level, const char* tag, const char* message) {
    int priority = ANDROID_LOG_INFO;
    switch (level) {
        case LogLevel::Trace: priority = ANDROID_LOG_VERBOSE; break;
        case LogLevel::Debug: priority = ANDROID_LOG_DEBUG; break;
        case LogLevel::Info: priority = ANDROID_LOG_INFO; break;
        case LogLevel::Warn: priority = ANDROID_LOG_WARN; break;
        case LogLevel::Error: priority = ANDROID_LOG_ERROR; break;
        case LogLevel::Off: return;
    }
    const std::string fullTag = std::string("Vayu.") + tag;
    __android_log_write(priority, fullTag.c_str(), message);
}

KeyCode mapKey(int32_t androidKeyCode) {
    switch (androidKeyCode) {
        case AKEYCODE_BACK: return KeyCode::Back;
        case AKEYCODE_MENU: return KeyCode::Menu;
        case AKEYCODE_SPACE: return KeyCode::Space;
        case AKEYCODE_ENTER: return KeyCode::Enter;
        case AKEYCODE_ESCAPE: return KeyCode::Escape;
        case AKEYCODE_DPAD_LEFT: return KeyCode::Left;
        case AKEYCODE_DPAD_RIGHT: return KeyCode::Right;
        case AKEYCODE_DPAD_UP: return KeyCode::Up;
        case AKEYCODE_DPAD_DOWN: return KeyCode::Down;
        case AKEYCODE_VOLUME_UP: return KeyCode::VolumeUp;
        case AKEYCODE_VOLUME_DOWN: return KeyCode::VolumeDown;
        default: return KeyCode::Unknown;
    }
}

/// dpi / 160, the unit the engine uses for density independent pixels.
f32 detectDensityScale(const android_app* app) {
    const int32_t dpi = app->config ? AConfiguration_getDensity(app->config) : 0;
    if (dpi <= 0 || dpi >= 0xfffe) return 1.0f;  // 0xfffe / 0xffff mean "any" / "none"
    return std::min(6.0f, std::max(0.75f, static_cast<f32>(dpi) / 160.0f));
}

class AndroidHost {
public:
    AndroidHost(android_app* app, Game& game, const EngineConfig& config) : app_(app), game_(game), config_(config) {}
    ~AndroidHost() { shutdown(); }
    AndroidHost(const AndroidHost&) = delete;
    AndroidHost& operator=(const AndroidHost&) = delete;

    void run();

private:
    using Clock = std::chrono::steady_clock;

    // ---- android_native_app_glue callbacks
    static AndroidHost* self(android_app* app) { return static_cast<AndroidHost*>(app->userData); }
    static void commandThunk(android_app* app, int32_t command) { self(app)->onCommand(command); }
    static int32_t inputThunk(android_app* app, AInputEvent* event) { return self(app)->onInput(event); }

    void onCommand(int32_t command);
    int32_t onInput(AInputEvent* event);
    int32_t onMotion(AInputEvent* event);
    int32_t onKey(AInputEvent* event);

    // ---- EGL
    bool initDisplay();
    bool createSurfaceAndContext();
    void destroySurfaceAndContext();

    // ---- lifecycle
    void windowReady();
    void windowGone();
    void recoverLostContext();
    void updateRunning();
    void frame();
    void fail(const char* why);
    void requestFinish();
    void shutdown();

    android_app* app_;
    Game& game_;
    EngineConfig config_;

    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLConfig eglConfig_ = nullptr;
    EGLSurface surface_ = EGL_NO_SURFACE;
    EGLContext context_ = EGL_NO_CONTEXT;

    // Declared in this order so that the engine is destroyed before the things it uses.
    std::unique_ptr<AndroidFileSystem> files_;
    std::unique_ptr<gfx::GLES3Device> device_;
    std::unique_ptr<AAudioDevice> audio_;
    std::unique_ptr<Engine> engine_;

    bool resumed_ = false;         // the activity is between onResume and onPause
    bool engineRunning_ = false;   // the engine is not paused: frames are simulated and drawn
    bool finishing_ = false;
    Clock::time_point lastFrame_ = Clock::now();
};

// ------------------------------------------------------------------ main loop

void AndroidHost::run() {
    app_->userData = this;
    app_->onAppCmd = &AndroidHost::commandThunk;
    app_->onInputEvent = &AndroidHost::inputThunk;
    setLogSink(androidLogSink);
    VAYU_LOGI(kTag, "Vayu engine starting (density %.2f)", static_cast<double>(config_.densityScale));

    while (true) {
        // Sleep while there is nothing to draw; only peek at the event queue while the game is running.
        int events = 0;
        android_poll_source* source = nullptr;
        while (ALooper_pollOnce(engineRunning_ ? 0 : -1, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(app_, source);
            source = nullptr;
            if (app_->destroyRequested != 0) {
                VAYU_LOGI(kTag, "the activity is being destroyed");
                shutdown();
                return;
            }
        }
        if (app_->destroyRequested != 0) {
            shutdown();
            return;
        }
        if (engineRunning_) frame();
    }
}

void AndroidHost::frame() {
    EGLint width = 0;
    EGLint height = 0;
    eglQuerySurface(display_, surface_, EGL_WIDTH, &width);
    eglQuerySurface(display_, surface_, EGL_HEIGHT, &height);

    const Clock::time_point now = Clock::now();
    const f64 seconds = std::chrono::duration<f64>(now - lastFrame_).count();
    lastFrame_ = now;
    if (width <= 0 || height <= 0) return;

    engine_->tick(seconds, static_cast<u32>(width), static_cast<u32>(height));

    if (!eglSwapBuffers(display_, surface_)) {
        const EGLint error = eglGetError();
        if (error == EGL_CONTEXT_LOST) {
            recoverLostContext();
        } else if (error != EGL_BAD_SURFACE && error != EGL_BAD_NATIVE_WINDOW) {
            VAYU_LOGW(kTag, "eglSwapBuffers failed (0x%x)", static_cast<unsigned>(error));
        }  // a bad surface means the window is going away: APP_CMD_TERM_WINDOW follows
    }
    if (engine_ && engine_->quitRequested()) requestFinish();
}

// ------------------------------------------------------------------ commands

void AndroidHost::onCommand(int32_t command) {
    switch (command) {
        case APP_CMD_INIT_WINDOW:
            windowReady();
            break;
        case APP_CMD_TERM_WINDOW:
            windowGone();
            break;
        case APP_CMD_RESUME:
            resumed_ = true;
            updateRunning();
            break;
        case APP_CMD_PAUSE:
            resumed_ = false;
            updateRunning();
            break;
        case APP_CMD_LOW_MEMORY:
            VAYU_LOGW(kTag, "the system is low on memory");
            break;
        default:
            break;
    }
}

void AndroidHost::windowReady() {
    if (!app_->window) return;
    if (surface_ != EGL_NO_SURFACE) destroySurfaceAndContext();  // a stale surface: start from scratch
    if (display_ == EGL_NO_DISPLAY && !initDisplay()) {
        fail("no usable EGL display");
        return;
    }
    if (!createSurfaceAndContext()) {
        fail("cannot create an OpenGL ES 3 context");
        return;
    }

    if (!engine_) {
        // First window: create the device, the file system, the audio output and the engine.
        device_ = std::make_unique<gfx::GLES3Device>();
        if (!device_->initialize()) {
            fail("this device does not provide OpenGL ES 3.0");
            return;
        }
        files_ = std::make_unique<AndroidFileSystem>(app_->activity->assetManager);
        audio_ = std::make_unique<AAudioDevice>();
        engine_ = std::make_unique<Engine>(config_, *device_, *files_, audio_.get());

        EGLint width = 0;
        EGLint height = 0;
        eglQuerySurface(display_, surface_, EGL_WIDTH, &width);
        eglQuerySurface(display_, surface_, EGL_HEIGHT, &height);
        if (!engine_->init(game_, static_cast<u32>(std::max(width, 1)), static_cast<u32>(std::max(height, 1)))) {
            fail("the game could not start");
            return;
        }
        engineRunning_ = true;  // a freshly initialised engine is not paused
    } else {
        // The window came back with a new GL context: re-upload every texture and mesh.
        engine_->restoreGraphics();
    }
    lastFrame_ = Clock::now();
    updateRunning();
}

void AndroidHost::windowGone() {
    destroySurfaceAndContext();
    updateRunning();
}

void AndroidHost::recoverLostContext() {
    VAYU_LOGW(kTag, "the GL context was lost: creating a new one");
    destroySurfaceAndContext();
    if (!app_->window || !createSurfaceAndContext()) {
        fail("cannot recover from a lost GL context");
        return;
    }
    engine_->restoreGraphics();
}

/// The engine runs only while the activity is resumed AND there is a window to draw into.
void AndroidHost::updateRunning() {
    if (!engine_) return;
    const bool shouldRun = resumed_ && surface_ != EGL_NO_SURFACE;
    if (shouldRun == engineRunning_) return;
    engineRunning_ = shouldRun;
    if (shouldRun) {
        engine_->resume();
        lastFrame_ = Clock::now();
    } else {
        engine_->pause();
    }
}

void AndroidHost::fail(const char* why) {
    VAYU_LOGE(kTag, "%s: closing the app", why);
    requestFinish();
}

void AndroidHost::requestFinish() {
    if (finishing_) return;
    finishing_ = true;
    ANativeActivity_finish(app_->activity);
}

// ------------------------------------------------------------------ input

int32_t AndroidHost::onInput(AInputEvent* event) {
    switch (AInputEvent_getType(event)) {
        case AINPUT_EVENT_TYPE_MOTION: return onMotion(event);
        case AINPUT_EVENT_TYPE_KEY: return onKey(event);
        default: return 0;
    }
}

int32_t AndroidHost::onMotion(AInputEvent* event) {
    if (!engine_) return 0;
    const int32_t action = AMotionEvent_getAction(event);
    const size_t count = AMotionEvent_getPointerCount(event);
    const size_t actionIndex = static_cast<size_t>((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                                                   AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);

    const auto send = [&](size_t index, TouchPhase phase) {
        if (index >= count) return;
        engine_->touch(AMotionEvent_getPointerId(event, index), phase,
                       Vec2{AMotionEvent_getX(event, index), AMotionEvent_getY(event, index)});
    };

    switch (action & AMOTION_EVENT_ACTION_MASK) {
        case AMOTION_EVENT_ACTION_DOWN:
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            send(actionIndex, TouchPhase::Began);
            break;
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP:
            send(actionIndex, TouchPhase::Ended);
            break;
        case AMOTION_EVENT_ACTION_MOVE:  // reports every finger at once
            for (size_t i = 0; i < count; ++i) send(i, TouchPhase::Moved);
            break;
        case AMOTION_EVENT_ACTION_CANCEL:
            for (size_t i = 0; i < count; ++i) send(i, TouchPhase::Cancelled);
            break;
        default:
            return 0;  // hover, scroll wheel, ...
    }
    return 1;
}

int32_t AndroidHost::onKey(AInputEvent* event) {
    if (!engine_) return 0;
    const int32_t action = AKeyEvent_getAction(event);
    if (action != AKEY_EVENT_ACTION_DOWN && action != AKEY_EVENT_ACTION_UP) return 0;
    const KeyCode code = mapKey(AKeyEvent_getKeyCode(event));
    if (code == KeyCode::Unknown) return 0;

    const bool down = action == AKEY_EVENT_ACTION_DOWN;
    if (down && AKeyEvent_getRepeatCount(event) > 0) return 1;  // ignore auto-repeat
    engine_->key(code, down);
    if (engine_->quitRequested()) requestFinish();
    // The volume keys keep changing the system volume.
    return (code == KeyCode::VolumeUp || code == KeyCode::VolumeDown) ? 0 : 1;
}

// ------------------------------------------------------------------ EGL

bool AndroidHost::initDisplay() {
    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display_ == EGL_NO_DISPLAY) {
        VAYU_LOGE(kTag, "eglGetDisplay failed");
        return false;
    }
    EGLint major = 0;
    EGLint minor = 0;
    if (!eglInitialize(display_, &major, &minor)) {
        VAYU_LOGE(kTag, "eglInitialize failed (0x%x)", static_cast<unsigned>(eglGetError()));
        display_ = EGL_NO_DISPLAY;
        return false;
    }
    VAYU_LOGI(kTag, "EGL %d.%d", static_cast<int>(major), static_cast<int>(minor));

    // A 24 bit depth buffer if there is one (the 3D scenes z-fight with 16 bits), otherwise 16.
    for (const EGLint depth : {24, 16}) {
        const EGLint attributes[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
                                     EGL_RED_SIZE,        8,                  EGL_GREEN_SIZE,   8,
                                     EGL_BLUE_SIZE,       8,                  EGL_DEPTH_SIZE,   depth,
                                     EGL_NONE};
        EGLint count = 0;
        if (eglChooseConfig(display_, attributes, &eglConfig_, 1, &count) && count > 0) return true;
    }
    VAYU_LOGE(kTag, "no EGL config with OpenGL ES 3 support");
    eglTerminate(display_);
    display_ = EGL_NO_DISPLAY;
    return false;
}

bool AndroidHost::createSurfaceAndContext() {
    surface_ = eglCreateWindowSurface(display_, eglConfig_, app_->window, nullptr);
    if (surface_ == EGL_NO_SURFACE) {
        VAYU_LOGE(kTag, "eglCreateWindowSurface failed (0x%x)", static_cast<unsigned>(eglGetError()));
        return false;
    }
    const EGLint contextAttributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context_ = eglCreateContext(display_, eglConfig_, EGL_NO_CONTEXT, contextAttributes);
    if (context_ == EGL_NO_CONTEXT) {
        VAYU_LOGE(kTag, "eglCreateContext failed (0x%x)", static_cast<unsigned>(eglGetError()));
        destroySurfaceAndContext();
        return false;
    }
    if (!eglMakeCurrent(display_, surface_, surface_, context_)) {
        VAYU_LOGE(kTag, "eglMakeCurrent failed (0x%x)", static_cast<unsigned>(eglGetError()));
        destroySurfaceAndContext();
        return false;
    }
    eglSwapInterval(display_, 1);  // one frame per screen refresh
    return true;
}

void AndroidHost::destroySurfaceAndContext() {
    // Tell the device first: from here on no GL call may be made with the old context's objects.
    if (device_) device_->invalidate();
    if (display_ == EGL_NO_DISPLAY) return;
    eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (context_ != EGL_NO_CONTEXT) eglDestroyContext(display_, context_);
    if (surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
    context_ = EGL_NO_CONTEXT;
    surface_ = EGL_NO_SURFACE;
}

void AndroidHost::shutdown() {
    // With the context still alive the engine frees its GPU objects properly; after the window went
    // away the device is already invalidated and nothing is sent to GL.
    if (engine_) engine_->shutdown();
    engine_.reset();  // the engine must go before the device and the audio output it uses
    audio_.reset();
    device_.reset();
    files_.reset();
    destroySurfaceAndContext();
    if (display_ != EGL_NO_DISPLAY) {
        eglTerminate(display_);
        display_ = EGL_NO_DISPLAY;
    }
    engineRunning_ = false;
}

}  // namespace

void runAndroidApp(android_app* app, Game& game, const EngineConfig& config) {
    EngineConfig effective = config;
    effective.densityScale = detectDensityScale(app);
    AndroidHost host(app, game, effective);
    host.run();
}

}  // namespace vayu
