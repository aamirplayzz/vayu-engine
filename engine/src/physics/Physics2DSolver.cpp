// Physics2D: contact generation (sweep and prune + narrow phase) and the sequential-impulse solver.
#include "vayu/physics/Physics2D.h"

#include <algorithm>

namespace vayu {
namespace {

bool movable(f32 invMass, bool awake) { return invMass > 0.0f && awake; }

}  // namespace

// ------------------------------------------------------------------ contact generation

void Physics2D::findContacts() {
    std::map<u64, Manifold> next;

    // Sweep and prune along x: bodies are sorted by the left edge of their bounding box, so for each
    // body only the following ones that start before its right edge can overlap it.
    for (usize ii = 0; ii < sweepOrder_.size(); ++ii) {
        const u32 i = sweepOrder_[ii];
        const Body& bi = bodies_[i];
        for (usize jj = ii + 1; jj < sweepOrder_.size(); ++jj) {
            const u32 j = sweepOrder_[jj];
            const Body& bj = bodies_[j];
            if (bj.aabbMin.x > bi.aabbMax.x) break;
            if (bj.aabbMin.y > bi.aabbMax.y || bj.aabbMax.y < bi.aabbMin.y) continue;
            processPair(i, j, next);
        }
    }

    for (const auto& entry : manifolds_) {  // contacts that no longer exist
        if (next.find(entry.first) != next.end()) continue;
        const Manifold& m = entry.second;
        endEvents_.push_back({idOf(m.a), idOf(m.b), m.count > 0 ? m.points[0].point : Vec2{}, m.normal, 0.0f, m.sensor});
    }
    manifolds_.swap(next);
}

void Physics2D::processPair(u32 i, u32 j, std::map<u64, Manifold>& next) {
    Body& a = bodies_[i];
    Body& b = bodies_[j];
    if (a.type != BodyType::Dynamic && b.type != BodyType::Dynamic) return;  // needs one simulated body
    if ((a.category & b.mask) == 0 || (b.category & a.mask) == 0) return;

    const u64 key = pairKey(i, j);
    const auto old = manifolds_.find(key);

    const auto active = [](const Body& x) {
        return x.type == BodyType::Kinematic || (x.type == BodyType::Dynamic && x.awake);
    };
    if (!active(a) && !active(b)) {  // both resting: nothing can have changed
        if (old != manifolds_.end()) next.emplace(key, old->second);
        return;
    }

    // Order the pair by shape type (then index) so the collision routines can assume it.
    u32 first = std::min(i, j);
    u32 second = std::max(i, j);
    if (bodies_[first].shape.type > bodies_[second].shape.type) std::swap(first, second);
    const Body& A = bodies_[first];
    const Body& B = bodies_[second];

    phys::Manifold2D geometry;
    bool touching;
    if (A.shape.type == ShapeType::Circle && B.shape.type == ShapeType::Circle) {
        touching = phys::collideCircles(A.pose, A.shape.radius, B.pose, B.shape.radius, geometry);
    } else if (A.shape.type == ShapeType::Circle) {
        touching = phys::collideCircleBox(A.pose, A.shape.radius, B.pose, B.shape.halfExtents, geometry);
    } else {
        touching = phys::collideBoxes(A.pose, A.shape.halfExtents, B.pose, B.shape.halfExtents, geometry);
    }
    if (!touching) return;

    Manifold m;
    m.a = first;
    m.b = second;
    m.normal = geometry.normal;
    m.count = geometry.count;
    m.friction = std::sqrt(A.friction * B.friction);
    m.restitution = std::max(A.restitution, B.restitution);
    m.sensor = A.isSensor || B.isSensor;
    for (int k = 0; k < m.count; ++k) {
        m.points[k].point = geometry.points[k].point;
        m.points[k].depth = geometry.points[k].depth;
        m.points[k].id = geometry.points[k].id;
    }

    if (old == manifolds_.end()) {
        beginEvents_.push_back({idOf(first), idOf(second), m.points[0].point, m.normal, 0.0f, m.sensor});
        beginKeys_.push_back(key);
    } else if (!m.sensor) {  // warm starting: reuse the impulses of contact points that persist
        for (int k = 0; k < m.count; ++k) {
            for (int q = 0; q < old->second.count; ++q) {
                if (old->second.points[q].id == m.points[k].id) {
                    m.points[k].normalImpulse = old->second.points[q].normalImpulse;
                    m.points[k].tangentImpulse = old->second.points[q].tangentImpulse;
                    break;
                }
            }
        }
    }

    if (!m.sensor) {  // a resting body is woken by an awake dynamic body or a moving kinematic one
        for (const u32 index : {first, second}) {
            const Body& sleeper = bodies_[index];
            if (sleeper.type != BodyType::Dynamic || sleeper.awake) continue;
            const Body& other = bodies_[index == first ? second : first];
            const bool otherMoves = other.type == BodyType::Dynamic
                                        ? other.awake
                                        : (other.type == BodyType::Kinematic && (other.vel.lengthSq() > 0.0f || other.angVel != 0.0f));
            if (otherMoves) wakeBody(index);
        }
    }
    next[key] = m;
}

// ------------------------------------------------------------------ solver

namespace {

inline void applyPairImpulse(Vec2& velocityA, f32& angularA, f32 invMassA, f32 invInertiaA, Vec2 rA, Vec2& velocityB,
                         f32& angularB, f32 invMassB, f32 invInertiaB, Vec2 rB, Vec2 impulse) {
    velocityA -= impulse * invMassA;
    angularA -= invInertiaA * cross(rA, impulse);
    velocityB += impulse * invMassB;
    angularB += invInertiaB * cross(rB, impulse);
}

}  // namespace

void Physics2D::prepareContacts(f32 dt) {
    const f32 invDt = 1.0f / dt;

    // Pass 1: effective masses and target velocities, measured before any warm starting so that
    // restitution sees the true impact velocity.
    for (auto& entry : manifolds_) {
        Manifold& m = entry.second;
        const Body& A = bodies_[m.a];
        const Body& B = bodies_[m.b];
        if (m.sensor || !(movable(A.invMass, A.awake) || movable(B.invMass, B.awake))) continue;

        const Vec2 n = m.normal;
        const Vec2 t{n.y, -n.x};
        for (int k = 0; k < m.count; ++k) {
            ContactState& c = m.points[k];
            c.rA = c.point - A.pos;
            c.rB = c.point - B.pos;

            const f32 rnA = cross(c.rA, n);
            const f32 rnB = cross(c.rB, n);
            const f32 kNormal = A.invMass + B.invMass + A.invInertia * rnA * rnA + B.invInertia * rnB * rnB;
            c.normalMass = kNormal > 0.0f ? 1.0f / kNormal : 0.0f;

            const f32 rtA = cross(c.rA, t);
            const f32 rtB = cross(c.rB, t);
            const f32 kTangent = A.invMass + B.invMass + A.invInertia * rtA * rtA + B.invInertia * rtB * rtB;
            c.tangentMass = kTangent > 0.0f ? 1.0f / kTangent : 0.0f;

            // Velocity the contact should end up with along the normal: enough to push out of any
            // penetration beyond the slop, or to bounce, whichever is larger.
            f32 target = config_.baumgarte * invDt * std::max(0.0f, c.depth - config_.linearSlop);
            const Vec2 relative = B.vel + cross(B.angVel, c.rB) - A.vel - cross(A.angVel, c.rA);
            const f32 approach = dot(relative, n);
            if (approach < -config_.restitutionThreshold) target = std::max(target, -m.restitution * approach);
            c.bias = target;
        }
    }

    // Pass 2: warm start with the impulses carried over from the previous step.
    for (auto& entry : manifolds_) {
        Manifold& m = entry.second;
        Body& A = bodies_[m.a];
        Body& B = bodies_[m.b];
        if (m.sensor || !(movable(A.invMass, A.awake) || movable(B.invMass, B.awake))) continue;
        const Vec2 n = m.normal;
        const Vec2 t{n.y, -n.x};
        for (int k = 0; k < m.count; ++k) {
            const ContactState& c = m.points[k];
            applyPairImpulse(A.vel, A.angVel, A.invMass, A.invInertia, c.rA, B.vel, B.angVel, B.invMass, B.invInertia, c.rB,
                         n * c.normalImpulse + t * c.tangentImpulse);
        }
    }
}

void Physics2D::solveContacts() {
    for (auto& entry : manifolds_) {
        Manifold& m = entry.second;
        Body& A = bodies_[m.a];
        Body& B = bodies_[m.b];
        if (m.sensor || !(movable(A.invMass, A.awake) || movable(B.invMass, B.awake))) continue;

        const Vec2 n = m.normal;
        const Vec2 t{n.y, -n.x};

        // Friction first: the normal constraint is the more important one, so it gets the last word.
        for (int k = 0; k < m.count; ++k) {
            ContactState& c = m.points[k];
            const Vec2 relative = B.vel + cross(B.angVel, c.rB) - A.vel - cross(A.angVel, c.rA);
            const f32 limit = m.friction * c.normalImpulse;
            const f32 accumulated = clamp(c.tangentImpulse - c.tangentMass * dot(relative, t), -limit, limit);
            const f32 delta = accumulated - c.tangentImpulse;
            c.tangentImpulse = accumulated;
            applyPairImpulse(A.vel, A.angVel, A.invMass, A.invInertia, c.rA, B.vel, B.angVel, B.invMass, B.invInertia, c.rB,
                         t * delta);
        }
        for (int k = 0; k < m.count; ++k) {
            ContactState& c = m.points[k];
            const Vec2 relative = B.vel + cross(B.angVel, c.rB) - A.vel - cross(A.angVel, c.rA);
            const f32 accumulated = std::max(c.normalImpulse + c.normalMass * (c.bias - dot(relative, n)), 0.0f);
            const f32 delta = accumulated - c.normalImpulse;
            c.normalImpulse = accumulated;
            applyPairImpulse(A.vel, A.angVel, A.invMass, A.invInertia, c.rA, B.vel, B.angVel, B.invMass, B.invInertia, c.rB,
                         n * delta);
        }
    }
}

}  // namespace vayu
