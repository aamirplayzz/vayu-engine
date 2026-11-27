#include "vayu/physics/Collision2D.h"

#include <cfloat>
#include <utility>

namespace vayu::phys {
namespace {

// ---------------------------------------------------------------- box polygons

struct Poly {
    Vec2 v[4];  // counter-clockwise
    Vec2 n[4];  // outward normal of edge i (v[i] -> v[i+1])
};

Poly makePoly(const Pose2D& pose, Vec2 h) {
    static const Vec2 kNormals[4] = {{0.0f, -1.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f}};
    const Vec2 local[4] = {{-h.x, -h.y}, {h.x, -h.y}, {h.x, h.y}, {-h.x, h.y}};
    Poly poly;
    for (int i = 0; i < 4; ++i) {
        poly.v[i] = pose.apply(local[i]);
        poly.n[i] = pose.rotate(kNormals[i]);
    }
    return poly;
}

/// Largest signed distance by which polygon b is in front of any edge plane of polygon a
/// (negative = overlapping on every edge). `edge` receives the edge with the largest value.
f32 maxSeparation(const Poly& a, const Poly& b, int& edge) {
    f32 best = -FLT_MAX;
    edge = 0;
    for (int i = 0; i < 4; ++i) {
        f32 minDistance = FLT_MAX;
        for (int j = 0; j < 4; ++j) {
            const f32 d = dot(a.n[i], b.v[j] - a.v[i]);
            if (d < minDistance) minDistance = d;
        }
        if (minDistance > best) {
            best = minDistance;
            edge = i;
        }
    }
    return best;
}

struct ClipVertex {
    Vec2 v;
    u32 id = 0;
};

/// Keeps the part of segment `in` that lies behind the plane dot(n, x) = offset.
int clipToPlane(ClipVertex out[2], const ClipVertex in[2], Vec2 n, f32 offset, u32 planeTag) {
    int count = 0;
    const f32 d0 = dot(n, in[0].v) - offset;
    const f32 d1 = dot(n, in[1].v) - offset;
    if (d0 <= 0.0f) out[count++] = in[0];
    if (d1 <= 0.0f) out[count++] = in[1];
    if (d0 * d1 < 0.0f) {
        const f32 t = d0 / (d0 - d1);
        out[count].v = in[0].v + (in[1].v - in[0].v) * t;
        out[count].id = (d0 > 0.0f ? in[0].id : in[1].id) | (planeTag << 16);  // remember which plane cut it
        ++count;
    }
    return count;
}

}  // namespace

// ---------------------------------------------------------------- overlap tests

bool collideCircles(const Pose2D& a, f32 radiusA, const Pose2D& b, f32 radiusB, Manifold2D& out) {
    const Vec2 d = b.p - a.p;
    const f32 radius = radiusA + radiusB;
    const f32 distSq = d.lengthSq();
    if (distSq >= radius * radius) return false;

    const f32 dist = std::sqrt(distSq);
    const Vec2 n = dist > kEpsilon ? d / dist : Vec2{0.0f, 1.0f};
    const f32 depth = radius - dist;
    out.normal = n;
    out.count = 1;
    out.points[0] = {a.p + n * (radiusA - 0.5f * depth), depth, 0};
    return true;
}

bool collideCircleBox(const Pose2D& circle, f32 radius, const Pose2D& box, Vec2 half, Manifold2D& out) {
    const Vec2 c = box.applyInverse(circle.p);  // circle centre in the box's frame
    const Vec2 clamped{clamp(c.x, -half.x, half.x), clamp(c.y, -half.y, half.y)};
    const Vec2 d = c - clamped;
    const f32 distSq = d.lengthSq();

    if (distSq > 0.0f) {  // centre outside the box: nearest feature is a face or a corner
        if (distSq >= radius * radius) return false;
        const f32 dist = std::sqrt(distSq);
        const Vec2 boxToCircle = box.rotate(d / dist);
        const f32 depth = radius - dist;
        out.normal = -boxToCircle;  // from the circle (A) to the box (B)
        out.count = 1;
        out.points[0] = {box.apply(clamped) - boxToCircle * (0.5f * depth), depth, 0};
        return true;
    }

    // Centre inside the box: leave through the nearest face.
    const f32 penX = half.x - std::fabs(c.x);
    const f32 penY = half.y - std::fabs(c.y);
    Vec2 outward;
    Vec2 surface = c;
    f32 inside;
    if (penX < penY) {
        const f32 sign = c.x < 0.0f ? -1.0f : 1.0f;
        outward = {sign, 0.0f};
        surface.x = sign * half.x;
        inside = penX;
    } else {
        const f32 sign = c.y < 0.0f ? -1.0f : 1.0f;
        outward = {0.0f, sign};
        surface.y = sign * half.y;
        inside = penY;
    }
    const Vec2 boxToCircle = box.rotate(outward);
    const f32 depth = radius + inside;
    out.normal = -boxToCircle;
    out.count = 1;
    out.points[0] = {box.apply(surface) - boxToCircle * (0.5f * depth), depth, 0};
    return true;
}

bool collideBoxes(const Pose2D& a, Vec2 halfA, const Pose2D& b, Vec2 halfB, Manifold2D& out) {
    const Poly polyA = makePoly(a, halfA);
    const Poly polyB = makePoly(b, halfB);

    int edgeA = 0;
    int edgeB = 0;
    const f32 separationA = maxSeparation(polyA, polyB, edgeA);
    if (separationA > 0.0f) return false;
    const f32 separationB = maxSeparation(polyB, polyA, edgeB);
    if (separationB > 0.0f) return false;

    // The reference face belongs to the polygon with the larger separation. A small bias towards A
    // keeps the choice from flip-flopping when both are almost equal.
    const bool flip = separationB > separationA + 0.0005f;
    const Poly& ref = flip ? polyB : polyA;
    const Poly& inc = flip ? polyA : polyB;
    const int refEdge = flip ? edgeB : edgeA;
    const Vec2 refNormal = ref.n[refEdge];

    // Incident edge: the edge of the other polygon that faces the reference face most directly.
    int incEdge = 0;
    f32 minDot = FLT_MAX;
    for (int i = 0; i < 4; ++i) {
        const f32 d = dot(refNormal, inc.n[i]);
        if (d < minDot) {
            minDot = d;
            incEdge = i;
        }
    }
    const int incNext = (incEdge + 1) & 3;
    ClipVertex incident[2] = {{inc.v[incEdge], static_cast<u32>(incEdge)}, {inc.v[incNext], static_cast<u32>(incNext)}};

    // Clip it against the side planes of the reference edge.
    const Vec2 v1 = ref.v[refEdge];
    const Vec2 v2 = ref.v[(refEdge + 1) & 3];
    const Vec2 tangent = (v2 - v1).normalized();
    ClipVertex clipped1[2];
    ClipVertex clipped2[2];
    if (clipToPlane(clipped1, incident, -tangent, -dot(tangent, v1), 1) < 2) return false;
    if (clipToPlane(clipped2, clipped1, tangent, dot(tangent, v2), 2) < 2) return false;

    out.normal = flip ? -refNormal : refNormal;
    out.count = 0;
    const f32 frontOffset = dot(refNormal, v1);
    for (const ClipVertex& cv : clipped2) {
        const f32 separation = dot(refNormal, cv.v) - frontOffset;
        if (separation > 0.0f) continue;  // beyond the reference face: not touching
        ContactPoint& cp = out.points[out.count++];
        cp.point = cv.v - refNormal * (0.5f * separation);
        cp.depth = -separation;
        cp.id = cv.id | (static_cast<u32>(refEdge) << 24) | (flip ? 0x80000000u : 0u);
    }
    return out.count > 0;
}

// ---------------------------------------------------------------- queries

bool pointInCircle(Vec2 center, f32 radius, Vec2 p) { return (p - center).lengthSq() <= radius * radius; }

bool pointInBox(const Pose2D& box, Vec2 half, Vec2 p) {
    const Vec2 l = box.applyInverse(p);
    return std::fabs(l.x) <= half.x && std::fabs(l.y) <= half.y;
}

bool raycastCircle(Vec2 center, f32 radius, Vec2 p1, Vec2 p2, f32& fraction, Vec2& normal) {
    const Vec2 d = p2 - p1;
    const Vec2 f = p1 - center;
    const f32 c = f.lengthSq() - radius * radius;
    const f32 length = d.length();
    const Vec2 against = length > kEpsilon ? d / -length : Vec2{0.0f, 1.0f};
    if (c <= 0.0f) {  // starts inside
        fraction = 0.0f;
        normal = against;
        return true;
    }
    const f32 a = dot(d, d);
    if (a < kEpsilon * kEpsilon) return false;
    const f32 b = dot(f, d);  // half of the usual quadratic coefficient
    const f32 disc = b * b - a * c;
    if (disc < 0.0f) return false;
    const f32 t = (-b - std::sqrt(disc)) / a;
    if (t < 0.0f || t > 1.0f) return false;
    fraction = t;
    normal = (p1 + d * t - center).normalized();
    return true;
}

bool raycastBox(const Pose2D& box, Vec2 half, Vec2 p1, Vec2 p2, f32& fraction, Vec2& normal) {
    const Vec2 o = box.applyInverse(p1);
    const Vec2 d = box.applyInverse(p2) - o;
    const f32 length = (p2 - p1).length();
    const Vec2 against = length > kEpsilon ? (p1 - p2) / length : Vec2{0.0f, 1.0f};

    f32 tMin = 0.0f;
    f32 tMax = 1.0f;
    Vec2 localNormal;
    bool entered = false;
    const f32 origin[2] = {o.x, o.y};
    const f32 dir[2] = {d.x, d.y};
    const f32 ext[2] = {half.x, half.y};
    for (int axis = 0; axis < 2; ++axis) {
        if (std::fabs(dir[axis]) < kEpsilon) {
            if (origin[axis] < -ext[axis] || origin[axis] > ext[axis]) return false;  // parallel and outside
            continue;
        }
        f32 t1 = (-ext[axis] - origin[axis]) / dir[axis];
        f32 t2 = (ext[axis] - origin[axis]) / dir[axis];
        f32 sign = -1.0f;  // entering through the "-ext" face of this axis
        if (t1 > t2) {
            std::swap(t1, t2);
            sign = 1.0f;
        }
        if (t1 > tMin) {
            tMin = t1;
            localNormal = axis == 0 ? Vec2{sign, 0.0f} : Vec2{0.0f, sign};
            entered = true;
        }
        if (t2 < tMax) tMax = t2;
        if (tMin > tMax) return false;
    }
    fraction = tMin;
    normal = entered ? box.rotate(localNormal) : against;  // not entered => the segment starts inside
    return true;
}

}  // namespace vayu::phys
