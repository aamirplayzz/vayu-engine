# Vayu on Android

## Get the demo app

`https://github.com/aamirplayzz/vayu-engine/releases/download/latest/VayuShowcase.apk`

1. Open the link on the phone and download the file.
2. Open it. Android asks to allow installing apps from your browser or file manager - allow it once.
3. Tap **Install**, then open **Vayu Showcase**.

Needs Android 8.0 or newer and OpenGL ES 3.0. The APK contains 64-bit ARM, 32-bit ARM and x86_64 code.
It is a *debug* build signed with a debug key, which is fine for sideloading.

The file is rebuilt by GitHub Actions on every push to `main`
(`.github/workflows/android.yml`) and always published under the release tag `latest`.

## If it does not work

Connect the phone with USB debugging on and run `adb logcat -s "Vayu.host" "Vayu.gles3" "Vayu.aaudio" "Vayu.showcase"`.
The engine writes every log line there with the tag `Vayu.<module>`. A report with the phone model,
Android version and these lines is the most useful thing to send.

## How the APK is built

```
platform/android/            Gradle project (Android Gradle Plugin 8.5, Gradle 8.7, JDK 17)
  app/build.gradle           minSdk 26, targetSdk 34, ABIs, points CMake at the repository root
  app/src/main/AndroidManifest.xml   NativeActivity, library name "vayu_app", no Java code
CMakeLists.txt               builds libvayu_app.so (samples/showcase/main_android.cpp + the engine)
engine/src/platform/android/ AndroidHost (EGL loop, input, lifecycle), AndroidFileSystem (APK assets)
engine/src/audio/AAudioDevice.cpp
```

Locally, with the Android SDK, NDK 26.3 and CMake 3.22 installed:

```sh
cd platform/android && gradle assembleDebug     # app/build/outputs/apk/debug/app-debug.apk
```

To make your own game the app, write an `android_main` like `samples/showcase/main_android.cpp`, build it as
the shared library `vayu_app` and put your files in `platform/android/app/src/main/assets/`
(read them through `Engine::assets()` or the engine's file system).

## What the host does

* **Window and GL.** `APP_CMD_INIT_WINDOW` creates the EGL surface and an OpenGL ES 3 context and starts the
  engine; on later windows it calls `Engine::restoreGraphics()`. `APP_CMD_TERM_WINDOW` calls
  `GLES3Device::invalidate()` *before* destroying the context, so no GL call is made with dead objects.
* **Lifecycle.** The engine only runs while the activity is resumed and has a window. Otherwise it is paused
  (audio stops, no frames are simulated) and the thread sleeps in `ALooper_pollOnce`.
* **Input.** Touch down/move/up/cancel with pointer ids for multi-touch; Back, Menu and D-pad keys. Back goes to
  `Game::onBackPressed`; if the game does not handle it the engine quits and the activity finishes.
* **Audio.** AAudio float stereo output at the device's native rate; a disconnected stream is reopened from
  `AudioDevice::update()`.
* **Display.** `densityScale` is the screen's dpi / 160, so `Engine::dp()` gives density independent sizes. The
  surface size is read from EGL every frame, which makes rotation work.

## Known limits

Run on a real device by nobody yet (the author had no phone available); no sensors, gamepads or text input;
no immersive mode toggling (the system bars are hidden by the theme only); one OpenGL ES 3.0 code path.
