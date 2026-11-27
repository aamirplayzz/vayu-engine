#pragma once
// Bounding volumes and view-frustum culling.
#include "vayu/math/Mat4.h"

#include <limits>

namespace vayu {

struct Rect {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 w = 0.0f;
    f32 h = 0.0f;

    constexpr Rect() = default;
    constexpr Rect(f32 x_, f32 y_, f32 w_, f32 h_) : x(x_), y(y_), w(w_), h(h_) {}

    static constexpr Rect fromMinMax(Vec2 lo, Vec2 hi) { return {lo.x, lo.y, hi.x - lo.x, hi.y - lo.y}; }

    constexpr Vec2 min() const { return {x, y}; }
    constexpr Vec2 max() const { return {x + w, y + h}; }
    constexpr Vec2 center() const { return {x + w * 0.5f, y + h * 0.5f}; }
    constexpr bool contains(Vec2 p) const { return p.x >= x && p.y >= y && p.x <= x + w && p.y <= y + h; }
    constexpr bool overlaps(const Rect& o) const {
        return x <= o.x + o.w && o.x <= x + w && y <= o.y + o.h && o.y <= y + h;
    }
    constexpr Rect expanded(f32 margin) const {
        return {x - margin, y - margin, w + 2.0f * margin, h + 2.0f * margin};
    }
};

struct Sphere {
    Vec3 center;
    f32 radius = 0.0f;
};

/// Axis-aligned bounding box. A default-constructed box is "empty" (min > max).
struct AABB {
    Vec3 min{std::numeric_limits<f32>::max(), std::numeric_limits<f32>::max(), std::numeric_limits<f32>::max()};
    Vec3 max{std::numeric_limits<f32>::lowest(), std::numeric_limits<f32>::lowest(),
             std::numeric_limits<f32>::lowest()};

    bool valid() const { return min.x <= max.x && min.y <= max.y && min.z <= max.z; }
    void expand(Vec3 p) {
        min = vmin(min, p);
        max = vmax(max, p);
    }
    void expand(const AABB& o) {
        if (!o.valid()) return;
        expand(o.min);
        expand(o.max);
    }
    Vec3 center() const { return (min + max) * 0.5f; }
    /// Half-size along each axis.
    Vec3 extents() const { return (max - min) * 0.5f; }

    /// Tight box around this box after an affine transform (Arvo's method).
    AABB transformed(const Mat4& t) const {
        if (!valid()) return *this;
        const Vec3 c = t.transformPoint(center());
        const Vec3 e = extents();
        Vec3 ne;
        ne.x = std::fabs(t.at(0, 0)) * e.x + std::fabs(t.at(0, 1)) * e.y + std::fabs(t.at(0, 2)) * e.z;
        ne.y = std::fabs(t.at(1, 0)) * e.x + std::fabs(t.at(1, 1)) * e.y + std::fabs(t.at(1, 2)) * e.z;
        ne.z = std::fabs(t.at(2, 0)) * e.x + std::fabs(t.at(2, 1)) * e.y + std::fabs(t.at(2, 2)) * e.z;
        AABB out;
        out.min = c - ne;
        out.max = c + ne;
        return out;
    }
};

struct Plane {
    Vec3 normal{0.0f, 1.0f, 0.0f};
    f32 d = 0.0f;

    /// Signed distance; positive on the side the normal points to.
    f32 distance(Vec3 p) const { return dot(normal, p) + d; }
    void normalize() {
        const f32 len = normal.length();
        if (len > kEpsilon) {
            normal = normal * (1.0f / len);
            d /= len;
        }
    }
};

/// Six clip planes with normals pointing inwards.
struct Frustum {
    Plane planes[6];  // left, right, bottom, top, near, far

    /// Gribb/Hartmann extraction from a combined view-projection matrix.
    static Frustum fromViewProjection(const Mat4& vp) {
        auto row = [&vp](int r) { return Vec4{vp.at(r, 0), vp.at(r, 1), vp.at(r, 2), vp.at(r, 3)}; };
        const Vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
        const Vec4 eq[6] = {r3 + r0, r3 - r0, r3 + r1, r3 - r1, r3 + r2, r3 - r2};
        Frustum f;
        for (int i = 0; i < 6; ++i) {
            f.planes[i].normal = eq[i].xyz();
            f.planes[i].d = eq[i].w;
            f.planes[i].normalize();
        }
        return f;
    }

    bool intersects(const Sphere& s) const {
        for (const Plane& p : planes) {
            if (p.distance(s.center) < -s.radius) return false;
        }
        return true;
    }

    bool intersects(const AABB& box) const {
        if (!box.valid()) return false;
        for (const Plane& p : planes) {
            const Vec3 farthest{p.normal.x >= 0.0f ? box.max.x : box.min.x, p.normal.y >= 0.0f ? box.max.y : box.min.y,
                                p.normal.z >= 0.0f ? box.max.z : box.min.z};
            if (p.distance(farthest) < 0.0f) return false;
        }
        return true;
    }
};

}  // namespace vayu
