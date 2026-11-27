#pragma once
// Small allocators for per-frame scratch memory and fixed-size object pools.
#include "vayu/core/Types.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

namespace vayu {

/// Bump allocator. Allocation is a pointer increment; everything is released at once with reset().
/// Only trivially destructible types may be created in it (destructors are never run).
class LinearAllocator {
public:
    explicit LinearAllocator(usize capacityBytes) : buffer_(new u8[capacityBytes]), capacity_(capacityBytes) {}
    LinearAllocator(const LinearAllocator&) = delete;
    LinearAllocator& operator=(const LinearAllocator&) = delete;

    /// Returns nullptr when out of space. `alignment` must be a power of two.
    void* allocate(usize size, usize alignment = alignof(std::max_align_t)) {
        const auto base = reinterpret_cast<std::uintptr_t>(buffer_.get());
        const std::uintptr_t current = base + offset_;
        const std::uintptr_t aligned = (current + (alignment - 1)) & ~static_cast<std::uintptr_t>(alignment - 1);
        const usize newOffset = static_cast<usize>(aligned - base) + size;
        if (newOffset > capacity_) return nullptr;
        offset_ = newOffset;
        return reinterpret_cast<void*>(aligned);
    }

    template <class T, class... Args>
    T* create(Args&&... args) {
        static_assert(std::is_trivially_destructible<T>::value, "LinearAllocator never runs destructors");
        void* memory = allocate(sizeof(T), alignof(T));
        return memory ? new (memory) T{std::forward<Args>(args)...} : nullptr;
    }

    template <class T>
    T* allocateArray(usize count) {
        static_assert(std::is_trivially_destructible<T>::value, "LinearAllocator never runs destructors");
        void* memory = allocate(sizeof(T) * count, alignof(T));
        if (!memory) return nullptr;
        T* items = static_cast<T*>(memory);
        for (usize i = 0; i < count; ++i) new (items + i) T();
        return items;
    }

    void reset() { offset_ = 0; }
    usize used() const { return offset_; }
    usize capacity() const { return capacity_; }

private:
    std::unique_ptr<u8[]> buffer_;
    usize capacity_;
    usize offset_ = 0;
};

/// Fixed-size object pool with O(1) create/destroy and stable addresses.
/// Live objects must be destroy()ed by the caller before the pool goes away.
template <class T>
class ObjectPool {
public:
    explicit ObjectPool(usize chunkSize = 64) : chunkSize_(chunkSize ? chunkSize : 1) {}
    ObjectPool(const ObjectPool&) = delete;
    ObjectPool& operator=(const ObjectPool&) = delete;
    ~ObjectPool() { VAYU_ASSERT(live_ == 0, "ObjectPool destroyed while objects are still alive"); }

    template <class... Args>
    T* create(Args&&... args) {
        if (!freeList_) grow();
        Slot* slot = freeList_;
        freeList_ = slot->next;
        ++live_;
        return new (static_cast<void*>(slot->storage)) T(std::forward<Args>(args)...);
    }

    void destroy(T* object) {
        if (!object) return;
        object->~T();
        Slot* slot = reinterpret_cast<Slot*>(object);
        slot->next = freeList_;
        freeList_ = slot;
        --live_;
    }

    usize liveCount() const { return live_; }

private:
    union Slot {
        alignas(T) unsigned char storage[sizeof(T)];
        Slot* next;
    };

    void grow() {
        std::unique_ptr<Slot[]> chunk(new Slot[chunkSize_]);
        for (usize i = 0; i < chunkSize_; ++i) {
            chunk[i].next = (i + 1 < chunkSize_) ? &chunk[i + 1] : freeList_;
        }
        freeList_ = &chunk[0];
        chunks_.push_back(std::move(chunk));
    }

    usize chunkSize_;
    usize live_ = 0;
    Slot* freeList_ = nullptr;
    std::vector<std::unique_ptr<Slot[]>> chunks_;
};

}  // namespace vayu
