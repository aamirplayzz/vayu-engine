#pragma once
#include "vayu/math/Vec3.h"

namespace vayu {

/// Unit quaternion rotation (x, y, z, w) with w as the scalar part.
struct Quat {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
    f32 w = 1.0f;

    constexpr Quat() = default;
    constexpr Quat(f32 x_, f32 y_, f32 z_, f32 w_) : x(x_), y(y_), z(z_), w(w_) {}

    static constexpr Quat identity() { return {}; }

    static Quat fromAxisAngle(Vec3 axis, f32 rad) {
        const Vec3 a = axis.normalized();
        const f32 half = rad * 0.5f;
        const f32 s = std::sin(half);
        return {a.x * s, a.y * s, a.z * s, std::cos(half)};
    }

    /// Yaw about Y, then pitch about X, then roll about Z (all radians).
    static Quat fromEuler(f32 pitch, f32 yaw, f32 roll) {
        return fromAxisAngle({0, 1, 0}, yaw) * fromAxisAngle({1, 0, 0}, pitch) * fromAxisAngle({0, 0, 1}, roll);
    }

    /// Hamilton product: the result applies `o` first, then `*this`.
    constexpr Quat operator*(const Quat& o) const {
        return {w * o.x + x * o.w + y * o.z - z * o.y,
                w * o.y - x * o.z + y * o.w + z * o.x,
                w * o.z + x * o.y - y * o.x + z * o.w,
                w * o.w - x * o.x - y * o.y - z * o.z};
    }

    constexpr Quat conjugate() const { return {-x, -y, -z, w}; }
    f32 length() const { return std::sqrt(x * x + y * y + z * z + w * w); }

    Quat normalized() const {
        const f32 len = length();
        return len > kEpsilon ? Quat{x / len, y / len, z / len, w / len} : Quat{};
    }

    Vec3 rotate(Vec3 v) const {
        const Vec3 q{x, y, z};
        const Vec3 t = cross(q, v) * 2.0f;
        return v + t * w + cross(q, t);
    }
};

constexpr f32 dot(const Quat& a, const Quat& b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

inline Quat slerp(const Quat& a, Quat b, f32 t) {
    f32 cosTheta = dot(a, b);
    if (cosTheta < 0.0f) {  // take the short way around
        b = {-b.x, -b.y, -b.z, -b.w};
        cosTheta = -cosTheta;
    }
    if (cosTheta > 0.9995f) {  // nearly parallel: lerp is stable
        return Quat{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t}
            .normalized();
    }
    const f32 theta = std::acos(cosTheta);
    const f32 sinTheta = std::sin(theta);
    const f32 wa = std::sin((1.0f - t) * theta) / sinTheta;
    const f32 wb = std::sin(t * theta) / sinTheta;
    return {a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb};
}

}  // namespace vayu
