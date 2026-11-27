#pragma once
// 2D rigid-body physics: circles and oriented boxes, sequential-impulse solver with warm starting,
// Coulomb friction, restitution, sensors, island based sleeping, ray casts and overlap queries.
//
//   Physics2D world;
//   BodyDesc ground; ground.type = BodyType::Static; ground.shape = Shape::box(10, 0.5f);
//   world.createBody(ground);
//   BodyDesc ball; ball.shape = Shape::circle(0.5f); ball.position = {0, 5}; ball.restitution = 0.6f;
//   BodyId id = world.createBody(ball);
//   world.step(1.0f / 60.0f);
//
// Units are free (metres work best: keep moving shapes between 0.1 and 10 units). +Y is up.
// A body has exactly one shape centred on its origin; build compound objects from several bodies.
// The simulation is deterministic: the same inputs give the same results on the same binary.
#include "vayu/math/Geometry.h"
#include "vayu/physics/Collision2D.h"

#include <map>
#include <vector>

namespace vayu {

/// Generational handle; stays safe to hold after the body has been destroyed.
struct BodyId {
    u32 index = 0xFFFFFFFFu;
    u32 generation = 0;

    constexpr bool isNull() const { return index == 0xFFFFFFFFu; }
    friend constexpr bool operator==(BodyId a, BodyId b) { return a.index == b.index && a.generation == b.generation; }
    friend constexpr bool operator!=(BodyId a, BodyId b) { return !(a == b); }
};
inline constexpr BodyId kNullBody{};

enum class BodyType : u8 {
    Static,     // never moves
    Kinematic,  // moves with the velocity you give it, unaffected by forces and collisions
    Dynamic     // fully simulated
};

enum class ShapeType : u8 { Circle, Box };  // the order matters: it defines the pair ordering

struct Shape {
    ShapeType type = ShapeType::Circle;
    f32 radius = 0.5f;                 // circle
    Vec2 halfExtents{0.5f, 0.5f};      // box

    static Shape circle(f32 radius) {
        Shape s;
        s.type = ShapeType::Circle;
        s.radius = radius;
        return s;
    }
    static Shape box(f32 halfWidth, f32 halfHeight) {
        Shape s;
        s.type = ShapeType::Box;
        s.halfExtents = {halfWidth, halfHeight};
        return s;
    }
};

struct BodyDesc {
    BodyType type = BodyType::Dynamic;
    Shape shape;
    Vec2 position;
    f32 angle = 0.0f;  // radians, counter-clockwise
    Vec2 velocity;
    f32 angularVelocity = 0.0f;

    f32 density = 1.0f;      // mass per unit area (dynamic bodies)
    f32 friction = 0.4f;     // combined between two bodies as sqrt(a * b)
    f32 restitution = 0.0f;  // bounciness; the larger of the two bodies is used
    f32 linearDamping = 0.0f;
    f32 angularDamping = 0.05f;
    f32 gravityScale = 1.0f;

    bool fixedRotation = false;
    bool allowSleep = true;
    /// Sensors detect overlaps (they raise contact events) but never push anything.
    bool isSensor = false;

    /// A body collides with another when (a.category & b.mask) && (b.category & a.mask).
    u16 categoryBits = 0x0001;
    u16 maskBits = 0xFFFF;

    u64 userData = 0;  // free for the game; PhysicsSystem stores the owning entity here
};

struct Physics2DConfig {
    Vec2 gravity{0.0f, -9.81f};
    u32 velocityIterations = 10;
    /// Splits every step() into this many smaller steps (more accurate for fast, small bodies).
    u32 substeps = 1;
    f32 baumgarte = 0.2f;              // share of the penetration removed per step
    f32 linearSlop = 0.01f;            // penetration tolerated before correction starts
    f32 restitutionThreshold = 1.0f;   // slower impacts do not bounce
    f32 maxLinearSpeed = 200.0f;

    bool allowSleep = true;
    f32 timeToSleep = 0.5f;
    f32 sleepLinearSpeed = 0.05f;
    f32 sleepAngularSpeed = 0.05f;
};

struct ContactEvent {
    BodyId a;
    BodyId b;
    Vec2 point;
    Vec2 normal;       // points from a towards b
    f32 impulse = 0.0f;  // normal impulse of the step in which the contact began (0 for sensors / end events)
    bool sensor = false;
};

struct RayHit {
    BodyId body;
    Vec2 point;
    Vec2 normal;
    f32 fraction = 0.0f;
};

class Physics2D {
public:
    explicit Physics2D(const Physics2DConfig& config = {});

    Physics2DConfig& config() { return config_; }
    const Physics2DConfig& config() const { return config_; }

    // ---- bodies
    BodyId createBody(const BodyDesc& desc);
    /// Removes the body and its contacts. Bodies that rested on it are woken up.
    void destroyBody(BodyId id);
    bool valid(BodyId id) const;
    usize bodyCount() const { return aliveCount_; }

    template <class F>
    void forEachBody(F&& fn) const {
        for (u32 i = 0; i < bodies_.size(); ++i) {
            if (bodies_[i].alive) fn(BodyId{i, bodies_[i].generation});
        }
    }

    /// Calls fn(BodyId a, BodyId b, Vec2 point, Vec2 normal, f32 depth) for every contact point of
    /// every touching pair (sensors excluded). Meant for debug drawing.
    template <class F>
    void forEachContact(F&& fn) const {
        for (const auto& entry : manifolds_) {
            const Manifold& m = entry.second;
            if (m.sensor) continue;
            for (int k = 0; k < m.count; ++k) fn(idOf(m.a), idOf(m.b), m.points[k].point, m.normal, m.points[k].depth);
        }
    }

    // ---- state (all return neutral values for invalid ids)
    Vec2 position(BodyId id) const;
    f32 angle(BodyId id) const;
    Vec2 velocity(BodyId id) const;
    f32 angularVelocity(BodyId id) const;
    BodyType type(BodyId id) const;
    const Shape& shape(BodyId id) const;
    u64 userData(BodyId id) const;
    f32 mass(BodyId id) const;
    bool isAwake(BodyId id) const;
    /// World-space bounding box of the body's shape.
    Rect bounds(BodyId id) const;

    void setTransform(BodyId id, Vec2 position, f32 angle);
    void setVelocity(BodyId id, Vec2 velocity);
    void setAngularVelocity(BodyId id, f32 angularVelocity);
    void applyForce(BodyId id, Vec2 force);                          // through the centre of mass; lasts one step()
    void applyForceAt(BodyId id, Vec2 force, Vec2 worldPoint);
    void applyTorque(BodyId id, f32 torque);
    void applyImpulse(BodyId id, Vec2 impulse);                      // instant velocity change
    void applyImpulseAt(BodyId id, Vec2 impulse, Vec2 worldPoint);
    void applyAngularImpulse(BodyId id, f32 impulse);
    void wake(BodyId id);

    // ---- simulation
    /// Advances the world. Events of the previous call are discarded first.
    void step(f32 dt);

    /// Contacts that began / ended during the last step().
    const std::vector<ContactEvent>& beginContacts() const { return beginEvents_; }
    const std::vector<ContactEvent>& endContacts() const { return endEvents_; }
    usize contactCount() const { return manifolds_.size(); }

    // ---- queries
    /// Nearest hit along the segment from -> to. `mask` is tested against each body's categoryBits.
    bool raycast(Vec2 from, Vec2 to, RayHit& hit, u16 mask = 0xFFFF) const;
    void queryPoint(Vec2 point, std::vector<BodyId>& out, u16 mask = 0xFFFF) const;
    /// Bodies whose bounding box overlaps `area`.
    void queryBox(const Rect& area, std::vector<BodyId>& out, u16 mask = 0xFFFF) const;

private:
    struct Body {
        bool alive = false;
        u32 generation = 1;

        BodyType type = BodyType::Dynamic;
        Shape shape;
        f32 density = 1.0f;
        f32 friction = 0.4f;
        f32 restitution = 0.0f;
        f32 linearDamping = 0.0f;
        f32 angularDamping = 0.0f;
        f32 gravityScale = 1.0f;
        bool fixedRotation = false;
        bool allowSleep = true;
        bool isSensor = false;
        u16 category = 1;
        u16 mask = 0xFFFF;
        u64 userData = 0;

        Vec2 pos;
        f32 angle = 0.0f;
        phys::Pose2D pose;
        Vec2 vel;
        f32 angVel = 0.0f;
        Vec2 force;
        f32 torque = 0.0f;

        f32 mass = 0.0f;
        f32 invMass = 0.0f;
        f32 inertia = 0.0f;
        f32 invInertia = 0.0f;

        bool awake = true;
        f32 sleepTimer = 0.0f;
        u32 island = 0;  // non-zero while asleep: bodies of one island wake up together

        Vec2 aabbMin;
        Vec2 aabbMax;
    };

    struct ContactState {
        Vec2 point;
        f32 depth = 0.0f;
        u32 id = 0;
        f32 normalImpulse = 0.0f;   // accumulated, survives between steps (warm starting)
        f32 tangentImpulse = 0.0f;
        Vec2 rA, rB;                // solver scratch
        f32 normalMass = 0.0f;
        f32 tangentMass = 0.0f;
        f32 bias = 0.0f;
    };

    struct Manifold {
        u32 a = 0;  // body indices, ordered by shape type then index
        u32 b = 0;
        Vec2 normal;
        ContactState points[2];
        int count = 0;
        f32 friction = 0.0f;
        f32 restitution = 0.0f;
        bool sensor = false;
    };

    static u64 pairKey(u32 a, u32 b) {
        const u32 lo = a < b ? a : b;
        const u32 hi = a < b ? b : a;
        return (static_cast<u64>(lo) << 32) | hi;
    }

    const Body* find(BodyId id) const {
        return (id.index < bodies_.size() && bodies_[id.index].alive && bodies_[id.index].generation == id.generation)
                   ? &bodies_[id.index]
                   : nullptr;
    }
    Body* find(BodyId id) {
        return const_cast<Body*>(static_cast<const Physics2D*>(this)->find(id));
    }
    BodyId idOf(u32 index) const { return BodyId{index, bodies_[index].generation}; }

    void stepOnce(f32 dt);
    void updateBounds();
    void findContacts();
    void processPair(u32 i, u32 j, std::map<u64, Manifold>& next);
    void integrateVelocities(f32 dt);
    void prepareContacts(f32 dt);
    void solveContacts();
    void integratePositions(f32 dt);
    void updateSleeping(f32 dt);
    void wakeBody(u32 index);
    void computeMass(Body& body) const;
    void refreshPose(Body& body) const;

    Physics2DConfig config_;
    std::vector<Body> bodies_;
    std::vector<u32> freeSlots_;
    std::vector<u32> sweepOrder_;  // alive bodies sorted by aabbMin.x (insertion sorted: nearly sorted each step)
    usize aliveCount_ = 0;

    std::map<u64, Manifold> manifolds_;  // ordered map keeps iteration order deterministic
    std::vector<ContactEvent> beginEvents_;
    std::vector<u64> beginKeys_;  // parallel to beginEvents_, used to fill in impulses after solving
    std::vector<ContactEvent> endEvents_;
    u32 nextIsland_ = 1;
};

}  // namespace vayu
