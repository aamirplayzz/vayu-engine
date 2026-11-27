// Physics2D: body storage, state access, stepping, sleeping and queries.
// Contact generation and the solver live in Physics2DSolver.cpp.
#include "vayu/physics/Physics2D.h"

#include <algorithm>
#include <cfloat>
#include <numeric>

namespace vayu {
namespace {

const Shape kDefaultShape;

}  // namespace

Physics2D::Physics2D(const Physics2DConfig& config) : config_(config) {}

// ------------------------------------------------------------------ helpers

void Physics2D::computeMass(Body& b) const {
    b.mass = b.invMass = b.inertia = b.invInertia = 0.0f;
    if (b.type != BodyType::Dynamic) return;

    const f32 density = std::max(b.density, 1.0e-4f);
    f32 area;
    f32 inertiaPerMass;
    if (b.shape.type == ShapeType::Circle) {
        area = kPi * b.shape.radius * b.shape.radius;
        inertiaPerMass = 0.5f * b.shape.radius * b.shape.radius;
    } else {
        const Vec2 h = b.shape.halfExtents;
        area = 4.0f * h.x * h.y;
        inertiaPerMass = (h.x * h.x + h.y * h.y) / 3.0f;
    }
    b.mass = density * area;
    b.invMass = 1.0f / b.mass;
    if (!b.fixedRotation) {
        b.inertia = b.mass * inertiaPerMass;
        b.invInertia = 1.0f / b.inertia;
    }
}

void Physics2D::refreshPose(Body& b) const {
    b.pose = phys::Pose2D(b.pos, b.angle);
    Vec2 extent;
    if (b.shape.type == ShapeType::Circle) {
        extent = {b.shape.radius, b.shape.radius};
    } else {
        const f32 ac = std::fabs(b.pose.c);
        const f32 as = std::fabs(b.pose.s);
        extent = {ac * b.shape.halfExtents.x + as * b.shape.halfExtents.y,
                  as * b.shape.halfExtents.x + ac * b.shape.halfExtents.y};
    }
    const Vec2 margin{config_.linearSlop * 2.0f, config_.linearSlop * 2.0f};
    b.aabbMin = b.pos - extent - margin;
    b.aabbMax = b.pos + extent + margin;
}

// ------------------------------------------------------------------ bodies

BodyId Physics2D::createBody(const BodyDesc& d) {
    u32 index;
    if (!freeSlots_.empty()) {
        index = freeSlots_.back();
        freeSlots_.pop_back();
    } else {
        index = static_cast<u32>(bodies_.size());
        bodies_.emplace_back();
    }
    Body& b = bodies_[index];
    const u32 generation = b.generation;
    b = Body{};
    b.generation = generation;
    b.alive = true;

    b.type = d.type;
    b.shape = d.shape;
    b.shape.radius = std::max(b.shape.radius, 0.001f);
    b.shape.halfExtents = {std::max(b.shape.halfExtents.x, 0.001f), std::max(b.shape.halfExtents.y, 0.001f)};
    b.density = d.density;
    b.friction = std::max(d.friction, 0.0f);
    b.restitution = clamp(d.restitution, 0.0f, 1.0f);
    b.linearDamping = std::max(d.linearDamping, 0.0f);
    b.angularDamping = std::max(d.angularDamping, 0.0f);
    b.gravityScale = d.gravityScale;
    b.fixedRotation = d.fixedRotation;
    b.allowSleep = d.allowSleep;
    b.isSensor = d.isSensor;
    b.category = d.categoryBits;
    b.mask = d.maskBits;
    b.userData = d.userData;
    b.pos = d.position;
    b.angle = wrapAngle(d.angle);
    b.vel = d.type == BodyType::Static ? Vec2{} : d.velocity;
    b.angVel = d.type == BodyType::Static ? 0.0f : d.angularVelocity;
    computeMass(b);
    refreshPose(b);

    sweepOrder_.push_back(index);
    ++aliveCount_;
    return BodyId{index, generation};
}

void Physics2D::destroyBody(BodyId id) {
    Body* b = find(id);
    if (!b) return;

    for (auto it = manifolds_.begin(); it != manifolds_.end();) {  // drop its contacts, wake what rested on it
        if (it->second.a == id.index || it->second.b == id.index) {
            wakeBody(it->second.a == id.index ? it->second.b : it->second.a);
            it = manifolds_.erase(it);
        } else {
            ++it;
        }
    }
    b->alive = false;
    ++b->generation;
    freeSlots_.push_back(id.index);
    sweepOrder_.erase(std::remove(sweepOrder_.begin(), sweepOrder_.end(), id.index), sweepOrder_.end());
    --aliveCount_;
}

bool Physics2D::valid(BodyId id) const { return find(id) != nullptr; }

void Physics2D::wakeBody(u32 index) {
    Body& b = bodies_[index];
    if (!b.alive || b.awake) return;
    const u32 island = b.island;
    b.awake = true;
    b.sleepTimer = 0.0f;
    b.island = 0;
    if (island == 0) return;
    for (Body& other : bodies_) {
        if (other.alive && !other.awake && other.island == island) {
            other.awake = true;
            other.sleepTimer = 0.0f;
            other.island = 0;
        }
    }
}

void Physics2D::wake(BodyId id) {
    if (Body* b = find(id)) {
        wakeBody(id.index);
        b->sleepTimer = 0.0f;
    }
}

// ------------------------------------------------------------------ state

Vec2 Physics2D::position(BodyId id) const {
    const Body* b = find(id);
    return b ? b->pos : Vec2{};
}
f32 Physics2D::angle(BodyId id) const {
    const Body* b = find(id);
    return b ? b->angle : 0.0f;
}
Vec2 Physics2D::velocity(BodyId id) const {
    const Body* b = find(id);
    return b ? b->vel : Vec2{};
}
f32 Physics2D::angularVelocity(BodyId id) const {
    const Body* b = find(id);
    return b ? b->angVel : 0.0f;
}
BodyType Physics2D::type(BodyId id) const {
    const Body* b = find(id);
    return b ? b->type : BodyType::Static;
}
const Shape& Physics2D::shape(BodyId id) const {
    const Body* b = find(id);
    return b ? b->shape : kDefaultShape;
}
u64 Physics2D::userData(BodyId id) const {
    const Body* b = find(id);
    return b ? b->userData : 0;
}
f32 Physics2D::mass(BodyId id) const {
    const Body* b = find(id);
    return b ? b->mass : 0.0f;
}
bool Physics2D::isAwake(BodyId id) const {
    const Body* b = find(id);
    return b && b->type != BodyType::Static && b->awake;
}
Rect Physics2D::bounds(BodyId id) const {
    const Body* b = find(id);
    if (!b) return {};
    const Vec2 margin{config_.linearSlop * 2.0f, config_.linearSlop * 2.0f};
    return Rect::fromMinMax(b->aabbMin + margin, b->aabbMax - margin);
}

void Physics2D::setTransform(BodyId id, Vec2 position, f32 angle) {
    Body* b = find(id);
    if (!b) return;
    b->pos = position;
    b->angle = wrapAngle(angle);
    refreshPose(*b);
    wake(id);
}

void Physics2D::setVelocity(BodyId id, Vec2 velocity) {
    Body* b = find(id);
    if (!b || b->type == BodyType::Static) return;
    b->vel = velocity;
    wake(id);
}

void Physics2D::setAngularVelocity(BodyId id, f32 angularVelocity) {
    Body* b = find(id);
    if (!b || b->type == BodyType::Static) return;
    b->angVel = angularVelocity;
    wake(id);
}

void Physics2D::applyForce(BodyId id, Vec2 force) {
    Body* b = find(id);
    if (!b || b->type != BodyType::Dynamic) return;
    b->force += force;
    wake(id);
}

void Physics2D::applyForceAt(BodyId id, Vec2 force, Vec2 worldPoint) {
    Body* b = find(id);
    if (!b || b->type != BodyType::Dynamic) return;
    b->force += force;
    b->torque += cross(worldPoint - b->pos, force);
    wake(id);
}

void Physics2D::applyTorque(BodyId id, f32 torque) {
    Body* b = find(id);
    if (!b || b->type != BodyType::Dynamic) return;
    b->torque += torque;
    wake(id);
}

void Physics2D::applyImpulse(BodyId id, Vec2 impulse) {
    Body* b = find(id);
    if (!b || b->type != BodyType::Dynamic) return;
    b->vel += impulse * b->invMass;
    wake(id);
}

void Physics2D::applyImpulseAt(BodyId id, Vec2 impulse, Vec2 worldPoint) {
    Body* b = find(id);
    if (!b || b->type != BodyType::Dynamic) return;
    b->vel += impulse * b->invMass;
    b->angVel += b->invInertia * cross(worldPoint - b->pos, impulse);
    wake(id);
}

void Physics2D::applyAngularImpulse(BodyId id, f32 impulse) {
    Body* b = find(id);
    if (!b || b->type != BodyType::Dynamic) return;
    b->angVel += b->invInertia * impulse;
    wake(id);
}

// ------------------------------------------------------------------ stepping

void Physics2D::step(f32 dt) {
    beginEvents_.clear();
    beginKeys_.clear();
    endEvents_.clear();
    if (!(dt > 0.0f)) return;
    dt = std::min(dt, 0.1f);  // never try to catch up after a long pause in one go

    const u32 steps = std::max<u32>(1, config_.substeps);
    for (u32 i = 0; i < steps; ++i) stepOnce(dt / static_cast<f32>(steps));
    for (Body& b : bodies_) {
        b.force = {};
        b.torque = 0.0f;
    }
}

void Physics2D::stepOnce(f32 dt) {
    updateBounds();
    const usize firstNewEvent = beginEvents_.size();
    findContacts();
    integrateVelocities(dt);
    prepareContacts(dt);
    for (u32 i = 0; i < config_.velocityIterations; ++i) solveContacts();
    integratePositions(dt);

    for (usize i = firstNewEvent; i < beginEvents_.size(); ++i) {  // report how hard each new contact hit
        if (beginEvents_[i].sensor) continue;
        const auto it = manifolds_.find(beginKeys_[i]);
        if (it == manifolds_.end()) continue;
        for (int k = 0; k < it->second.count; ++k) beginEvents_[i].impulse += it->second.points[k].normalImpulse;
    }
    updateSleeping(dt);
}

void Physics2D::updateBounds() {
    for (const u32 index : sweepOrder_) refreshPose(bodies_[index]);

    // Insertion sort by the left edge of the bounding box: bodies move little between steps, so the
    // order is almost sorted already and this is close to linear.
    for (usize i = 1; i < sweepOrder_.size(); ++i) {
        const u32 key = sweepOrder_[i];
        const f32 x = bodies_[key].aabbMin.x;
        usize j = i;
        while (j > 0 && bodies_[sweepOrder_[j - 1]].aabbMin.x > x) {
            sweepOrder_[j] = sweepOrder_[j - 1];
            --j;
        }
        sweepOrder_[j] = key;
    }
}

void Physics2D::integrateVelocities(f32 dt) {
    const f32 maxSpeedSq = config_.maxLinearSpeed * config_.maxLinearSpeed;
    for (const u32 index : sweepOrder_) {
        Body& b = bodies_[index];
        if (b.type != BodyType::Dynamic || !b.awake) continue;
        b.vel += (config_.gravity * b.gravityScale + b.force * b.invMass) * dt;
        b.angVel += b.torque * b.invInertia * dt;
        b.vel *= 1.0f / (1.0f + dt * b.linearDamping);
        b.angVel *= 1.0f / (1.0f + dt * b.angularDamping);
        if (b.vel.lengthSq() > maxSpeedSq) b.vel = b.vel.normalized() * config_.maxLinearSpeed;
    }
}

void Physics2D::integratePositions(f32 dt) {
    for (const u32 index : sweepOrder_) {
        Body& b = bodies_[index];
        if (b.type == BodyType::Static || (b.type == BodyType::Dynamic && !b.awake)) continue;
        if (b.vel.lengthSq() == 0.0f && b.angVel == 0.0f) continue;
        b.pos += b.vel * dt;
        b.angle = wrapAngle(b.angle + b.angVel * dt);
        b.pose = phys::Pose2D(b.pos, b.angle);
    }
}

// ------------------------------------------------------------------ sleeping

void Physics2D::updateSleeping(f32 dt) {
    if (!config_.allowSleep) return;
    const usize n = bodies_.size();
    auto movable = [](const Body& b) { return b.alive && b.type == BodyType::Dynamic && b.awake; };

    // Bodies that touch each other belong to one island; an island falls asleep only when all of
    // its bodies have been calm for long enough.
    std::vector<u32> parent(n);
    std::iota(parent.begin(), parent.end(), 0u);
    auto root = [&](u32 x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    };
    for (const auto& entry : manifolds_) {
        const Manifold& m = entry.second;
        if (m.sensor || m.count == 0 || !movable(bodies_[m.a]) || !movable(bodies_[m.b])) continue;
        const u32 ra = root(m.a);
        const u32 rb = root(m.b);
        if (ra != rb) parent[ra] = rb;
    }

    const f32 linearSq = config_.sleepLinearSpeed * config_.sleepLinearSpeed;
    const f32 angularSq = config_.sleepAngularSpeed * config_.sleepAngularSpeed;
    std::vector<f32> calmest(n, FLT_MAX);
    for (u32 i = 0; i < n; ++i) {
        Body& b = bodies_[i];
        if (!movable(b)) continue;
        const bool calm = b.allowSleep && b.vel.lengthSq() <= linearSq && b.angVel * b.angVel <= angularSq;
        b.sleepTimer = calm ? b.sleepTimer + dt : 0.0f;
        const u32 r = root(i);
        calmest[r] = std::min(calmest[r], b.sleepTimer);
    }

    std::vector<u32> islandOfRoot(n, 0);
    for (u32 i = 0; i < n; ++i) {
        Body& b = bodies_[i];
        if (!movable(b)) continue;
        const u32 r = root(i);
        if (calmest[r] < config_.timeToSleep) continue;
        if (islandOfRoot[r] == 0) islandOfRoot[r] = nextIsland_++;
        b.awake = false;
        b.vel = {};
        b.angVel = 0.0f;
        b.island = islandOfRoot[r];
    }
}

// ------------------------------------------------------------------ queries

bool Physics2D::raycast(Vec2 from, Vec2 to, RayHit& hit, u16 mask) const {
    bool found = false;
    f32 best = FLT_MAX;
    for (u32 i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        if (!b.alive || b.isSensor || (b.category & mask) == 0) continue;
        f32 t = 0.0f;
        Vec2 n;
        const bool hitShape = b.shape.type == ShapeType::Circle
                                  ? phys::raycastCircle(b.pos, b.shape.radius, from, to, t, n)
                                  : phys::raycastBox(b.pose, b.shape.halfExtents, from, to, t, n);
        if (hitShape && t < best) {
            best = t;
            hit = RayHit{BodyId{i, b.generation}, from + (to - from) * t, n, t};
            found = true;
        }
    }
    return found;
}

void Physics2D::queryPoint(Vec2 point, std::vector<BodyId>& out, u16 mask) const {
    for (u32 i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        if (!b.alive || (b.category & mask) == 0) continue;
        const bool inside = b.shape.type == ShapeType::Circle ? phys::pointInCircle(b.pos, b.shape.radius, point)
                                                              : phys::pointInBox(b.pose, b.shape.halfExtents, point);
        if (inside) out.push_back(BodyId{i, b.generation});
    }
}

void Physics2D::queryBox(const Rect& area, std::vector<BodyId>& out, u16 mask) const {
    for (u32 i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        if (!b.alive || (b.category & mask) == 0) continue;
        if (b.aabbMax.x >= area.x && b.aabbMin.x <= area.x + area.w && b.aabbMax.y >= area.y &&
            b.aabbMin.y <= area.y + area.h) {
            out.push_back(BodyId{i, b.generation});
        }
    }
}

}  // namespace vayu
