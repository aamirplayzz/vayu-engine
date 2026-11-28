// Desktop check of the OpenGL ES 3 back end (GLES3Device).
//
// It needs an EGL + OpenGL ES 3 implementation. Mesa's software renderer (llvmpipe) is enough, so no
// GPU or window is needed: the check renders into an off-screen EGL pbuffer.
//
// What it verifies
//   1. The built-in shaders compile and link, and every draw call is accepted (no GL errors).
//   2. The showcase game, rendered by GLES3Device, looks like the same game rendered by the reference
//      SoftwareDevice (the two run in lock step from the same seed). Differences are limited to the
//      last pixel of triangle edges and rounding in texture filtering.
//   3. Losing the GL context works the way the Android host handles it: invalidate(), destroy the
//      context, create a new one, Engine::restoreGraphics() - and everything draws again, including
//      meshes and textures that were created before the context was lost.
//
//   gles_check [output-directory]      writes PNGs of both renderers and a difference image per scenario
#include "Showcase.h"
#include "vayu/assets/Image.h"
#include "vayu/audio/AudioDevice.h"
#include "vayu/core/FileSystem.h"
#include "vayu/engine/Engine.h"
#include "vayu/gfx/GLES3Device.h"
#include "vayu/gfx/SoftwareDevice.h"

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace vayu;
using namespace vayu::showcase;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what) {
    std::printf("  [%s] %s\n", ok ? " OK " : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

// ------------------------------------------------------------------ EGL

/// An EGL display with one OpenGL ES 3 context and an off-screen surface. create() can be called again
/// after destroy() to get a brand new context, like Android does when an app comes back to the screen.
class EglWindow {
public:
    ~EglWindow() { terminate(); }

    bool create(u32 width, u32 height) {
        if (!initDisplay()) return false;
        const EGLint pbuffer[] = {EGL_WIDTH, static_cast<EGLint>(width), EGL_HEIGHT, static_cast<EGLint>(height), EGL_NONE};
        surface_ = eglCreatePbufferSurface(display_, config_, pbuffer);
        const EGLint contextAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        context_ = eglCreateContext(display_, config_, EGL_NO_CONTEXT, contextAttribs);
        if (surface_ == EGL_NO_SURFACE || context_ == EGL_NO_CONTEXT) {
            std::printf("  cannot create a pbuffer surface / ES 3 context (EGL error 0x%x)\n", eglGetError());
            return false;
        }
        if (!eglMakeCurrent(display_, surface_, surface_, context_)) {
            std::printf("  eglMakeCurrent failed (EGL error 0x%x)\n", eglGetError());
            return false;
        }
        return true;
    }

    void destroy() {
        if (display_ == EGL_NO_DISPLAY) return;
        eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (context_ != EGL_NO_CONTEXT) eglDestroyContext(display_, context_);
        if (surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
        context_ = EGL_NO_CONTEXT;
        surface_ = EGL_NO_SURFACE;
    }

    void terminate() {
        destroy();
        if (display_ != EGL_NO_DISPLAY) eglTerminate(display_);
        display_ = EGL_NO_DISPLAY;
    }

private:
    bool initDisplay() {
        if (display_ != EGL_NO_DISPLAY) return true;
        // Mesa can serve a display without any window system.
        display_ = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
        if (display_ == EGL_NO_DISPLAY) display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        EGLint major = 0;
        EGLint minor = 0;
        if (display_ == EGL_NO_DISPLAY || !eglInitialize(display_, &major, &minor)) {
            std::printf("  no usable EGL display (EGL error 0x%x)\n", eglGetError());
            display_ = EGL_NO_DISPLAY;
            return false;
        }
        std::printf("  EGL %d.%d, vendor '%s'\n", major, minor, eglQueryString(display_, EGL_VENDOR));
        eglBindAPI(EGL_OPENGL_ES_API);
        const EGLint attribs[] = {EGL_SURFACE_TYPE,    EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                                  EGL_RED_SIZE,        8,               EGL_GREEN_SIZE,      8,
                                  EGL_BLUE_SIZE,       8,               EGL_ALPHA_SIZE,      8,
                                  EGL_DEPTH_SIZE,      16,              EGL_NONE};
        EGLint count = 0;
        if (!eglChooseConfig(display_, attribs, &config_, 1, &count) || count < 1) {
            std::printf("  no EGL config with OpenGL ES 3 + pbuffer support\n");
            eglTerminate(display_);
            display_ = EGL_NO_DISPLAY;
            return false;
        }
        return true;
    }

    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLConfig config_ = nullptr;
    EGLContext context_ = EGL_NO_CONTEXT;
    EGLSurface surface_ = EGL_NO_SURFACE;
};

/// Number of GL errors raised since the last call (every error is printed once).
int drainGlErrors(const char* where) {
    int count = 0;
    for (GLenum e = glGetError(); e != GL_NO_ERROR && count < 16; e = glGetError()) {
        std::printf("    GL error 0x%04x after %s\n", e, where);
        ++count;
    }
    return count;
}

// ------------------------------------------------------------------ image comparison

struct Difference {
    double mean = 0.0;      // average absolute error per colour channel, 0..255
    double bad = 0.0;       // fraction of pixels where some channel is off by more than 40
    int worst = 0;          // largest single-channel error
};

Difference compare(const Image& a, const Image& b, Image* diffOut) {
    Difference d;
    if (a.width != b.width || a.height != b.height || a.rgba.size() != b.rgba.size() || a.rgba.empty()) {
        d.mean = 255.0;
        d.bad = 1.0;
        d.worst = 255;
        return d;
    }
    const usize pixels = static_cast<usize>(a.width) * a.height;
    if (diffOut) {
        diffOut->width = a.width;
        diffOut->height = a.height;
        diffOut->rgba.assign(pixels * 4, 255);
    }
    double sum = 0.0;
    usize bad = 0;
    for (usize i = 0; i < pixels; ++i) {
        int pixelWorst = 0;
        for (int c = 0; c < 3; ++c) {
            const int e = std::abs(static_cast<int>(a.rgba[i * 4 + c]) - static_cast<int>(b.rgba[i * 4 + c]));
            sum += e;
            pixelWorst = std::max(pixelWorst, e);
        }
        d.worst = std::max(d.worst, pixelWorst);
        if (pixelWorst > 40) ++bad;
        if (diffOut) {
            const u8 v = static_cast<u8>(std::min(255, pixelWorst * 4));
            diffOut->rgba[i * 4 + 0] = v;
            diffOut->rgba[i * 4 + 1] = v;
            diffOut->rgba[i * 4 + 2] = v;
        }
    }
    d.mean = sum / static_cast<double>(pixels * 3);
    d.bad = static_cast<double>(bad) / static_cast<double>(pixels);
    return d;
}

bool savePng(const std::string& path, const Image& image) {
    std::vector<u8> bytes;
    if (!encodePNG(image, bytes)) return false;
    std::ofstream file(path, std::ios::binary);
    if (!file) return false;
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(file);
}

bool capture(gfx::GraphicsDevice& device, Image& out) {
    std::vector<u8> pixels;
    u32 w = 0;
    u32 h = 0;
    if (!device.readPixels(pixels, w, h)) return false;
    out.width = w;
    out.height = h;
    out.rgba = std::move(pixels);
    return true;
}

double coverage(const Image& image, const Color& clear) {
    const u32 clearPacked = clear.pack();
    usize different = 0;
    const usize pixels = static_cast<usize>(image.width) * image.height;
    for (usize i = 0; i < pixels; ++i) {
        u32 p;
        std::memcpy(&p, &image.rgba[i * 4], 4);
        if (p != clearPacked) ++different;
    }
    return pixels ? static_cast<double>(different) / static_cast<double>(pixels) : 0.0;
}

// ------------------------------------------------------------------ the two game instances

/// A game running on an engine. Both rigs get the same input and the same time steps.
struct Rig {
    Rig(const EngineConfig& config, gfx::GraphicsDevice& device, IFileSystem& files, u32 w, u32 h)
        : width(w), height(h), engine(config, device, files, &audio) {}

    bool start() { return engine.init(game, width, height); }
    void step() { engine.tick(1.0 / 60.0, width, height); }
    void run(int frames) {
        for (int i = 0; i < frames; ++i) step();
    }

    u32 width;
    u32 height;
    NullAudioDevice audio{48000};
    Showcase game;
    Engine engine;  // declared last: destroyed first
};

struct Pair {
    Rig& sw;
    Rig& gl;
    gfx::GLES3Device& glDevice;
    gfx::SoftwareDevice& swDevice;
    std::string outDir;
    std::string tag;

    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) {
            sw.step();
            gl.step();
            if (drainGlErrors("a frame") > 0) ++g_failures;
        }
    }
    void touch(TouchPhase phase, Vec2 position) {
        sw.engine.touch(0, phase, position);
        gl.engine.touch(0, phase, position);
    }
    void selectScene(int index) {
        sw.game.selectScene(sw.engine, index);
        gl.game.selectScene(gl.engine, index);
    }

    /// Compares the two renderers' current frames and the number of draw calls / triangles.
    void compareFrames(const std::string& name, double maxMean, double maxBad) {
        Image a;
        Image b;
        const bool gotSw = capture(swDevice, a);
        const bool gotGl = capture(glDevice, b);
        check(gotSw && gotGl, name + ": both renderers can read their frame back");
        if (!gotSw || !gotGl) return;

        Image diff;
        const Difference d = compare(a, b, &diff);
        savePng(outDir + "/" + tag + "_" + name + "_software.png", a);
        savePng(outDir + "/" + tag + "_" + name + "_gles.png", b);
        savePng(outDir + "/" + tag + "_" + name + "_diff.png", diff);
        char line[256];
        std::snprintf(line, sizeof line, "%s: GLES vs software, mean error %.2f/255, %.2f%% of pixels off by >40, worst %d",
                      name.c_str(), d.mean, d.bad * 100.0, d.worst);
        check(d.mean <= maxMean && d.bad <= maxBad, line);
        check(coverage(b, gl.engine.config().clearColor) > 0.05, name + ": the GLES frame has content");

        const gfx::DeviceStats ss = swDevice.stats();
        const gfx::DeviceStats gs = glDevice.stats();
        std::snprintf(line, sizeof line, "%s: same draw calls and triangles (%u / %u vs %u / %u)", name.c_str(),
                      gs.drawCalls, gs.triangles, ss.drawCalls, ss.triangles);
        check(ss.drawCalls == gs.drawCalls && ss.triangles == gs.triangles, line);
    }
};

void scenario(EglWindow& egl, const std::string& outDir, const std::string& tag, u32 width, u32 height) {
    std::printf("== %s (%ux%u)\n", tag.c_str(), width, height);
    if (!egl.create(width, height)) {
        check(false, "an OpenGL ES 3 context can be created");
        return;
    }

    EngineConfig config;
    config.randomSeed = 4242;
    DiskFileSystem files(".");
    gfx::SoftwareDevice swDevice(width, height);
    gfx::GLES3Device glDevice;
    check(glDevice.initialize(), "GLES3Device initialises on the context");
    std::printf("  driver: %s\n", glDevice.driverInfo().c_str());
    if (drainGlErrors("initialize") > 0) ++g_failures;

    {
        Rig sw(config, swDevice, files, width, height);
        Rig gl(config, glDevice, files, width, height);
        check(sw.start() && gl.start(), "the engine starts on both renderers");
        check(drainGlErrors("engine start") == 0, "no GL errors while the renderer creates its resources");
        Pair pair{sw, gl, glDevice, swDevice, outDir, tag};

        const f32 w = static_cast<f32>(width);
        const f32 h = static_cast<f32>(height);

        // --- physics scene: a finger drags across the top and spawns bodies
        pair.touch(TouchPhase::Began, {w * 0.30f, h * 0.12f});
        for (int i = 0; i < 40; ++i) {
            pair.touch(TouchPhase::Moved, {w * (0.30f + 0.40f * static_cast<f32>(i) / 40.0f), h * 0.12f});
            pair.step();
        }
        pair.touch(TouchPhase::Ended, {w * 0.70f, h * 0.12f});
        pair.step(120);
        pair.compareFrames("1_physics", 2.5, 0.03);

        // --- 3D scene: lit meshes, depth test, back-face culling, a textured ground
        pair.selectScene(1);
        pair.step(60);
        pair.compareFrames("2_scene3d", 2.5, 0.03);

        // --- mass of additive sprites
        pair.selectScene(2);
        pair.step(40);
        pair.compareFrames("3_stress", 2.5, 0.03);

        // --- the GL context is lost and a new one appears (app sent to the background and back)
        std::printf("  -- losing the GL context\n");
        glDevice.invalidate();  // what the Android host does first: no GL call is possible any more
        egl.destroy();
        check(egl.create(width, height), "a replacement GL context can be created");
        gl.engine.restoreGraphics();
        check(drainGlErrors("restoreGraphics") == 0, "no GL errors while the resources are restored");
        pair.step(20);
        pair.compareFrames("4_stress_after_restore", 2.5, 0.03);

        // The 3D meshes and the checker texture were created BEFORE the context was lost.
        pair.selectScene(1);
        pair.step(30);
        pair.compareFrames("5_scene3d_after_restore", 2.5, 0.03);
        pair.selectScene(0);
        pair.step(30);
        pair.compareFrames("6_physics_after_restore", 2.5, 0.03);

        // --- shutting down releases every GPU object that the engine created
        gl.engine.shutdown();
        sw.engine.shutdown();
        const gfx::DeviceStats left = glDevice.stats();
        check(left.buffers == 0 && left.textures == 0,
              "shutdown leaves no buffers (" + std::to_string(left.buffers) + ") or textures (" +
                  std::to_string(left.textures) + ") behind");
        check(drainGlErrors("shutdown") == 0, "no GL errors during shutdown");
    }
    egl.destroy();
}

}  // namespace

int main(int argc, char** argv) {
    const std::string outDir = argc > 1 ? argv[1] : "gles_check_output";
    std::filesystem::create_directories(outDir);

    EglWindow egl;
    scenario(egl, outDir, "landscape", 640, 360);
    scenario(egl, outDir, "portrait", 360, 640);

    std::printf("%s (%d check(s) failed)\n", g_failures == 0 ? "ALL GOOD" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
