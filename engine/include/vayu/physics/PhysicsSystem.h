#pragma once
// Connects Physics2D to the ECS. An entity with a RigidBody2D component is driven by the simulation:
// after every fixed step its Transform receives the body's pose, interpolated between the last two
// steps so that motion stays smooth when the render rate differs from the physics rate.
//
//   PhysicsSystem physics(world, physicsWorld);
//   physics.attach(entity, bodyDesc);          // body is created at the entity's Transform
//   ...each fixed tick:   physics.fixedStep(dt);
//   ...each rendered frame: physics.interpolate(alpha);
#include "vayu/ecs/World.h"
#include "vayu/gfx/Renderer.h"
#include "vayu/physics/Physics2D.h"
#include "vayu/scene/Components.h"

namespace vayu {

struct RigidBody2D {
    BodyId body;
    Vec2 previousPosition;
    f32 previousAngle = 0.0f;
    Vec2 currentPosition;
    f32 currentAngle = 0.0f;
};

class PhysicsSystem {
public:
    PhysicsSystem(World& world, Physics2D& physics) : world_(world), physics_(physics) {}

    /// Creates a body for `entity` at its Transform (position x/y and rotation about Z) and adds a
    /// RigidBody2D component. Any previous body of the entity is replaced.
    BodyId attach(Entity entity, BodyDesc desc);
    /// Destroys the entity's body and removes the component.
    void detach(Entity entity);

    BodyId bodyOf(Entity entity) const;
    /// The entity that owns `body`, or kNullEntity.
    Entity entityOf(BodyId body) const;

    /// Moves the body instantly and resets interpolation so the entity does not slide there.
    void teleport(Entity entity, Vec2 position, f32 angle);

    /// Steps the simulation. Bodies of entities that were destroyed since the last call are removed first.
    void fixedStep(f32 dt);
    /// Writes interpolated poses into the Transform of every moving body. alpha = 0 is the state before
    /// the last fixedStep(), alpha = 1 the state after it.
    void interpolate(f32 alpha);

    Physics2D& physics() { return physics_; }
    const Physics2D& physics() const { return physics_; }

private:
    // userData 0 means "no entity" (a body created directly on the Physics2D), so ids are stored plus one.
    static u64 pack(Entity e) { return ((static_cast<u64>(e.generation) << 32) | e.index) + 1; }
    static Entity unpack(u64 v) {
        if (v == 0) return kNullEntity;
        --v;
        return Entity{static_cast<u32>(v & 0xFFFFFFFFu), static_cast<u32>(v >> 32)};
    }
    void removeOrphans();

    World& world_;
    Physics2D& physics_;
};

struct PhysicsDebugOptions {
    f32 lineWidth = 0.03f;      // world units
    bool drawContacts = true;
    bool drawBounds = false;
    i32 layer = 1000;
};

/// Draws every body outline (colour tells static / awake / sleeping / kinematic / sensor), and
/// optionally contact points and normals, through the renderer's line primitive.
void drawPhysicsDebug(const Physics2D& physics, Renderer& renderer, const PhysicsDebugOptions& options = {});

}  // namespace vayu
