#include "vayu/scene/SceneGraph.h"

namespace vayu::scene {
namespace {

void unlink(World& world, Entity child) {
    Hierarchy* h = world.tryGet<Hierarchy>(child);
    if (!h) return;
    if (Hierarchy* p = world.tryGet<Hierarchy>(h->parent)) {
        if (p->firstChild == child) p->firstChild = h->nextSibling;
    }
    if (Hierarchy* prev = world.tryGet<Hierarchy>(h->prevSibling)) prev->nextSibling = h->nextSibling;
    if (Hierarchy* next = world.tryGet<Hierarchy>(h->nextSibling)) next->prevSibling = h->prevSibling;
    h->parent = kNullEntity;
    h->prevSibling = kNullEntity;
    h->nextSibling = kNullEntity;
}

void setWorldMatrix(World& world, Entity e, const Mat4& matrix) {
    if (WorldTransform* w = world.tryGet<WorldTransform>(e)) {
        w->matrix = matrix;
    } else {
        world.add<WorldTransform>(e, WorldTransform{matrix});
    }
}

}  // namespace

bool setParent(World& world, Entity child, Entity parent) {
    if (!world.alive(child)) return false;
    if (!parent.isNull() && !world.alive(parent)) return false;
    if (child == parent) return false;

    // Refuse to make an entity its own ancestor.
    for (Entity a = parent; world.alive(a);) {
        if (a == child) return false;
        const Hierarchy* h = world.tryGet<Hierarchy>(a);
        if (!h) break;
        a = h->parent;
    }

    // Create components first: adding may reallocate pool storage, so take references afterwards.
    if (!world.has<Hierarchy>(child)) world.add<Hierarchy>(child);
    if (!parent.isNull() && !world.has<Hierarchy>(parent)) world.add<Hierarchy>(parent);

    unlink(world, child);
    if (parent.isNull()) return true;

    Hierarchy& childLinks = world.get<Hierarchy>(child);
    Hierarchy& parentLinks = world.get<Hierarchy>(parent);
    childLinks.parent = parent;
    childLinks.prevSibling = kNullEntity;
    childLinks.nextSibling = parentLinks.firstChild;
    if (Hierarchy* oldFirst = world.tryGet<Hierarchy>(parentLinks.firstChild)) oldFirst->prevSibling = child;
    parentLinks.firstChild = child;
    return true;
}

Entity parentOf(const World& world, Entity e) {
    const Hierarchy* h = world.tryGet<Hierarchy>(e);
    return (h && world.alive(h->parent)) ? h->parent : kNullEntity;
}

std::vector<Entity> childrenOf(const World& world, Entity e) {
    std::vector<Entity> out;
    const Hierarchy* h = world.tryGet<Hierarchy>(e);
    if (!h) return out;
    for (Entity c = h->firstChild; world.alive(c); c = world.get<Hierarchy>(c).nextSibling) out.push_back(c);
    return out;
}

void destroyRecursive(World& world, Entity root) {
    if (!world.alive(root)) return;
    unlink(world, root);

    std::vector<Entity> stack{root};
    std::vector<Entity> doomed;
    while (!stack.empty()) {
        const Entity e = stack.back();
        stack.pop_back();
        doomed.push_back(e);
        for (Entity c : childrenOf(world, e)) stack.push_back(c);
    }
    for (Entity e : doomed) world.destroy(e);
}

void updateWorldTransforms(World& world) {
    std::vector<Entity> stack;
    world.each<Transform>([&](Entity root, Transform& local) {
        const Hierarchy* links = world.tryGet<Hierarchy>(root);
        if (links && world.alive(links->parent)) return;  // reached through its parent instead

        setWorldMatrix(world, root, local.toMatrix());
        stack.clear();
        stack.push_back(root);
        while (!stack.empty()) {
            const Entity current = stack.back();
            stack.pop_back();
            const Hierarchy* h = world.tryGet<Hierarchy>(current);
            if (!h) continue;
            const Mat4 parentWorld = world.get<WorldTransform>(current).matrix;
            for (Entity c = h->firstChild; world.alive(c); c = world.get<Hierarchy>(c).nextSibling) {
                const Transform* t = world.tryGet<Transform>(c);
                setWorldMatrix(world, c, parentWorld * (t ? t->toMatrix() : Mat4()));
                stack.push_back(c);
            }
        }
    });
}

}  // namespace vayu::scene
