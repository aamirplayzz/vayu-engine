/* Minimal stand-in for the NDK's <android/looper.h>; see syntax_check.sh. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
struct ALooper;
typedef struct ALooper ALooper;
enum { ALOOPER_POLL_WAKE = -1, ALOOPER_POLL_CALLBACK = -2, ALOOPER_POLL_TIMEOUT = -3, ALOOPER_POLL_ERROR = -4 };
ALooper* ALooper_forThread(void);
int ALooper_pollOnce(int timeoutMillis, int* outFd, int* outEvents, void** outData);
#ifdef __cplusplus
}
#endif
