#include "vayu/physics/PhysicsSystem.h"

namespace vayu {

BodyId PhysicsSystem::attach(Entity entity, BodyDesc desc) {
    if (!world_.alive(entity)) return kNullBody;
    detach(entity);

    if (const Transform* t = world_.tryGet<Transform>(entity)) {
        desc.position = {t->position.x, t->position.y};
        desc.angle = t->rotationZ();
    }
    desc.userData = pack(entity);
    const BodyId id = physics_.createBody(desc);

    RigidBody2D component;
    component.body = id;
    component.previousPosition = component.currentPosition = desc.position;
    component.previousAngle = component.currentAngle = physics_.angle(id);
    world_.add<RigidBody2D>(entity, component);
    return id;
}

void PhysicsSystem::detach(Entity entity) {
    if (const RigidBody2D* rb = world_.tryGet<RigidBody2D>(entity)) {
        physics_.destroyBody(rb->body);
        world_.remove<RigidBody2D>(entity);
    }
}

BodyId PhysicsSystem::bodyOf(Entity entity) const {
    const RigidBody2D* rb = world_.tryGet<RigidBody2D>(entity);
    return rb ? rb->body : kNullBody;
}

Entity PhysicsSystem::entityOf(BodyId body) const {
    return physics_.valid(body) ? unpack(physics_.userData(body)) : kNullEntity;
}

void PhysicsSystem::teleport(Entity entity, Vec2 position, f32 angle) {
    RigidBody2D* rb = world_.tryGet<RigidBody2D>(entity);
    if (!rb) return;
    physics_.setTransform(rb->body, position, angle);
    rb->previousPosition = rb->currentPosition = position;
    rb->previousAngle = rb->currentAngle = physics_.angle(rb->body);
    if (Transform* t = world_.tryGet<Transform>(entity)) {
        t->position.x = position.x;
        t->position.y = position.y;
        t->setRotationZ(angle);
    }
}

void PhysicsSystem::removeOrphans() {
    std::vector<BodyId> orphans;
    physics_.forEachBody([&](BodyId id) {
        const Entity owner = unpack(physics_.userData(id));
        const RigidBody2D* rb = world_.tryGet<RigidBody2D>(owner);
        if (!rb || rb->body != id) orphans.push_back(id);
    });
    for (const BodyId id : orphans) {
        // Bodies created directly through Physics2D (userData 0) are not ours to remove.
        if (physics_.userData(id) != 0) physics_.destroyBody(id);
    }
}

void PhysicsSystem::fixedStep(f32 dt) {
    removeOrphans();
    world_.each<RigidBody2D>([&](Entity, RigidBody2D& rb) {
        rb.previousPosition = rb.currentPosition;
        rb.previousAngle = rb.currentAngle;
    });

    physics_.step(dt);

    world_.each<RigidBody2D>([&](Entity, RigidBody2D& rb) {
        rb.currentPosition = physics_.position(rb.body);
        rb.currentAngle = physics_.angle(rb.body);
    });
}

void PhysicsSystem::interpolate(f32 alpha) {
    alpha = clamp(alpha, 0.0f, 1.0f);
    world_.each<RigidBody2D, Transform>([&](Entity, RigidBody2D& rb, Transform& t) {
        if (physics_.type(rb.body) == BodyType::Static) return;
        const Vec2 p = rb.previousPosition + (rb.currentPosition - rb.previousPosition) * alpha;
        const f32 a = rb.previousAngle + wrapAngle(rb.currentAngle - rb.previousAngle) * alpha;
        t.position.x = p.x;
        t.position.y = p.y;
        t.setRotationZ(a);
    });
}

}  // namespace vayu
