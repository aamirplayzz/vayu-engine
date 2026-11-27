#pragma once
// Slot allocator that maps 1-based u32 handle ids to objects and recycles freed ids.
#include "vayu/core/Types.h"

#include <vector>

namespace vayu::gfx {

template <class T>
class HandleTable {
public:
    u32 allocate() {
        u32 id;
        if (!free_.empty()) {
            id = free_.back();
            free_.pop_back();
            slots_[id - 1] = Slot{};
        } else {
            slots_.emplace_back();
            id = static_cast<u32>(slots_.size());
        }
        slots_[id - 1].used = true;
        return id;
    }

    /// Pointers stay valid only until the next allocate().
    T* get(u32 id) { return (id != 0 && id <= slots_.size() && slots_[id - 1].used) ? &slots_[id - 1].value : nullptr; }
    const T* get(u32 id) const {
        return (id != 0 && id <= slots_.size() && slots_[id - 1].used) ? &slots_[id - 1].value : nullptr;
    }

    void release(u32 id) {
        if (get(id) == nullptr) return;
        slots_[id - 1] = Slot{};
        free_.push_back(id);
    }

    template <class F>
    void forEach(F&& fn) {
        for (usize i = 0; i < slots_.size(); ++i) {
            if (slots_[i].used) fn(static_cast<u32>(i + 1), slots_[i].value);
        }
    }

    usize liveCount() const { return slots_.size() - free_.size(); }

private:
    struct Slot {
        T value{};
        bool used = false;
    };
    std::vector<Slot> slots_;
    std::vector<u32> free_;
};

}  // namespace vayu::gfx
