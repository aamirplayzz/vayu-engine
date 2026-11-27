#include "vayu/core/Log.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>

#if defined(VAYU_PLATFORM_ANDROID)
#include <android/log.h>
#endif

namespace vayu {
namespace {

std::atomic<LogLevel> g_level{LogLevel::Info};

std::mutex& sinkMutex() {
    static std::mutex m;
    return m;
}

LogSink& sinkStorage() {
    static LogSink sink;
    return sink;
}

void defaultSink(LogLevel level, const char* tag, const char* message) {
#if defined(VAYU_PLATFORM_ANDROID)
    int priority = ANDROID_LOG_INFO;
    switch (level) {
        case LogLevel::Trace: priority = ANDROID_LOG_VERBOSE; break;
        case LogLevel::Debug: priority = ANDROID_LOG_DEBUG; break;
        case LogLevel::Info: priority = ANDROID_LOG_INFO; break;
        case LogLevel::Warn: priority = ANDROID_LOG_WARN; break;
        case LogLevel::Error: priority = ANDROID_LOG_ERROR; break;
        case LogLevel::Off: return;
    }
    __android_log_write(priority, tag, message);
#else
    std::fprintf(stderr, "[%s] %s: %s\n", logLevelName(level), tag, message);
#endif
}

}  // namespace

void setLogSink(LogSink sink) {
    std::lock_guard<std::mutex> lock(sinkMutex());
    sinkStorage() = std::move(sink);
}

void setLogLevel(LogLevel level) { g_level.store(level, std::memory_order_relaxed); }

LogLevel logLevel() { return g_level.load(std::memory_order_relaxed); }

const char* logLevelName(LogLevel level) {
    switch (level) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info: return "INFO";
        case LogLevel::Warn: return "WARN";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Off: return "OFF";
    }
    return "?";
}

void logMessage(LogLevel level, const char* tag, const char* fmt, ...) {
    if (level < g_level.load(std::memory_order_relaxed)) return;

    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof buffer, fmt, args);
    va_end(args);

    std::lock_guard<std::mutex> lock(sinkMutex());
    if (sinkStorage()) {
        sinkStorage()(level, tag, buffer);
    } else {
        defaultSink(level, tag, buffer);
    }
}

namespace detail {
void assertFail(const char* expression, const char* message, const char* file, int line) {
    logMessage(LogLevel::Error, "assert", "ASSERTION FAILED: (%s) %s [%s:%d]", expression, message, file, line);
    std::abort();
}
}  // namespace detail

}  // namespace vayu
