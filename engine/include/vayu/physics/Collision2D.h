#pragma once
// Narrow-phase collision routines for the 2D physics module. Pure functions on poses and
// shape dimensions; they know nothing about bodies or worlds, which keeps them easy to test.
#include "vayu/math/Math.h"
#include "vayu/math/Vec2.h"

namespace vayu::phys {

/// Position + rotation with the sine/cosine cached.
struct Pose2D {
    Vec2 p;
    f32 c = 1.0f;
    f32 s = 0.0f;

    Pose2D() = default;
    Pose2D(Vec2 position, f32 angle) : p(position), c(std::cos(angle)), s(std::sin(angle)) {}

    Vec2 rotate(Vec2 v) const { return {c * v.x - s * v.y, s * v.x + c * v.y}; }
    Vec2 inverseRotate(Vec2 v) const { return {c * v.x + s * v.y, -s * v.x + c * v.y}; }
    Vec2 apply(Vec2 local) const { return p + rotate(local); }
    Vec2 applyInverse(Vec2 world) const { return inverseRotate(world - p); }
};

struct ContactPoint {
    Vec2 point;       // world space, midway between the two surfaces
    f32 depth = 0.0f; // penetration depth, > 0 while overlapping
    u32 id = 0;       // identifies the geometric feature; stable between frames for warm starting
};

/// Up to two contact points that share a normal.
struct Manifold2D {
    Vec2 normal;  // unit vector pointing from shape A towards shape B
    ContactPoint points[2];
    int count = 0;
};

/// Each function returns true when the shapes overlap and fills `out`; the normal always points from
/// the first shape to the second.
bool collideCircles(const Pose2D& a, f32 radiusA, const Pose2D& b, f32 radiusB, Manifold2D& out);
bool collideCircleBox(const Pose2D& circle, f32 radius, const Pose2D& box, Vec2 halfExtents, Manifold2D& out);
bool collideBoxes(const Pose2D& a, Vec2 halfA, const Pose2D& b, Vec2 halfB, Manifold2D& out);

/// Segment p1 -> p2. On a hit `fraction` is in [0,1] along the segment and `normal` points against
/// the ray. A segment that starts inside the shape hits at fraction 0.
bool raycastCircle(Vec2 center, f32 radius, Vec2 p1, Vec2 p2, f32& fraction, Vec2& normal);
bool raycastBox(const Pose2D& box, Vec2 halfExtents, Vec2 p1, Vec2 p2, f32& fraction, Vec2& normal);

bool pointInCircle(Vec2 center, f32 radius, Vec2 p);
bool pointInBox(const Pose2D& box, Vec2 halfExtents, Vec2 p);

}  // namespace vayu::phys
