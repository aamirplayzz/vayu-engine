#pragma once
// Scalar math helpers and constants.
#include "vayu/core/Types.h"

#include <algorithm>
#include <cmath>

namespace vayu {

constexpr f32 kPi = 3.14159265358979323846f;
constexpr f32 kTwoPi = 6.28318530717958647692f;
constexpr f32 kHalfPi = 1.57079632679489661923f;
constexpr f32 kEpsilon = 1e-6f;

constexpr f32 radians(f32 deg) { return deg * (kPi / 180.0f); }
constexpr f32 degrees(f32 rad) { return rad * (180.0f / kPi); }

template <class T>
constexpr T clamp(T value, T lo, T hi) {
    return value < lo ? lo : (value > hi ? hi : value);
}

constexpr f32 lerp(f32 a, f32 b, f32 t) { return a + (b - a) * t; }

inline bool nearlyEqual(f32 a, f32 b, f32 eps = 1e-5f) {
    const f32 scale = std::max({1.0f, std::fabs(a), std::fabs(b)});
    return std::fabs(a - b) <= eps * scale;
}

inline f32 smoothstep(f32 edge0, f32 edge1, f32 x) {
    const f32 t = clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// Wraps an angle in radians into [-pi, pi).
inline f32 wrapAngle(f32 angle) {
    angle = std::fmod(angle + kPi, kTwoPi);
    if (angle < 0.0f) angle += kTwoPi;
    return angle - kPi;
}

constexpr bool isPowerOfTwo(u32 v) { return v != 0 && (v & (v - 1)) == 0; }

constexpr u32 nextPowerOfTwo(u32 v) {
    if (v == 0) return 1;
    --v;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    return v + 1;
}

}  // namespace vayu
