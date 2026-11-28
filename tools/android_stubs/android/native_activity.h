/* Minimal stand-in for the NDK's <android/native_activity.h>; see syntax_check.sh. */
#pragma once
#include <android/asset_manager.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ANativeActivity {
    struct ANativeActivityCallbacks* callbacks;
    void* vm;
    void* env;
    void* clazz;
    const char* internalDataPath;
    const char* externalDataPath;
    int32_t sdkVersion;
    void* instance;
    AAssetManager* assetManager;
    const char* obbPath;
} ANativeActivity;
void ANativeActivity_finish(ANativeActivity* activity);
#ifdef __cplusplus
}
#endif
