// PhysicsSystem: the glue between Physics2D and the ECS.
#include "TestFramework.h"

#include "vayu/gfx/SoftwareDevice.h"
#include "vayu/physics/PhysicsSystem.h"

using namespace vayu;

namespace {

constexpr f32 kDt = 1.0f / 60.0f;

struct Scene {
    World world;
    Physics2D physics;
    PhysicsSystem system{world, physics};

    Entity spawn(Vec2 position, f32 angle = 0.0f) {
        const Entity e = world.create();
        Transform t;
        t.position = {position.x, position.y, 0.0f};
        t.setRotationZ(angle);
        world.add<Transform>(e, t);
        return e;
    }
};

BodyDesc ballDesc(f32 radius = 0.5f) {
    BodyDesc d;
    d.shape = Shape::circle(radius);
    return d;
}

}  // namespace

TEST(PhysicsSystem_AttachUsesTheEntityTransform) {
    Scene s;
    const Entity e = s.spawn({3.0f, 4.0f}, 0.5f);
    const BodyId body = s.system.attach(e, ballDesc());
    REQUIRE(s.physics.valid(body));
    CHECK_NEAR(s.physics.position(body).x, 3.0, 1e-6);
    CHECK_NEAR(s.physics.position(body).y, 4.0, 1e-6);
    CHECK_NEAR(s.physics.angle(body), 0.5, 1e-5);
    CHECK(s.system.bodyOf(e) == body);
    CHECK(s.system.entityOf(body) == e);
    CHECK(s.world.has<RigidBody2D>(e));

    // Attaching again replaces the body instead of leaking the old one.
    const BodyId second = s.system.attach(e, ballDesc(1.0f));
    CHECK(second != body);
    CHECK(!s.physics.valid(body) || s.physics.bodyCount() == 1);
    CHECK_EQ(s.physics.bodyCount(), 1u);

    CHECK(s.system.attach(kNullEntity, ballDesc()).isNull());
}

TEST(PhysicsSystem_TransformsFollowTheSimulation) {
    Scene s;
    BodyDesc ground;
    ground.type = BodyType::Static;
    ground.shape = Shape::box(20.0f, 0.5f);
    const Entity floor = s.spawn({0.0f, -0.5f});
    s.system.attach(floor, ground);

    const Entity ball = s.spawn({0.0f, 5.0f});
    s.system.attach(ball, ballDesc());
    for (int i = 0; i < 180; ++i) s.system.fixedStep(kDt);
    s.system.interpolate(1.0f);

    CHECK_NEAR(s.world.get<Transform>(ball).position.y, 0.5, 0.03);
    CHECK_NEAR(s.world.get<Transform>(floor).position.y, -0.5, 1e-6);  // static bodies are left alone
}

TEST(PhysicsSystem_InterpolatesBetweenFixedSteps) {
    Scene s;
    s.physics.config().gravity = {0.0f, 0.0f};
    const Entity e = s.spawn({0.0f, 0.0f});
    BodyDesc d = ballDesc();
    d.velocity = {6.0f, 0.0f};  // 0.1 units per step
    s.system.attach(e, d);

    s.system.fixedStep(kDt);
    s.system.interpolate(0.0f);
    CHECK_NEAR(s.world.get<Transform>(e).position.x, 0.0, 1e-5);
    s.system.interpolate(0.5f);
    CHECK_NEAR(s.world.get<Transform>(e).position.x, 0.05, 1e-5);
    s.system.interpolate(1.0f);
    CHECK_NEAR(s.world.get<Transform>(e).position.x, 0.1, 1e-5);
    s.system.interpolate(7.0f);  // alpha is clamped
    CHECK_NEAR(s.world.get<Transform>(e).position.x, 0.1, 1e-5);
}

TEST(PhysicsSystem_InterpolatesAnglesTheShortWayRound) {
    Scene s;
    s.physics.config().gravity = {0.0f, 0.0f};
    const Entity e = s.spawn({0.0f, 0.0f}, 3.1f);  // just below +pi
    BodyDesc d = ballDesc();
    d.angularVelocity = 1.2f;  // 0.02 rad per step: crosses +pi and wraps to -pi
    d.angularDamping = 0.0f;
    s.system.attach(e, d);
    s.system.fixedStep(kDt);
    s.system.interpolate(0.5f);
    const f32 a = s.world.get<Transform>(e).rotationZ();
    CHECK_NEAR(std::cos(a), std::cos(3.11f), 1e-3);  // about 3.11 rad, not a swing through zero
    CHECK(std::fabs(std::sin(a) - std::sin(3.11f)) < 1e-3f);
}

TEST(PhysicsSystem_RemovesBodiesOfDestroyedEntities) {
    Scene s;
    const Entity e = s.spawn({0.0f, 0.0f});
    s.system.attach(e, ballDesc());
    const Entity keep = s.spawn({5.0f, 0.0f});
    s.system.attach(keep, ballDesc());
    CHECK_EQ(s.physics.bodyCount(), 2u);

    s.world.destroy(e);
    s.system.fixedStep(kDt);
    CHECK_EQ(s.physics.bodyCount(), 1u);
    CHECK(s.physics.valid(s.system.bodyOf(keep)));

    // A body created straight on the Physics2D (no entity) is left alone.
    const BodyId manual = s.physics.createBody(ballDesc());
    s.system.fixedStep(kDt);
    CHECK(s.physics.valid(manual));

    s.system.detach(keep);
    CHECK(!s.world.has<RigidBody2D>(keep));
    CHECK_EQ(s.physics.bodyCount(), 1u);
}

TEST(PhysicsSystem_TeleportDoesNotSlide) {
    Scene s;
    s.physics.config().gravity = {0.0f, 0.0f};
    const Entity e = s.spawn({0.0f, 0.0f});
    s.system.attach(e, ballDesc());
    s.system.fixedStep(kDt);
    s.system.teleport(e, {10.0f, 2.0f}, 1.0f);
    s.system.interpolate(0.0f);
    CHECK_NEAR(s.world.get<Transform>(e).position.x, 10.0, 1e-5);
    CHECK_NEAR(s.world.get<Transform>(e).position.y, 2.0, 1e-5);
    CHECK_NEAR(s.world.get<Transform>(e).rotationZ(), 1.0, 1e-4);
    CHECK_NEAR(s.physics.position(s.system.bodyOf(e)).x, 10.0, 1e-5);
}

TEST(PhysicsSystem_DebugDrawShowsBodiesAndContacts) {
    Scene s;
    BodyDesc ground;
    ground.type = BodyType::Static;
    ground.shape = Shape::box(5.0f, 0.5f);
    s.system.attach(s.spawn({0.0f, -0.5f}), ground);
    s.system.attach(s.spawn({0.0f, 0.49f}), ballDesc());  // overlaps the ground by 1 cm
    for (int i = 0; i < 3; ++i) s.system.fixedStep(kDt);

    int contacts = 0;
    s.physics.forEachContact([&](BodyId, BodyId, Vec2, Vec2 normal, f32 depth) {
        ++contacts;
        CHECK_NEAR(std::fabs(normal.y), 1.0, 1e-3);
        CHECK(depth >= 0.0f);
    });
    CHECK(contacts >= 1);

    gfx::SoftwareDevice device(128, 128);
    Renderer renderer(device);
    REQUIRE(renderer.init());
    renderer.beginFrame(128, 128, Color{0, 0, 0, 1});
    Camera2D camera;
    camera.viewHeight = 4.0f;
    camera.aspect = 1.0f;
    camera.position = {0.0f, 1.0f};
    renderer.setCamera(camera);
    drawPhysicsDebug(s.physics, renderer);
    renderer.endFrame();

    // 4 box edges + 20 circle segments + the orientation line + a contact quad and normal.
    CHECK(renderer.stats().spritesSubmitted >= 27);
    std::vector<u8> pixels;
    u32 w = 0;
    u32 h = 0;
    device.readPixels(pixels, w, h);
    int lit = 0;
    for (usize i = 0; i + 3 < pixels.size(); i += 4) {
        if (pixels[i] > 40 || pixels[i + 1] > 40 || pixels[i + 2] > 40) ++lit;
    }
    CHECK(lit > 100);  // the outlines actually reached the framebuffer
}
