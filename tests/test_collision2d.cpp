// Narrow-phase collision routines and ray casts.
#include "TestFramework.h"

#include "vayu/math/Random.h"
#include "vayu/physics/Collision2D.h"

#include <algorithm>

using namespace vayu;
using namespace vayu::phys;

TEST(Collision_CirclesOverlap) {
    Manifold2D m;
    REQUIRE(collideCircles(Pose2D({0, 0}, 0), 1.0f, Pose2D({1.5f, 0}, 0), 1.0f, m));
    CHECK_EQ(m.count, 1);
    CHECK_NEAR(m.normal.x, 1.0, 1e-6);
    CHECK_NEAR(m.normal.y, 0.0, 1e-6);
    CHECK_NEAR(m.points[0].depth, 0.5, 1e-6);
    CHECK_NEAR(m.points[0].point.x, 0.75, 1e-6);  // midway between the two surfaces

    CHECK(!collideCircles(Pose2D({0, 0}, 0), 1.0f, Pose2D({2.5f, 0}, 0), 1.0f, m));
    CHECK(!collideCircles(Pose2D({0, 0}, 0), 1.0f, Pose2D({2.0f, 0}, 0), 1.0f, m));  // exactly touching

    REQUIRE(collideCircles(Pose2D({1, 1}, 0), 1.0f, Pose2D({1, 1}, 0), 1.0f, m));  // coincident centres
    CHECK_NEAR(m.normal.length(), 1.0, 1e-6);
}

TEST(Collision_CircleAgainstBox) {
    const Vec2 half{1.0f, 0.5f};
    Manifold2D m;

    // Resting on the top face: the normal points from the circle (A) down into the box (B).
    REQUIRE(collideCircleBox(Pose2D({0, 0.9f}, 0), 0.5f, Pose2D({0, 0}, 0), half, m));
    CHECK_NEAR(m.normal.x, 0.0, 1e-6);
    CHECK_NEAR(m.normal.y, -1.0, 1e-6);
    CHECK_NEAR(m.points[0].depth, 0.1, 1e-5);
    CHECK_NEAR(m.points[0].point.y, 0.45, 1e-5);
    CHECK(!collideCircleBox(Pose2D({0, 1.1f}, 0), 0.5f, Pose2D({0, 0}, 0), half, m));

    // Touching a corner.
    REQUIRE(collideCircleBox(Pose2D({1.3f, 0.8f}, 0), 0.5f, Pose2D({0, 0}, 0), half, m));
    CHECK_NEAR(m.normal.x, -std::sqrt(0.5), 1e-5);
    CHECK_NEAR(m.normal.y, -std::sqrt(0.5), 1e-5);
    CHECK_NEAR(m.points[0].depth, 0.5 - std::sqrt(0.18), 1e-5);

    // Centre inside the box: leave through the nearest face.
    REQUIRE(collideCircleBox(Pose2D({0.9f, 0.1f}, 0), 0.25f, Pose2D({0, 0}, 0), half, m));
    CHECK_NEAR(m.normal.x, -1.0, 1e-6);
    CHECK_NEAR(m.normal.y, 0.0, 1e-6);
    CHECK_NEAR(m.points[0].depth, 0.35, 1e-5);

    // A rotated box.
    REQUIRE(collideCircleBox(Pose2D({0, 1.4f}, 0), 0.5f, Pose2D({0, 0}, kHalfPi), half, m));
    CHECK_NEAR(m.normal.y, -1.0, 1e-5);
    CHECK_NEAR(m.points[0].depth, 0.1, 1e-5);
}

TEST(Collision_StackedBoxesProduceTwoContacts) {
    const Vec2 half{1.0f, 1.0f};
    Manifold2D m;
    REQUIRE(collideBoxes(Pose2D({0, 0}, 0), half, Pose2D({0, 1.9f}, 0), half, m));
    CHECK_EQ(m.count, 2);
    CHECK_NEAR(m.normal.x, 0.0, 1e-6);
    CHECK_NEAR(m.normal.y, 1.0, 1e-6);
    CHECK_NEAR(m.points[0].depth, 0.1, 1e-5);
    CHECK_NEAR(m.points[1].depth, 0.1, 1e-5);
    CHECK(m.points[0].id != m.points[1].id);
    CHECK_NEAR(std::fabs(m.points[0].point.x), 1.0, 1e-5);
    CHECK_NEAR(m.points[0].point.x, -m.points[1].point.x, 1e-5);
    CHECK_NEAR(m.points[0].point.y, 0.95, 1e-5);

    // Shifted sideways: the incident edge is clipped to the reference face.
    REQUIRE(collideBoxes(Pose2D({0, 0}, 0), half, Pose2D({0.5f, 1.9f}, 0), half, m));
    CHECK_EQ(m.count, 2);
    CHECK_NEAR(std::min(m.points[0].point.x, m.points[1].point.x), -0.5, 1e-5);
    CHECK_NEAR(std::max(m.points[0].point.x, m.points[1].point.x), 1.0, 1e-5);

    // Not touching.
    CHECK(!collideBoxes(Pose2D({0, 0}, 0), half, Pose2D({0, 2.01f}, 0), half, m));
    CHECK(!collideBoxes(Pose2D({0, 0}, 0), half, Pose2D({2.5f, 0.3f}, 0), half, m));
}

TEST(Collision_BoxManifoldIsSymmetricAndStable) {
    const Vec2 half{1.0f, 0.5f};
    const Pose2D a({0, 0}, 0);
    const Pose2D b({0.3f, 0.9f}, 0.0f);
    Manifold2D ab;
    Manifold2D ba;
    REQUIRE(collideBoxes(a, half, b, half, ab));
    REQUIRE(collideBoxes(b, half, a, half, ba));
    CHECK_EQ(ab.count, ba.count);
    CHECK_NEAR(ab.normal.x, -ba.normal.x, 1e-6);
    CHECK_NEAR(ab.normal.y, -ba.normal.y, 1e-6);
    CHECK_NEAR(ab.points[0].depth, ba.points[0].depth, 1e-6);

    // Feature ids must not change when the boxes shift slightly, or warm starting would be lost.
    Manifold2D moved;
    REQUIRE(collideBoxes(a, half, Pose2D({0.31f, 0.9f}, 0.0f), half, moved));
    CHECK_EQ(moved.count, ab.count);
    for (int k = 0; k < ab.count; ++k) CHECK_EQ(moved.points[k].id, ab.points[k].id);
}

TEST(Collision_RotatedBoxTouchesWithItsCorner) {
    // A 45 degree box standing on a corner pokes 0.1 into the top face.
    const f32 diagonal = std::sqrt(2.0f);
    Manifold2D m;
    REQUIRE(collideBoxes(Pose2D({0, 0}, 0), {1.0f, 1.0f}, Pose2D({0, 1.0f + diagonal - 0.1f}, kPi / 4.0f), {1.0f, 1.0f}, m));
    CHECK_EQ(m.count, 1);
    CHECK_NEAR(m.normal.y, 1.0, 1e-5);
    CHECK_NEAR(m.points[0].depth, 0.1, 1e-4);
    CHECK_NEAR(m.points[0].point.x, 0.0, 1e-4);
}

namespace {

/// Independent separating axis test. Returns the penetration depth along the best face axis, i.e. the
/// length of the minimum translation that separates the boxes (negative when they are apart).
f32 referencePenetration(const Pose2D& a, Vec2 ha, const Pose2D& b, Vec2 hb) {
    const Vec2 axes[4] = {a.rotate({1, 0}), a.rotate({0, 1}), b.rotate({1, 0}), b.rotate({0, 1})};
    const Vec2 la[4] = {{-ha.x, -ha.y}, {ha.x, -ha.y}, {ha.x, ha.y}, {-ha.x, ha.y}};
    const Vec2 lb[4] = {{-hb.x, -hb.y}, {hb.x, -hb.y}, {hb.x, hb.y}, {-hb.x, hb.y}};
    f32 smallest = 1.0e9f;
    for (const Vec2& axis : axes) {
        f32 minA = 1e9f, maxA = -1e9f, minB = 1e9f, maxB = -1e9f;
        for (int i = 0; i < 4; ++i) {
            const f32 pa = dot(axis, a.apply(la[i]));
            const f32 pb = dot(axis, b.apply(lb[i]));
            minA = std::min(minA, pa);
            maxA = std::max(maxA, pa);
            minB = std::min(minB, pb);
            maxB = std::max(maxB, pb);
        }
        smallest = std::min(smallest, std::min(maxA - minB, maxB - minA));
    }
    return smallest;
}

}  // namespace

TEST(Collision_BoxesAgreeWithIndependentSAT) {
    Random rng(2024);
    int overlapping = 0;
    int missed = 0;
    int falseHits = 0;
    int badNormal = 0;
    int badDepth = 0;
    int notSeparating = 0;
    for (int round = 0; round < 4000; ++round) {
        const Vec2 ha{rng.range(0.2f, 1.5f), rng.range(0.2f, 1.5f)};
        const Vec2 hb{rng.range(0.2f, 1.5f), rng.range(0.2f, 1.5f)};
        const Pose2D a({rng.range(-1, 1), rng.range(-1, 1)}, rng.range(-kPi, kPi));
        const Pose2D b({rng.range(-2.5f, 2.5f), rng.range(-2.5f, 2.5f)}, rng.range(-kPi, kPi));

        const f32 penetration = referencePenetration(a, ha, b, hb);
        Manifold2D m;
        const bool hit = collideBoxes(a, ha, b, hb, m);
        if (penetration > 1.0e-3f) {
            ++overlapping;
            if (!hit) ++missed;
        }
        if (penetration < -1.0e-3f && hit) ++falseHits;
        if (!hit) continue;

        if (std::fabs(m.normal.length() - 1.0f) > 1e-4f || m.count < 1 || m.count > 2) ++badNormal;
        for (int k = 0; k < m.count; ++k) {
            if (m.points[k].depth < 0.0f || m.points[k].depth > penetration + 1e-3f) ++badDepth;
        }
        // Pushing B along the normal by the minimum translation must separate the boxes.
        const Pose2D moved(b.p + m.normal * (penetration + 2e-3f), std::atan2(b.s, b.c));
        if (referencePenetration(a, ha, moved, hb) > 1e-3f) ++notSeparating;
    }
    CHECK(overlapping > 500);
    CHECK_EQ(falseHits, 0);
    CHECK_EQ(badNormal, 0);
    CHECK_EQ(badDepth, 0);
    CHECK_EQ(notSeparating, 0);
    CHECK(missed * 100 <= overlapping);  // a degenerate clip may drop a handful of deep corner overlaps
}

TEST(Collision_RaycastCircle) {
    f32 t = 0.0f;
    Vec2 n;
    REQUIRE(raycastCircle({5, 0}, 1.0f, {0, 0}, {10, 0}, t, n));
    CHECK_NEAR(t, 0.4, 1e-6);
    CHECK_NEAR(n.x, -1.0, 1e-6);

    CHECK(!raycastCircle({5, 3}, 1.0f, {0, 0}, {10, 0}, t, n));   // passes beside it
    CHECK(!raycastCircle({5, 0}, 1.0f, {0, 0}, {3, 0}, t, n));    // stops short
    CHECK(!raycastCircle({-5, 0}, 1.0f, {0, 0}, {10, 0}, t, n));  // behind the start

    REQUIRE(raycastCircle({0.2f, 0}, 1.0f, {0, 0}, {10, 0}, t, n));  // starts inside
    CHECK_NEAR(t, 0.0, 1e-9);
    CHECK_NEAR(n.x, -1.0, 1e-6);
}

TEST(Collision_RaycastBox) {
    f32 t = 0.0f;
    Vec2 n;
    REQUIRE(raycastBox(Pose2D({5, 0}, 0), {1.0f, 0.5f}, {0, 0.2f}, {10, 0.2f}, t, n));
    CHECK_NEAR(t, 0.4, 1e-6);
    CHECK_NEAR(n.x, -1.0, 1e-6);
    CHECK_NEAR(n.y, 0.0, 1e-6);

    REQUIRE(raycastBox(Pose2D({0, 0}, 0), {1.0f, 0.5f}, {0, 4}, {0, -4}, t, n));  // from above
    CHECK_NEAR(t, 3.5 / 8.0, 1e-6);
    CHECK_NEAR(n.y, 1.0, 1e-6);

    REQUIRE(raycastBox(Pose2D({0, 0}, 0), {1.0f, 0.5f}, {4, 0}, {-4, 0}, t, n));  // from the right
    CHECK_NEAR(n.x, 1.0, 1e-6);

    REQUIRE(raycastBox(Pose2D({0, 0}, kHalfPi), {1.0f, 0.5f}, {0, 4}, {0, -4}, t, n));  // rotated: now 1 tall
    CHECK_NEAR(t, 3.0 / 8.0, 1e-5);

    CHECK(!raycastBox(Pose2D({0, 0}, 0), {1.0f, 0.5f}, {-4, 2}, {4, 2}, t, n));  // parallel, outside the slab
    CHECK(!raycastBox(Pose2D({0, 0}, 0), {1.0f, 0.5f}, {-4, 0}, {-2, 0}, t, n)); // too short
    REQUIRE(raycastBox(Pose2D({0, 0}, 0), {1.0f, 0.5f}, {0.1f, 0}, {4, 0}, t, n));  // starts inside
    CHECK_NEAR(t, 0.0, 1e-9);
}

TEST(Collision_PointTests) {
    CHECK(pointInCircle({1, 1}, 0.5f, {1.2f, 1.1f}));
    CHECK(!pointInCircle({1, 1}, 0.5f, {1.5f, 1.5f}));
    CHECK(pointInBox(Pose2D({0, 0}, kHalfPi), {1.0f, 0.5f}, {0.2f, 0.9f}));   // inside only because of the rotation
    CHECK(!pointInBox(Pose2D({0, 0}, kHalfPi), {1.0f, 0.5f}, {0.9f, 0.2f}));
}
