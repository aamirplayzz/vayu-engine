#pragma once
#include "vayu/core/Types.h"

#include <functional>

namespace vayu {

/// Lightweight entity handle. The generation makes stale handles detectable after an
/// entity slot has been recycled.
struct Entity {
    u32 index = 0xFFFFFFFFu;
    u32 generation = 0;

    constexpr bool isNull() const { return index == 0xFFFFFFFFu; }
    friend constexpr bool operator==(Entity a, Entity b) { return a.index == b.index && a.generation == b.generation; }
    friend constexpr bool operator!=(Entity a, Entity b) { return !(a == b); }
};

inline constexpr Entity kNullEntity{};

struct EntityHash {
    usize operator()(Entity e) const noexcept {
        return std::hash<u64>()((static_cast<u64>(e.generation) << 32) | e.index);
    }
};

}  // namespace vayu
