#pragma once
#include "vayu/core/Types.h"

#include <utility>
#include <vector>

namespace vayu {

class IPool {
public:
    virtual ~IPool() = default;
    virtual bool contains(u32 entityIndex) const = 0;
    virtual void remove(u32 entityIndex) = 0;
    virtual void clear() = 0;
    virtual usize size() const = 0;
};

/// Sparse-set storage: O(1) add/remove/lookup and tightly packed component data for fast iteration.
template <class T>
class Pool final : public IPool {
public:
    template <class... Args>
    T& emplace(u32 entityIndex, Args&&... args) {
        if (entityIndex >= sparse_.size()) sparse_.resize(static_cast<usize>(entityIndex) + 1, kNone);
        const u32 existing = sparse_[entityIndex];
        if (existing != kNone) {
            data_[existing] = T{std::forward<Args>(args)...};
            return data_[existing];
        }
        sparse_[entityIndex] = static_cast<u32>(dense_.size());
        dense_.push_back(entityIndex);
        data_.push_back(T{std::forward<Args>(args)...});
        return data_.back();
    }

    bool contains(u32 entityIndex) const override {
        return entityIndex < sparse_.size() && sparse_[entityIndex] != kNone;
    }

    T& get(u32 entityIndex) { return data_[sparse_[entityIndex]]; }
    const T& get(u32 entityIndex) const { return data_[sparse_[entityIndex]]; }
    T* tryGet(u32 entityIndex) { return contains(entityIndex) ? &data_[sparse_[entityIndex]] : nullptr; }
    const T* tryGet(u32 entityIndex) const { return contains(entityIndex) ? &data_[sparse_[entityIndex]] : nullptr; }

    void remove(u32 entityIndex) override {
        if (!contains(entityIndex)) return;
        const u32 slot = sparse_[entityIndex];
        const u32 last = static_cast<u32>(dense_.size()) - 1;
        if (slot != last) {  // swap-and-pop keeps the data dense
            const u32 movedEntity = dense_[last];
            dense_[slot] = movedEntity;
            data_[slot] = std::move(data_[last]);
            sparse_[movedEntity] = slot;
        }
        dense_.pop_back();
        data_.pop_back();
        sparse_[entityIndex] = kNone;
    }

    void clear() override {
        sparse_.clear();
        dense_.clear();
        data_.clear();
    }

    usize size() const override { return dense_.size(); }
    const std::vector<u32>& entities() const { return dense_; }
    std::vector<T>& data() { return data_; }

private:
    static constexpr u32 kNone = 0xFFFFFFFFu;
    std::vector<u32> sparse_;  // entity index -> slot in dense_/data_
    std::vector<u32> dense_;   // slot -> entity index
    std::vector<T> data_;      // slot -> component
};

}  // namespace vayu
