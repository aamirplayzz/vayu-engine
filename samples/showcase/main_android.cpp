// Android entry point. NativeActivity loads libvayu_app.so and calls android_main() on its own thread.
#include "Showcase.h"
#include "vayu/platform/AndroidHost.h"

#include <android_native_app_glue.h>

extern "C" void android_main(android_app* app) {
    vayu::showcase::Showcase game;
    vayu::runAndroidApp(app, game);
}
