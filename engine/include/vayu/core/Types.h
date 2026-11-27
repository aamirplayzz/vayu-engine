#pragma once
// Vayu Engine - fundamental types, platform macros and assertions.
#include <cstddef>
#include <cstdint>

#if defined(__ANDROID__)
#define VAYU_PLATFORM_ANDROID 1
#elif defined(_WIN32)
#define VAYU_PLATFORM_WINDOWS 1
#elif defined(__APPLE__)
#define VAYU_PLATFORM_APPLE 1
#else
#define VAYU_PLATFORM_LINUX 1
#endif

#if defined(__GNUC__) || defined(__clang__)
#define VAYU_PRINTF_LIKE(fmtIndex, argIndex) __attribute__((format(printf, fmtIndex, argIndex)))
#define VAYU_LIKELY(x) __builtin_expect(!!(x), 1)
#define VAYU_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define VAYU_PRINTF_LIKE(fmtIndex, argIndex)
#define VAYU_LIKELY(x) (x)
#define VAYU_UNLIKELY(x) (x)
#endif

namespace vayu {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;
using f32 = float;
using f64 = double;
using usize = std::size_t;

/// Strongly typed 32-bit resource handle. id == 0 means "invalid".
template <typename Tag>
struct Handle {
    u32 id = 0;
    constexpr bool valid() const noexcept { return id != 0; }
    constexpr explicit operator bool() const noexcept { return id != 0; }
    friend constexpr bool operator==(Handle a, Handle b) noexcept { return a.id == b.id; }
    friend constexpr bool operator!=(Handle a, Handle b) noexcept { return a.id != b.id; }
};

namespace detail {
[[noreturn]] void assertFail(const char* expression, const char* message, const char* file, int line);
}

}  // namespace vayu

#ifndef NDEBUG
#define VAYU_ASSERT(cond, msg)                                                          \
    do {                                                                                \
        if (VAYU_UNLIKELY(!(cond))) {                                                   \
            ::vayu::detail::assertFail(#cond, msg, __FILE__, __LINE__);                 \
        }                                                                               \
    } while (0)
#else
#define VAYU_ASSERT(cond, msg) \
    do {                       \
        (void)sizeof(cond);    \
    } while (0)
#endif
