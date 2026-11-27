#pragma once
// Parent/child hierarchy operations and world-transform propagation.
#include "vayu/ecs/World.h"
#include "vayu/scene/Components.h"

#include <vector>

namespace vayu::scene {

/// Re-parents `child` under `parent` (kNullEntity makes it a root). The child's local transform
/// is left unchanged. Returns false for dead entities or if the change would create a cycle.
bool setParent(World& world, Entity child, Entity parent);

Entity parentOf(const World& world, Entity e);
std::vector<Entity> childrenOf(const World& world, Entity e);

/// Destroys `root` and every descendant.
void destroyRecursive(World& world, Entity root);

/// Recomputes WorldTransform for every entity with a Transform, parents before children.
void updateWorldTransforms(World& world);

}  // namespace vayu::scene
