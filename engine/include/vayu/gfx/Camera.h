#pragma once
#include "vayu/math/Geometry.h"

namespace vayu {

/// Orthographic camera for 2D worlds. +X right, +Y up; `viewHeight` is the number of world
/// units visible vertically. The Renderer overrides `aspect` with the real framebuffer aspect.
struct Camera2D {
    Vec2 position{0.0f, 0.0f};
    f32 rotation = 0.0f;  // radians, counter-clockwise
    f32 viewHeight = 10.0f;
    f32 aspect = 16.0f / 9.0f;

    Vec2 viewSize() const { return {viewHeight * aspect, viewHeight}; }

    Mat4 view() const { return Mat4::rotationZ(-rotation) * Mat4::translation({-position.x, -position.y, 0.0f}); }

    Mat4 projection() const {
        const Vec2 half = viewSize() * 0.5f;
        return Mat4::ortho(-half.x, half.x, -half.y, half.y, -1.0f, 1.0f);
    }

    Mat4 viewProjection() const { return projection() * view(); }

    /// Axis-aligned world rectangle covering the visible area (conservative when rotated).
    Rect visibleBounds() const {
        const Vec2 half = viewSize() * 0.5f;
        const Vec2 corners[4] = {{-half.x, -half.y}, {half.x, -half.y}, {half.x, half.y}, {-half.x, half.y}};
        Vec2 lo{1.0e30f, 1.0e30f};
        Vec2 hi{-1.0e30f, -1.0e30f};
        for (const Vec2& c : corners) {
            const Vec2 w = c.rotated(rotation) + position;
            lo = vmin(lo, w);
            hi = vmax(hi, w);
        }
        return Rect::fromMinMax(lo, hi);
    }

    /// Screen pixels (origin top-left, y down) -> world units.
    Vec2 screenToWorld(Vec2 screenPx, Vec2 screenSize) const {
        const f32 nx = screenPx.x / screenSize.x * 2.0f - 1.0f;
        const f32 ny = 1.0f - screenPx.y / screenSize.y * 2.0f;
        const Vec2 half = viewSize() * 0.5f;
        return Vec2{nx * half.x, ny * half.y}.rotated(rotation) + position;
    }

    /// World units -> screen pixels (origin top-left, y down).
    Vec2 worldToScreen(Vec2 world, Vec2 screenSize) const {
        const Vec2 half = viewSize() * 0.5f;
        const Vec2 local = (world - position).rotated(-rotation);
        return {(local.x / half.x * 0.5f + 0.5f) * screenSize.x, (0.5f - local.y / half.y * 0.5f) * screenSize.y};
    }
};

/// Perspective camera looking from `position` at `target`.
struct Camera3D {
    Vec3 position{0.0f, 0.0f, 5.0f};
    Vec3 target{0.0f, 0.0f, 0.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
    f32 fovY = radians(60.0f);
    f32 nearPlane = 0.1f;
    f32 farPlane = 100.0f;
    f32 aspect = 16.0f / 9.0f;

    Mat4 view() const { return Mat4::lookAt(position, target, up); }
    Mat4 projection() const { return Mat4::perspective(fovY, aspect, nearPlane, farPlane); }
    Mat4 viewProjection() const { return projection() * view(); }
    Frustum frustum() const { return Frustum::fromViewProjection(viewProjection()); }
};

}  // namespace vayu
