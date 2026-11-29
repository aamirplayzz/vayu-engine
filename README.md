# Vayu Engine

A from-scratch **C++17 game engine for mobile**, Android first. It has no third-party dependencies;
everything except the GPU and OS glue also runs, and is tested, on a plain Linux machine.

**Try it on a phone:** download the demo app
[`VayuShowcase.apk`](https://github.com/aamirplayzz/vayu-engine/releases/download/latest/VayuShowcase.apk)
(Android 8.0+, rebuilt by GitHub on every push, see [ANDROID.md](ANDROID.md)).
It has three scenes: a 2D physics toy (touch to spawn bodies), lit 3D meshes with an orbit camera (drag and
pinch) and 1500+ additive particles (touch attracts them). Back returns to the first scene.

> **Honest status.** The desktop side is tested (unit tests, sanitizers, software-rendered screenshots).
> The OpenGL ES back end is verified on Mesa's software GL against the reference renderer, including losing
> and recreating the GL context. The Android host (EGL, touch, AAudio, lifecycle) is compiled by CI into a
> working APK, but it has **not been run on a real device by its author**. Expect first-run rough edges and
> please report them.

## What is in it

| Module | Contents |
|---|---|
| `core` | logging, memory helpers, job system (thread pool), event bus, virtual file system, DEFLATE/zlib/CRC32 |
| `math` | Vec2/3/4, Quat, Mat4 (column major), AABB/Rect/Frustum, colours, PCG random |
| `ecs` | sparse-set entity component system, generational entity ids, multi-component views |
| `scene` | parent/child transforms with world matrix propagation |
| `input` | multi-touch tracking, tap / drag / pinch gestures |
| `gfx` | `GraphicsDevice` abstraction; batching 2D sprite renderer, 3D mesh pass with one directional light, built-in shaders, debug text |
| `gfx` back ends | `SoftwareDevice` (CPU rasteriser for headless runs, tests, screenshots) and `GLES3Device` (OpenGL ES 3.0, with GL context-loss recovery) |
| `assets` | PNG decoder/encoder written from scratch, WAV, OBJ, caching `AssetManager` with async loading and GPU-data restore |
| `physics` | 2D rigid bodies: circles and boxes, sequential impulse solver with warm starting, friction, restitution, sensors, sleeping islands, ray casts; ECS glue with render interpolation |
| `audio` | software mixer (voices, fades, buses), `AudioDevice` abstraction, AAudio output on Android |
| `engine` | `Engine` / `Game`: fixed-timestep main loop, sprite and mesh components, immediate-mode UI buttons |
| `platform` | `HeadlessHost` (desktop, no window), `AndroidHost` (NativeActivity + EGL + AAudio + APK assets) |
| `samples/showcase` | the demo game that is shipped as the APK |

See [ARCHITECTURE.md](ARCHITECTURE.md) for how the pieces fit together.

## Use it in a game

```cpp
class MyGame : public vayu::Game {
    bool onInit(vayu::Engine& e) override { /* load assets, create entities */ return true; }
    void onUpdate(vayu::Engine& e, vayu::f32 dt) override { /* game logic */ }
    void onRender(vayu::Engine& e, vayu::f32 alpha) override { vayu::renderScene(e.world(), e.renderer()); }
};

// Android: samples/showcase/main_android.cpp
extern "C" void android_main(android_app* app) { MyGame game; vayu::runAndroidApp(app, game); }
```

## Build and test on a desktop

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DVAYU_SANITIZE=ON
cmake --build build
ctest --test-dir build --output-on-failure      # or: ./build/tests/vayu_tests Physics
./build/samples/showcase_headless --screenshots out/   # renders the demo without a window
```

Requirements: a C++17 compiler (GCC 9+ or Clang 10+) and CMake 3.18+.

Other tools:

* `tools/gles_check` runs the OpenGL ES back end on a desktop with Mesa and compares it with the
  software renderer (`-DVAYU_WITH_GLES3=ON -DVAYU_BUILD_GLES_CHECK=ON`).
* `tools/android_stubs/syntax_check.sh` compile-checks the Android-only sources without the NDK.

## Design notes

* **Testable by construction.** The renderer talks to a `GraphicsDevice` interface. A software
  implementation makes rendering tests deterministic and lets the engine produce screenshots on a
  server without a GPU.
* **Deterministic physics.** The same inputs give bit-identical results on the same binary.
* **Survives losing the GPU.** Android destroys the GL context whenever the app is backgrounded. Every
  GPU object has a CPU-side description, so `Engine::restoreGraphics()` can rebuild all of them.
* **Conventions.** +Y is up in 2D world space, texture data is stored top row first, UV (0,0) is the
  top-left corner, front faces are counter-clockwise, matrices are column major.

## Not done yet

Accelerometer/gyro input, gamepads, text input, streaming audio (music is a looping in-memory clip),
iOS, networking, and a scene/level file format and editor.

## License

MIT, see [LICENSE](LICENSE).
