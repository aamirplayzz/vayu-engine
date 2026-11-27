#pragma once
// Entity-component storage.
//
//   World world;
//   Entity e = world.create();
//   world.add<Transform>(e);
//   world.each<Transform, Sprite>([](Entity e, Transform& t, Sprite& s) { ... });
//
// Rules for each<>(): do not add or remove components of the iterated types from inside the
// callback. Use destroyLater() (flushed by the engine each frame) to delete entities while iterating.
#include "vayu/core/Log.h"
#include "vayu/ecs/ComponentPool.h"
#include "vayu/ecs/Entity.h"

#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace vayu {

namespace detail {
inline usize nextComponentTypeId() {
    static usize counter = 0;
    return counter++;
}
template <class C>
usize componentTypeId() {
    static const usize id = nextComponentTypeId();
    return id;
}
}  // namespace detail

class World {
public:
    World() = default;
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    Entity create() {
        u32 index;
        if (!freeList_.empty()) {
            index = freeList_.back();
            freeList_.pop_back();
        } else {
            index = static_cast<u32>(generations_.size());
            generations_.push_back(0);
            alive_.push_back(0);
        }
        alive_[index] = 1;
        ++aliveCount_;
        return Entity{index, generations_[index]};
    }

    bool alive(Entity e) const {
        return !e.isNull() && e.index < generations_.size() && alive_[e.index] != 0 &&
               generations_[e.index] == e.generation;
    }

    /// Removes the entity and all its components immediately.
    void destroy(Entity e) {
        if (!alive(e)) return;
        for (auto& pool : pools_) {
            if (pool) pool->remove(e.index);
        }
        alive_[e.index] = 0;
        ++generations_[e.index];
        freeList_.push_back(e.index);
        --aliveCount_;
    }

    /// Safe to call while iterating; the entity is removed by flushDestroyed().
    void destroyLater(Entity e) {
        if (alive(e)) pendingDestroy_.push_back(e);
    }

    void flushDestroyed() {
        std::vector<Entity> list;
        list.swap(pendingDestroy_);
        for (Entity e : list) destroy(e);
    }

    usize entityCount() const { return aliveCount_; }

    /// Destroys every entity; all existing handles become invalid.
    void clear() {
        for (auto& pool : pools_) {
            if (pool) pool->clear();
        }
        freeList_.clear();
        for (u32 i = 0; i < generations_.size(); ++i) {
            if (alive_[i] != 0) {
                alive_[i] = 0;
                ++generations_[i];
            }
            freeList_.push_back(i);
        }
        aliveCount_ = 0;
        pendingDestroy_.clear();
    }

    /// Adds (or replaces) a component, constructing it with `C{args...}`.
    template <class C, class... Args>
    C& add(Entity e, Args&&... args) {
        if (!alive(e)) {
            VAYU_LOGE("ecs", "add<component>() on a dead or null entity ignored");
            static thread_local C scratch;
            scratch = C{};
            return scratch;
        }
        return poolOrCreate<C>().emplace(e.index, std::forward<Args>(args)...);
    }

    template <class C>
    bool has(Entity e) const {
        const Pool<C>* p = pool<C>();
        return p != nullptr && alive(e) && p->contains(e.index);
    }

    /// Precondition: has<C>(e).
    template <class C>
    C& get(Entity e) {
        VAYU_ASSERT(has<C>(e), "get<component>() on an entity without that component");
        return pool<C>()->get(e.index);
    }

    template <class C>
    const C& get(Entity e) const {
        VAYU_ASSERT(has<C>(e), "get<component>() on an entity without that component");
        return pool<C>()->get(e.index);
    }

    template <class C>
    C* tryGet(Entity e) {
        Pool<C>* p = pool<C>();
        return (p != nullptr && alive(e)) ? p->tryGet(e.index) : nullptr;
    }

    template <class C>
    const C* tryGet(Entity e) const {
        const Pool<C>* p = pool<C>();
        return (p != nullptr && alive(e)) ? p->tryGet(e.index) : nullptr;
    }

    template <class C>
    void remove(Entity e) {
        Pool<C>* p = pool<C>();
        if (p != nullptr && alive(e)) p->remove(e.index);
    }

    template <class C>
    usize count() const {
        const Pool<C>* p = pool<C>();
        return p ? p->size() : 0;
    }

    /// Calls fn(Entity, Cs&...) for every entity that has all of the listed components.
    template <class... Cs, class F>
    void each(F&& fn) {
        static_assert(sizeof...(Cs) > 0, "each<> needs at least one component type");
        const std::tuple<Pool<Cs>*...> pools{pool<Cs>()...};
        if (!((std::get<Pool<Cs>*>(pools) != nullptr) && ...)) return;

        // Drive the loop with the smallest pool so sparse combinations stay cheap.
        const std::vector<u32>* driver = nullptr;
        usize smallest = ~usize{0};
        auto consider = [&](const IPool& p, const std::vector<u32>& entities) {
            if (p.size() < smallest) {
                smallest = p.size();
                driver = &entities;
            }
        };
        (consider(*std::get<Pool<Cs>*>(pools), std::get<Pool<Cs>*>(pools)->entities()), ...);

        for (usize i = 0; i < driver->size(); ++i) {
            const u32 index = (*driver)[i];
            if ((std::get<Pool<Cs>*>(pools)->contains(index) && ...)) {
                fn(Entity{index, generations_[index]}, std::get<Pool<Cs>*>(pools)->get(index)...);
            }
        }
    }

private:
    template <class C>
    Pool<C>* pool() const {
        const usize id = detail::componentTypeId<C>();
        return id < pools_.size() ? static_cast<Pool<C>*>(pools_[id].get()) : nullptr;
    }

    template <class C>
    Pool<C>& poolOrCreate() {
        const usize id = detail::componentTypeId<C>();
        if (id >= pools_.size()) pools_.resize(id + 1);
        if (!pools_[id]) pools_[id] = std::make_unique<Pool<C>>();
        return *static_cast<Pool<C>*>(pools_[id].get());
    }

    std::vector<u32> generations_;
    std::vector<u8> alive_;
    std::vector<u32> freeList_;
    usize aliveCount_ = 0;
    std::vector<std::unique_ptr<IPool>> pools_;  // indexed by component type id
    std::vector<Entity> pendingDestroy_;
};

}  // namespace vayu
