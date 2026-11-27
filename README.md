# Vayu Engine

A from-scratch **C++17 game engine for mobile**, Android first. It has no third-party dependencies, and
everything except the GPU and OS glue runs and is tested on a plain Linux machine.

> **Status: under active development.** The foundation, renderer, asset pipeline and 2D physics are
> finished and tested. Audio, the engine main loop, the OpenGL ES backend and the Android host are
> still being written. The checklist below is kept up to date.

## What is in it

| Module | Contents | State |
|---|---|---|
| `core` | logging, memory helpers, job system (thread pool), event bus, virtual file system, DEFLATE/zlib/CRC32 | done, tested |
| `math` | Vec2/3/4, Quat, Mat4 (column major), AABB/Rect/Frustum, colours, PCG random | done, tested |
| `ecs` | sparse-set entity component system, generational entity ids, multi-component views | done, tested |
| `scene` | parent/child transforms with world matrix propagation | done, tested |
| `input` | multi-touch tracking, tap / drag / pinch gestures | done, tested |
| `gfx` | `GraphicsDevice` abstraction, batching 2D sprite renderer, 3D mesh pass, built-in shaders, debug text | done, tested through the software device |
| `gfx` software device | CPU rasteriser used for headless runs, tests and screenshots | done, tested |
| `assets` | PNG decoder/encoder written from scratch, WAV, OBJ, caching `AssetManager` with async loading and GL context-loss recovery | done, tested |
| `physics` | 2D rigid bodies: circles and boxes, sequential impulse solver with warm starting, friction, restitution, sensors, sleeping islands, ray casts | done, tested |
| `audio` | mixer, audio device abstraction, AAudio backend | in progress |
| `engine` | `Engine` / `Game` main loop with fixed timestep and interpolation | in progress |
| OpenGL ES 3 backend | `GLES3Device` | planned |
| Android host | NativeActivity glue, asset loading from the APK, Gradle project | planned |
| samples | 2D physics toy, 3D spinning cube | planned |

## Build and test on a desktop

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DVAYU_SANITIZE=ON
cmake --build build
ctest --test-dir build --output-on-failure      # or: ./build/tests/vayu_tests Physics
```

Requirements: a C++17 compiler (GCC 9+ or Clang 10+) and CMake 3.18+.

## Design notes

* **Testable by construction.** The renderer talks to a `GraphicsDevice` interface. A software
  implementation makes every rendering test deterministic and lets the engine produce screenshots on
  a server without a GPU.
* **Deterministic physics.** The same inputs give bit-identical results on the same binary.
* **Conventions.** +Y is up in 2D world space, texture data is stored top row first, UV (0,0) is the
  top-left corner, front faces are counter-clockwise, matrices are column major.

## License

MIT, see [LICENSE](LICENSE).
