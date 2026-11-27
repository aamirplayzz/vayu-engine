#pragma once
#include "vayu/math/Math.h"

namespace vayu {

struct Vec2 {
    f32 x = 0.0f;
    f32 y = 0.0f;

    constexpr Vec2() = default;
    constexpr Vec2(f32 x_, f32 y_) : x(x_), y(y_) {}

    constexpr Vec2 operator-() const { return {-x, -y}; }
    constexpr Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
    constexpr Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
    constexpr Vec2 operator*(f32 s) const { return {x * s, y * s}; }
    constexpr Vec2 operator/(f32 s) const { return {x / s, y / s}; }
    constexpr Vec2& operator+=(Vec2 o) { x += o.x; y += o.y; return *this; }
    constexpr Vec2& operator-=(Vec2 o) { x -= o.x; y -= o.y; return *this; }
    constexpr Vec2& operator*=(f32 s) { x *= s; y *= s; return *this; }
    constexpr Vec2& operator/=(f32 s) { x /= s; y /= s; return *this; }
    constexpr bool operator==(Vec2 o) const { return x == o.x && y == o.y; }
    constexpr bool operator!=(Vec2 o) const { return !(*this == o); }
    friend constexpr Vec2 operator*(f32 s, Vec2 v) { return {v.x * s, v.y * s}; }

    constexpr f32 lengthSq() const { return x * x + y * y; }
    f32 length() const { return std::sqrt(lengthSq()); }

    /// Returns (0,0) for vectors shorter than kEpsilon.
    Vec2 normalized() const {
        const f32 len = length();
        return len > kEpsilon ? Vec2{x / len, y / len} : Vec2{};
    }

    /// Rotated 90 degrees counter-clockwise.
    constexpr Vec2 perp() const { return {-y, x}; }

    Vec2 rotated(f32 rad) const {
        const f32 c = std::cos(rad);
        const f32 s = std::sin(rad);
        return {x * c - y * s, x * s + y * c};
    }
};

constexpr f32 dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
/// 2D cross product (z component of the 3D cross product).
constexpr f32 cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
constexpr Vec2 cross(f32 s, Vec2 v) { return {-s * v.y, s * v.x}; }
constexpr Vec2 cross(Vec2 v, f32 s) { return {s * v.y, -s * v.x}; }
inline f32 distance(Vec2 a, Vec2 b) { return (a - b).length(); }
constexpr Vec2 lerp(Vec2 a, Vec2 b, f32 t) { return a + (b - a) * t; }
constexpr Vec2 vmin(Vec2 a, Vec2 b) { return {a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y}; }
constexpr Vec2 vmax(Vec2 a, Vec2 b) { return {a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y}; }

}  // namespace vayu
