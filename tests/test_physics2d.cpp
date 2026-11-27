// 2D physics world: dynamics, stacking, friction, events, sleeping, filtering and queries.
#include "TestFramework.h"

#include "vayu/math/Random.h"
#include "vayu/physics/Physics2D.h"

#include <algorithm>
#include <cstring>

using namespace vayu;

namespace {

constexpr f32 kDt = 1.0f / 60.0f;

BodyId addGround(Physics2D& w, f32 halfWidth = 30.0f, f32 friction = 0.6f) {
    BodyDesc d;
    d.type = BodyType::Static;
    d.shape = Shape::box(halfWidth, 0.5f);
    d.position = {0.0f, -0.5f};  // its top face is the line y = 0
    d.friction = friction;
    return w.createBody(d);
}

BodyId addBox(Physics2D& w, Vec2 position, f32 half = 0.5f, f32 friction = 0.6f) {
    BodyDesc d;
    d.shape = Shape::box(half, half);
    d.position = position;
    d.friction = friction;
    return w.createBody(d);
}

BodyId addBall(Physics2D& w, Vec2 position, f32 radius = 0.5f, f32 restitution = 0.0f) {
    BodyDesc d;
    d.shape = Shape::circle(radius);
    d.position = position;
    d.restitution = restitution;
    return w.createBody(d);
}

void run(Physics2D& w, f32 seconds) {
    const int steps = static_cast<int>(seconds / kDt + 0.5f);
    for (int i = 0; i < steps; ++i) w.step(kDt);
}

Physics2DConfig zeroGravity() {
    Physics2DConfig c;
    c.gravity = {0.0f, 0.0f};
    return c;
}

}  // namespace

TEST(Physics_BallComesToRestOnTheGround) {
    Physics2D w;
    addGround(w);
    const BodyId ball = addBall(w, {0.0f, 3.0f});
    run(w, 3.0f);
    CHECK_NEAR(w.position(ball).y, 0.5, 0.02);
    CHECK_NEAR(w.position(ball).x, 0.0, 0.01);
    CHECK_NEAR(w.velocity(ball).length(), 0.0, 0.01);
    CHECK(!w.isAwake(ball));
}

TEST(Physics_RestitutionSetsTheBounceHeight) {
    Physics2D w;
    addGround(w);
    const BodyId ball = addBall(w, {0.0f, 5.0f}, 0.25f, 0.8f);
    bool bounced = false;
    f32 peak = 0.0f;
    f32 previousVy = 0.0f;
    for (int i = 0; i < 400; ++i) {
        w.step(kDt);
        const f32 vy = w.velocity(ball).y;
        if (!bounced && previousVy < -1.0f && vy > 0.0f) bounced = true;
        if (bounced) peak = std::max(peak, w.position(ball).y);
        previousVy = vy;
        if (bounced && vy < 0.0f && peak > 1.0f) break;  // passed the top of the first bounce
    }
    REQUIRE(bounced);
    const f32 dropHeight = 5.0f - 0.25f;
    const f32 expected = 0.25f + 0.8f * 0.8f * dropHeight;
    CHECK_NEAR(peak, expected, 0.15 * expected);
}

TEST(Physics_BoxRestsWithoutJitterOrDrift) {
    Physics2D w;
    addGround(w);
    const BodyId box = addBox(w, {0.0f, 0.6f});
    run(w, 5.0f);
    CHECK_NEAR(w.position(box).y, 0.5, 0.02);
    CHECK_NEAR(w.position(box).x, 0.0, 0.01);
    CHECK_NEAR(w.angle(box), 0.0, 0.01);
    CHECK(!w.isAwake(box));
}

TEST(Physics_StackOfBoxesStaysStanding) {
    Physics2D w;
    addGround(w);
    std::vector<BodyId> boxes;
    for (int i = 0; i < 6; ++i) boxes.push_back(addBox(w, {0.0f, 0.5f + 1.001f * static_cast<f32>(i)}));
    run(w, 10.0f);
    for (const BodyId id : boxes) CHECK_NEAR(w.position(id).x, 0.0, 0.05);
    CHECK(w.position(boxes.back()).y > 5.3f);
    CHECK(w.position(boxes.back()).y < 5.55f);
    CHECK(!w.isAwake(boxes.back()));
}

TEST(Physics_PyramidOfBoxesSettles) {
    Physics2D w;
    addGround(w);
    std::vector<BodyId> boxes;
    for (int row = 0; row < 5; ++row) {
        for (int col = 0; col < 5 - row; ++col) {
            const f32 x = (static_cast<f32>(col) - static_cast<f32>(4 - row) * 0.5f) * 1.05f;
            boxes.push_back(addBox(w, {x, 0.5f + static_cast<f32>(row) * 1.02f}));
        }
    }
    const Vec2 top = w.position(boxes.back());
    run(w, 8.0f);
    CHECK_NEAR(w.position(boxes.back()).x, top.x, 0.1);
    CHECK_NEAR(w.position(boxes.back()).y, top.y, 0.25);
    for (const BodyId id : boxes) CHECK(std::fabs(w.angle(id)) < 0.05f);
}

TEST(Physics_FrictionDecidesWhetherABoxSlides) {
    for (const f32 mu : {0.8f, 0.05f}) {
        Physics2D w;
        const f32 slope = radians(20.0f);
        BodyDesc ramp;
        ramp.type = BodyType::Static;
        ramp.shape = Shape::box(8.0f, 0.25f);
        ramp.angle = slope;
        ramp.friction = mu;
        w.createBody(ramp);

        const Vec2 up{-std::sin(slope), std::cos(slope)};
        BodyDesc d;
        d.shape = Shape::box(0.25f, 0.25f);
        d.friction = mu;
        d.angle = slope;
        d.position = up * (0.25f + 0.25f + 0.01f);
        const BodyId box = w.createBody(d);
        run(w, 2.0f);

        const f32 travelled = (w.position(box) - d.position).length();
        if (mu > 0.5f) {
            CHECK(travelled < 0.1f);  // tan(20 deg) = 0.36 < 0.8: it stays put
        } else {
            CHECK(travelled > 2.0f);  // acceleration is about 2.9 m/s^2, so roughly 5.8 m in two seconds
        }
    }
}

TEST(Physics_CircleRollsDownASlope) {
    Physics2D w;
    const f32 slope = radians(15.0f);
    BodyDesc ramp;
    ramp.type = BodyType::Static;
    ramp.shape = Shape::box(20.0f, 0.25f);
    ramp.angle = slope;
    ramp.friction = 0.9f;
    w.createBody(ramp);

    BodyDesc ball;
    ball.shape = Shape::circle(0.4f);
    ball.friction = 0.9f;
    ball.angularDamping = 0.0f;
    ball.position = phys::Pose2D({0.0f, 0.0f}, slope).apply({4.0f, 0.25f + 0.4f + 0.01f});  // 4 m up the slope
    const BodyId id = w.createBody(ball);
    run(w, 1.5f);

    const Vec2 v = w.velocity(id);
    CHECK(v.length() > 1.5f);
    CHECK_NEAR(std::fabs(w.angularVelocity(id)) * 0.4f, v.length(), 0.2 * v.length());  // rolling, not sliding
}

TEST(Physics_ElasticCollisionConservesMomentum) {
    Physics2D w(zeroGravity());
    BodyDesc d;
    d.shape = Shape::circle(0.5f);
    d.restitution = 1.0f;
    d.linearDamping = 0.0f;
    d.position = {-3.0f, 0.0f};
    d.velocity = {3.0f, 0.0f};
    const BodyId a = w.createBody(d);
    d.position = {2.0f, 0.0f};
    d.velocity = {0.0f, 0.0f};
    const BodyId b = w.createBody(d);
    run(w, 2.0f);
    const Vec2 pa = w.velocity(a) * w.mass(a);
    const Vec2 pb = w.velocity(b) * w.mass(b);
    CHECK_NEAR((pa + pb).x, 3.0 * w.mass(a), 0.02);
    CHECK_NEAR(w.velocity(a).x, 0.0, 0.15);  // equal masses swap velocities
    CHECK_NEAR(w.velocity(b).x, 3.0, 0.15);
}

TEST(Physics_SensorsReportOverlapsWithoutColliding) {
    Physics2D w;
    addGround(w);
    BodyDesc zone;
    zone.type = BodyType::Static;
    zone.isSensor = true;
    zone.shape = Shape::box(2.0f, 0.5f);
    zone.position = {0.0f, 3.0f};
    const BodyId sensor = w.createBody(zone);
    const BodyId ball = addBall(w, {0.0f, 6.0f});

    int began = 0;
    int ended = 0;
    for (int i = 0; i < 200; ++i) {
        w.step(kDt);
        for (const ContactEvent& e : w.beginContacts()) {
            if (e.sensor && (e.a == sensor || e.b == sensor)) ++began;
        }
        for (const ContactEvent& e : w.endContacts()) {
            if (e.sensor && (e.a == sensor || e.b == sensor)) ++ended;
        }
    }
    CHECK_EQ(began, 1);
    CHECK_EQ(ended, 1);
    CHECK_NEAR(w.position(ball).y, 0.5, 0.05);  // it fell straight through the zone and onto the ground
}

TEST(Physics_ContactEventsReportTheImpact) {
    Physics2D w;
    const BodyId ground = addGround(w);
    const BodyId ball = addBall(w, {0.0f, 2.0f}, 0.5f, 0.5f);
    f32 impactSpeed = 0.0f;
    f32 reported = -1.0f;
    int ends = 0;
    for (int i = 0; i < 120; ++i) {
        const f32 before = -w.velocity(ball).y;
        w.step(kDt);
        for (const ContactEvent& e : w.beginContacts()) {
            if (!e.sensor && reported < 0.0f && (e.a == ground || e.b == ground)) {
                reported = e.impulse;
                impactSpeed = before;
                CHECK_NEAR(std::fabs(e.normal.y), 1.0, 1e-3);
            }
        }
        ends += static_cast<int>(w.endContacts().size());
    }
    REQUIRE(reported > 0.0f);
    // The ball bounces back with half the speed, so the impulse is mass * speed * (1 + 0.5).
    CHECK_NEAR(reported, w.mass(ball) * impactSpeed * 1.5f, 0.2 * reported);
    CHECK(ends >= 1);
}

TEST(Physics_CollisionFilteringLetsBodiesPassThrough) {
    Physics2D w;
    addGround(w);
    BodyDesc d;
    d.shape = Shape::circle(0.5f);
    d.position = {-2.0f, 2.0f};
    d.maskBits = 0x0002;  // the ground is category 0x0001
    const BodyId ghost = w.createBody(d);
    d.position = {2.0f, 2.0f};
    d.maskBits = 0xFFFF;
    const BodyId solid = w.createBody(d);
    run(w, 2.0f);
    CHECK(w.position(ghost).y < -5.0f);
    CHECK_NEAR(w.position(solid).y, 0.5, 0.03);
}

TEST(Physics_SleepingBodiesWakeWhenHitOrWhenTheirSupportDisappears) {
    Physics2D w;
    addGround(w);
    const BodyId lower = addBox(w, {0.0f, 0.5f});
    const BodyId upper = addBox(w, {0.0f, 1.51f});
    run(w, 3.0f);
    REQUIRE(!w.isAwake(lower));
    REQUIRE(!w.isAwake(upper));

    // A box dropped next to the pile wakes whatever it hits.
    const BodyId falling = addBox(w, {0.2f, 6.0f});
    bool woke = false;
    for (int i = 0; i < 120 && !woke; ++i) {
        w.step(kDt);
        woke = w.isAwake(upper) || w.isAwake(lower);
    }
    CHECK(woke);
    run(w, 4.0f);
    CHECK(!w.isAwake(falling));

    // Removing the support wakes the box above it and lets it fall.
    w.destroyBody(lower);
    CHECK(w.isAwake(upper));
    run(w, 2.0f);
    CHECK(w.position(upper).y < 1.2f);
}

TEST(Physics_KinematicPlatformCarriesABox) {
    Physics2D w;
    BodyDesc platform;
    platform.type = BodyType::Kinematic;
    platform.shape = Shape::box(4.0f, 0.25f);
    platform.position = {0.0f, -0.25f};
    platform.velocity = {1.0f, 0.0f};
    platform.friction = 0.9f;
    const BodyId p = w.createBody(platform);
    const BodyId box = addBox(w, {0.0f, 0.55f}, 0.5f, 0.9f);
    run(w, 2.5f);
    CHECK_NEAR(w.position(p).x, 2.5, 0.05);
    CHECK_NEAR(w.position(box).x, 2.5, 0.3);   // carried along by friction
    CHECK_NEAR(w.position(box).y, 0.5, 0.03);
    CHECK(w.isAwake(box));                     // a moving platform never lets it fall asleep
}

TEST(Physics_ForcesAndImpulses) {
    Physics2D w(zeroGravity());
    const BodyId ball = addBall(w, {0, 0});
    const f32 m = w.mass(ball);

    w.applyImpulse(ball, {m * 2.0f, 0.0f});
    CHECK_NEAR(w.velocity(ball).x, 2.0, 1e-5);

    w.setVelocity(ball, {0, 0});
    w.applyForce(ball, {0.0f, m * 6.0f});
    w.step(kDt);
    CHECK_NEAR(w.velocity(ball).y, 6.0 * kDt, 1e-4);  // 6 m/s^2 for one step
    w.step(kDt);
    CHECK_NEAR(w.velocity(ball).y, 6.0 * kDt, 1e-4);  // the force lasted for one step only

    const BodyId box = addBox(w, {10, 0});
    w.applyTorque(box, 5.0f);
    w.step(kDt);
    CHECK(w.angularVelocity(box) > 0.0f);

    const BodyId off = addBox(w, {20, 0});
    w.applyImpulseAt(off, {0.0f, 1.0f}, {20.5f, 0.0f});  // pushing the right edge up spins it counter-clockwise
    CHECK(w.angularVelocity(off) > 0.0f);
    CHECK(w.velocity(off).y > 0.0f);

    BodyDesc fixed;
    fixed.type = BodyType::Static;
    const BodyId wall = w.createBody(fixed);
    w.applyImpulse(wall, {100.0f, 0.0f});
    w.setVelocity(wall, {5.0f, 0.0f});
    w.step(kDt);
    CHECK_EQ(w.velocity(wall).x, 0.0f);
    CHECK_EQ(w.position(wall).x, 0.0f);
}

TEST(Physics_FixedRotationBodiesDoNotSpin) {
    Physics2D w;
    addGround(w);
    BodyDesc d;
    d.shape = Shape::box(0.5f, 0.5f);
    d.fixedRotation = true;
    d.position = {0.0f, 3.0f};
    d.angle = 0.0f;
    const BodyId box = w.createBody(d);
    BodyDesc ledge;
    ledge.type = BodyType::Static;
    ledge.shape = Shape::box(0.5f, 0.5f);
    ledge.position = {0.9f, 0.5f};  // the falling box lands half on it
    w.createBody(ledge);
    w.setVelocity(box, {0.3f, 0.0f});
    run(w, 3.0f);
    CHECK_NEAR(w.angle(box), 0.0, 1e-6);
    CHECK_EQ(w.angularVelocity(box), 0.0f);
}

TEST(Physics_HandlesAreGenerational) {
    Physics2D w;
    const BodyId a = addBall(w, {1, 2});
    CHECK(w.valid(a));
    CHECK_EQ(w.bodyCount(), 1u);
    w.destroyBody(a);
    CHECK(!w.valid(a));
    CHECK_EQ(w.bodyCount(), 0u);
    const BodyId b = addBall(w, {3, 4});  // reuses the slot
    CHECK_EQ(b.index, a.index);
    CHECK(b != a);
    CHECK(w.valid(b));
    CHECK(!w.valid(a));

    // Stale handles are harmless.
    w.setVelocity(a, {100, 100});
    w.applyImpulse(a, {1, 1});
    CHECK_NEAR(w.velocity(b).x, 0.0, 1e-9);
    CHECK_NEAR(w.position(a).x, 0.0, 1e-9);
    w.destroyBody(a);
    CHECK(w.valid(b));
    CHECK(!w.valid(kNullBody));
}

TEST(Physics_Queries) {
    Physics2D w;
    const BodyId ground = addGround(w);
    BodyDesc d;
    d.shape = Shape::circle(1.0f);
    d.position = {5.0f, 1.0f};
    d.categoryBits = 0x0004;
    const BodyId ball = w.createBody(d);
    BodyDesc zone;
    zone.type = BodyType::Static;
    zone.isSensor = true;
    zone.shape = Shape::box(1.0f, 1.0f);
    zone.position = {-5.0f, 1.0f};
    const BodyId sensor = w.createBody(zone);

    RayHit hit;
    REQUIRE(w.raycast({0.0f, 1.0f}, {10.0f, 1.0f}, hit));
    CHECK(hit.body == ball);
    CHECK_NEAR(hit.fraction, 0.4, 1e-5);
    CHECK_NEAR(hit.point.x, 4.0, 1e-4);
    CHECK_NEAR(hit.normal.x, -1.0, 1e-4);

    REQUIRE(w.raycast({0.0f, 5.0f}, {0.0f, -5.0f}, hit));
    CHECK(hit.body == ground);
    CHECK_NEAR(hit.point.y, 0.0, 1e-4);
    CHECK(!w.raycast({0.0f, 1.0f}, {10.0f, 1.0f}, hit, 0x0001));  // the ball is not in the mask
    CHECK(!w.raycast({-10.0f, 1.0f}, {0.0f, 1.0f}, hit));         // sensors are invisible to rays

    std::vector<BodyId> found;
    w.queryPoint({5.2f, 1.1f}, found);
    REQUIRE(found.size() == 1);
    CHECK(found[0] == ball);
    found.clear();
    w.queryPoint({-5.0f, 1.0f}, found);
    CHECK(found.size() == 1 && found[0] == sensor);  // point queries do see sensors (touch picking)

    found.clear();
    w.queryBox(Rect{3.5f, 0.0f, 3.0f, 3.0f}, found);
    CHECK(std::find(found.begin(), found.end(), ball) != found.end());
    CHECK(std::find(found.begin(), found.end(), sensor) == found.end());
}

TEST(Physics_SpeedIsClampedAndSubstepsStopFastBodies) {
    Physics2D w(zeroGravity());
    const BodyId ball = addBall(w, {0, 0});
    w.setVelocity(ball, {1.0e6f, 0.0f});
    w.step(kDt);
    CHECK(w.velocity(ball).length() <= w.config().maxLinearSpeed * 1.001f);

    Physics2DConfig fast = zeroGravity();
    fast.substeps = 20;
    Physics2D s(fast);
    BodyDesc wall;
    wall.type = BodyType::Static;
    wall.shape = Shape::box(0.05f, 3.0f);
    wall.position = {5.0f, 0.0f};
    s.createBody(wall);
    BodyDesc bullet;
    bullet.shape = Shape::circle(0.1f);
    bullet.velocity = {100.0f, 0.0f};
    bullet.restitution = 0.5f;
    const BodyId b = s.createBody(bullet);
    run(s, 0.5f);
    CHECK(s.position(b).x < 5.0f);  // bounced off instead of tunnelling through
}

namespace {

std::vector<f32> simulateContainer(u32 seed) {
    Physics2D w;
    addGround(w, 6.0f);
    for (const f32 side : {-6.0f, 6.0f}) {
        BodyDesc wall;
        wall.type = BodyType::Static;
        wall.shape = Shape::box(0.5f, 8.0f);
        wall.position = {side, 7.0f};
        w.createBody(wall);
    }
    Random rng(seed);
    for (int i = 0; i < 70; ++i) {
        BodyDesc d;
        d.position = {rng.range(-4.5f, 4.5f), rng.range(1.0f, 14.0f)};
        d.angle = rng.range(-3.0f, 3.0f);
        d.restitution = rng.range(0.0f, 0.5f);
        d.shape = rng.chance(0.5f) ? Shape::circle(rng.range(0.2f, 0.5f)) : Shape::box(rng.range(0.2f, 0.5f), rng.range(0.2f, 0.5f));
        w.createBody(d);
    }
    for (int i = 0; i < 400; ++i) w.step(kDt);

    std::vector<f32> state;
    w.forEachBody([&](BodyId id) {
        const Vec2 p = w.position(id);
        const Vec2 v = w.velocity(id);
        state.insert(state.end(), {p.x, p.y, w.angle(id), v.x, v.y, w.angularVelocity(id)});
    });
    state.push_back(static_cast<f32>(w.contactCount()));
    return state;
}

}  // namespace

TEST(Physics_SimulationIsDeterministic) {
    const std::vector<f32> first = simulateContainer(7);
    const std::vector<f32> second = simulateContainer(7);
    REQUIRE(first.size() == second.size());
    CHECK(std::memcmp(first.data(), second.data(), first.size() * sizeof(f32)) == 0);
    const std::vector<f32> other = simulateContainer(8);
    CHECK(std::memcmp(first.data(), other.data(), std::min(first.size(), other.size()) * sizeof(f32)) != 0);
}

TEST(Physics_ContainerStaysSane) {
    const std::vector<f32> state = simulateContainer(11);
    usize bodies = state.size() / 6;
    for (usize i = 0; i + 1 < state.size(); i += 6) {
        const bool finite = std::isfinite(state[i]) && std::isfinite(state[i + 1]);
        CHECK(finite);
        CHECK(std::fabs(state[i]) < 7.0f);   // nothing escaped through the walls
        CHECK(state[i + 1] > -1.0f);          // nothing fell through the floor (the floor itself sits at -0.5)
    }
    CHECK_EQ(bodies, 73u);
}
