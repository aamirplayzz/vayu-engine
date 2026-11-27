#pragma once
#include "vayu/math/Vec2.h"

namespace vayu {

struct Vec3 {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(f32 x_, f32 y_, f32 z_) : x(x_), y(y_), z(z_) {}
    constexpr Vec3(Vec2 xy, f32 z_) : x(xy.x), y(xy.y), z(z_) {}

    constexpr Vec3 operator-() const { return {-x, -y, -z}; }
    constexpr Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator*(f32 s) const { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator/(f32 s) const { return {x / s, y / s, z / s}; }
    constexpr Vec3& operator+=(Vec3 o) { x += o.x; y += o.y; z += o.z; return *this; }
    constexpr Vec3& operator-=(Vec3 o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    constexpr Vec3& operator*=(f32 s) { x *= s; y *= s; z *= s; return *this; }
    constexpr bool operator==(Vec3 o) const { return x == o.x && y == o.y && z == o.z; }
    constexpr bool operator!=(Vec3 o) const { return !(*this == o); }
    friend constexpr Vec3 operator*(f32 s, Vec3 v) { return {v.x * s, v.y * s, v.z * s}; }

    constexpr Vec2 xy() const { return {x, y}; }
    constexpr f32 lengthSq() const { return x * x + y * y + z * z; }
    f32 length() const { return std::sqrt(lengthSq()); }

    Vec3 normalized() const {
        const f32 len = length();
        return len > kEpsilon ? Vec3{x / len, y / len, z / len} : Vec3{};
    }
};

constexpr f32 dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline f32 distance(Vec3 a, Vec3 b) { return (a - b).length(); }
constexpr Vec3 lerp(Vec3 a, Vec3 b, f32 t) { return a + (b - a) * t; }
constexpr Vec3 vmin(Vec3 a, Vec3 b) {
    return {a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z};
}
constexpr Vec3 vmax(Vec3 a, Vec3 b) {
    return {a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z};
}

}  // namespace vayu
