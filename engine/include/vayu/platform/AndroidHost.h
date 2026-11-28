#pragma once
// Runs a Game inside an Android NativeActivity (through android_native_app_glue):
//   * OpenGL ES 3 through EGL. The GL context is thrown away and rebuilt whenever the window goes away
//     and comes back (home button, screen lock, ...) and Engine::restoreGraphics() re-uploads the GPU data
//   * multi-touch and key input, AAudio sound, files from the APK's assets folder
//   * Engine::pause()/resume() follow the activity lifecycle, Back goes to Game::onBackPressed
//
//   extern "C" void android_main(android_app* app) {
//       MyGame game;
//       vayu::runAndroidApp(app, game);
//   }
#include "vayu/engine/Engine.h"

struct android_app;

namespace vayu {

/// Runs the game until the activity is destroyed or the game asks to quit; call it from android_main().
/// `game` must outlive the call. config.densityScale is replaced by the density of the display.
void runAndroidApp(android_app* app, Game& game, const EngineConfig& config = {});

}  // namespace vayu
