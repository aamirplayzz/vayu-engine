#pragma once
// Leveled, thread-safe logging with a replaceable sink (stderr by default, logcat on Android).
#include "vayu/core/Types.h"

#include <functional>

namespace vayu {

enum class LogLevel : u8 { Trace, Debug, Info, Warn, Error, Off };

using LogSink = std::function<void(LogLevel level, const char* tag, const char* message)>;

/// Replace the sink. Passing an empty function restores the default sink.
void setLogSink(LogSink sink);
void setLogLevel(LogLevel level);
LogLevel logLevel();
const char* logLevelName(LogLevel level);

void logMessage(LogLevel level, const char* tag, const char* fmt, ...) VAYU_PRINTF_LIKE(3, 4);

}  // namespace vayu

#define VAYU_LOGT(tag, ...) ::vayu::logMessage(::vayu::LogLevel::Trace, tag, __VA_ARGS__)
#define VAYU_LOGD(tag, ...) ::vayu::logMessage(::vayu::LogLevel::Debug, tag, __VA_ARGS__)
#define VAYU_LOGI(tag, ...) ::vayu::logMessage(::vayu::LogLevel::Info, tag, __VA_ARGS__)
#define VAYU_LOGW(tag, ...) ::vayu::logMessage(::vayu::LogLevel::Warn, tag, __VA_ARGS__)
#define VAYU_LOGE(tag, ...) ::vayu::logMessage(::vayu::LogLevel::Error, tag, __VA_ARGS__)
