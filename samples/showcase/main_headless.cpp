// Desktop entry point: runs the showcase without a window, drives it with simulated fingers, saves
// screenshots and checks that it behaves. Used as a smoke test in CI.
//
//   showcase_headless --selftest <output-dir>      quick run with small frames
//   showcase_headless --screenshots <output-dir>   the same run at phone resolution
#include "Showcase.h"
#include "vayu/platform/HeadlessHost.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

using namespace vayu;
using namespace vayu::showcase;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what) {
    std::printf("  [%s] %s\n", ok ? " OK " : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

int numberAfter(const std::string& text, const char* key) {
    const size_t at = text.find(key);
    return at == std::string::npos ? -1 : std::atoi(text.c_str() + at + std::strlen(key));
}

/// Fraction of pixels that differ from the clear colour.
double coverage(HeadlessHost& host) {
    Image image;
    if (!host.captureFrame(image) || image.empty()) return 0.0;
    const Color clear = host.engine().config().clearColor;
    const u32 clearPacked = clear.pack();
    size_t different = 0;
    const size_t pixels = static_cast<size_t>(image.width) * image.height;
    for (size_t i = 0; i < pixels; ++i) {
        u32 p;
        std::memcpy(&p, &image.rgba[i * 4], 4);
        if (p != clearPacked) ++different;
    }
    return static_cast<double>(different) / static_cast<double>(pixels);
}

Vec2 centreOf(const Rect& r) { return r.center(); }

void scenario(const std::string& outDir, const std::string& name, u32 width, u32 height, f32 density) {
    std::printf("== %s (%ux%u, density %.2f)\n", name.c_str(), width, height, density);

    HeadlessOptions options;
    options.width = width;
    options.height = height;
    options.engine.densityScale = density;
    Showcase game;
    HeadlessHost host(options);
    check(host.start(game), "engine starts");
    Engine& engine = host.engine();
    check(game.sceneIndex() == 0, "starts in the physics scene");

    // --- physics: hold a finger near the top and drag across to spawn a stream of bodies
    const f32 w = static_cast<f32>(width);
    const f32 h = static_cast<f32>(height);
    host.touchDown(0, {w * 0.30f, h * 0.12f});
    for (int i = 0; i < 40; ++i) {
        host.touchMove(0, {w * (0.30f + 0.40f * static_cast<f32>(i) / 40.0f), h * 0.12f});
        host.step();
    }
    host.touchUp(0, {w * 0.70f, h * 0.12f});
    host.run(150);
    const int bodies = numberAfter(game.scene().status(engine), "BODIES ");
    check(bodies >= 10, "touch spawned bodies (" + std::to_string(bodies) + ")");
    check(host.audioPeak() > 0.01f, "collisions produced sound");
    check(coverage(host) > 0.05, "frame has content");
    host.saveFrame(outDir + "/" + name + "_1_physics.png");

    // --- the debug button draws the collision shapes
    const Rect debugButton = game.sceneSpecificButtonRect(engine, 1, 3);
    host.tap(centreOf(debugButton));
    host.run(2);
    host.saveFrame(outDir + "/" + name + "_2_physics_debug.png");
    host.tap(centreOf(debugButton));

    // --- clear button empties the world
    host.tap(centreOf(game.sceneSpecificButtonRect(engine, 0, 3)));
    host.run(2);
    check(numberAfter(game.scene().status(engine), "BODIES ") == 0, "CLR button removes the bodies");

    // --- 3D scene through its button
    host.tap(centreOf(game.sceneButtonRect(engine, 1)));
    host.run(60);
    check(game.sceneIndex() == 1, "3D button switches scene");
    check(coverage(host) > 0.5, "3D scene fills the frame");
    host.saveFrame(outDir + "/" + name + "_3_scene3d.png");
    host.touchDown(0, {w * 0.5f, h * 0.4f});
    for (int i = 0; i < 20; ++i) {
        host.touchMove(0, {w * (0.5f + 0.01f * static_cast<f32>(i)), h * 0.4f - static_cast<f32>(i)});
        host.step();
    }
    host.touchUp(0, {w * 0.7f, h * 0.3f});
    host.run(10);
    host.saveFrame(outDir + "/" + name + "_4_scene3d_drag.png");

    // --- stress scene
    host.tap(centreOf(game.sceneButtonRect(engine, 2)));
    host.run(60);
    check(game.sceneIndex() == 2, "MASS button switches scene");
    const int before = numberAfter(game.scene().status(engine), "SPRITES ");
    host.tap(centreOf(game.sceneSpecificButtonRect(engine, 0, 2)));
    host.run(2);
    const int after = numberAfter(game.scene().status(engine), "SPRITES ");
    check(after == before + 500, "+ button adds 500 sprites (" + std::to_string(before) + " -> " + std::to_string(after) + ")");
    host.run(30);
    host.saveFrame(outDir + "/" + name + "_5_stress.png");

    // --- lifecycle: pause / resume, GPU context loss, back button
    engine.pause();
    host.run(5);
    engine.resume();
    host.run(5);
    engine.restoreGraphics();
    host.run(5);
    check(coverage(host) > 0.05, "still renders after pause, resume and a GPU context restore");

    engine.key(KeyCode::Back, true);
    engine.key(KeyCode::Back, false);
    host.run(2);
    check(game.sceneIndex() == 0 && !engine.quitRequested(), "Back returns to the first scene");
    engine.key(KeyCode::Back, true);
    check(engine.quitRequested(), "Back on the first scene quits");
}

}  // namespace

int main(int argc, char** argv) {
    const bool selftest = argc >= 3 && std::strcmp(argv[1], "--selftest") == 0;
    const bool screenshots = argc >= 3 && std::strcmp(argv[1], "--screenshots") == 0;
    if (!selftest && !screenshots) {
        std::printf("usage: %s --selftest <output-directory>     quick checks (small frames)\n", argv[0]);
        std::printf("       %s --screenshots <output-directory>  the same run at phone resolution\n", argv[0]);
        return 2;
    }
    const std::string outDir = argv[2];
    std::filesystem::create_directories(outDir);

    if (selftest) {
        scenario(outDir, "landscape", 640, 360, 1.0f);
        scenario(outDir, "portrait", 360, 640, 1.0f);
    } else {
        scenario(outDir, "landscape", 1280, 720, 2.0f);
        scenario(outDir, "portrait", 720, 1280, 2.0f);
    }

    std::printf("%s (%d check(s) failed)\n", g_failures == 0 ? "ALL GOOD" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
