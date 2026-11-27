#pragma once
// Core scene components.
#include "vayu/ecs/Entity.h"
#include "vayu/math/Mat4.h"

#include <string>

namespace vayu {

/// Local transform (relative to the parent, or to the world for root entities).
struct Transform {
    Vec3 position{0.0f, 0.0f, 0.0f};
    Quat rotation{};
    Vec3 scale{1.0f, 1.0f, 1.0f};

    Mat4 toMatrix() const { return Mat4::trs(position, rotation, scale); }

    /// Convenience for planar (2D) objects: rotate about the Z axis.
    void setRotationZ(f32 rad) { rotation = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, rad); }
    /// Valid when the rotation is purely about Z.
    f32 rotationZ() const { return 2.0f * std::atan2(rotation.z, rotation.w); }
};

/// Cached world matrix, written by scene::updateWorldTransforms().
struct WorldTransform {
    Mat4 matrix;
    Vec3 position() const { return matrix.translationPart(); }
};

/// Intrusive parent/child links. Use the functions in SceneGraph.h to modify them.
struct Hierarchy {
    Entity parent;
    Entity firstChild;
    Entity nextSibling;
    Entity prevSibling;
};

struct Name {
    std::string value;
};

}  // namespace vayu
