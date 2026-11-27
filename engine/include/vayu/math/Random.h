#pragma once
#include "vayu/math/Vec2.h"

namespace vayu {

/// PCG32 (XSH-RR) pseudo random generator: small, fast and reproducible across platforms.
class Random {
public:
    explicit Random(u64 seed = 0x853c49e6748fea9bULL, u64 sequence = 0xda3e39cb94b95bdbULL) {
        reseed(seed, sequence);
    }

    void reseed(u64 seed, u64 sequence = 0xda3e39cb94b95bdbULL) {
        state_ = 0;
        increment_ = (sequence << 1u) | 1u;
        nextU32();
        state_ += seed;
        nextU32();
    }

    u32 nextU32() {
        const u64 old = state_;
        state_ = old * 6364136223846793005ULL + increment_;
        const u32 xorShifted = static_cast<u32>(((old >> 18u) ^ old) >> 27u);
        const u32 rot = static_cast<u32>(old >> 59u);
        return (xorShifted >> rot) | (xorShifted << ((~rot + 1u) & 31u));
    }

    /// Uniform in [0, 1).
    f32 nextFloat() { return static_cast<f32>(nextU32() >> 8) * (1.0f / 16777216.0f); }

    /// Uniform in [lo, hi).
    f32 range(f32 lo, f32 hi) { return lo + (hi - lo) * nextFloat(); }

    /// Uniform integer in [lo, hi] (inclusive).
    i32 rangeInt(i32 lo, i32 hi) {
        if (hi <= lo) return lo;
        const u32 span = static_cast<u32>(hi - lo) + 1u;
        return lo + static_cast<i32>(nextU32() % span);
    }

    bool chance(f32 probability) { return nextFloat() < probability; }

    /// Uniformly distributed point inside the unit disc.
    Vec2 insideUnitCircle() {
        const f32 radius = std::sqrt(nextFloat());
        const f32 angle = nextFloat() * kTwoPi;
        return {radius * std::cos(angle), radius * std::sin(angle)};
    }

private:
    u64 state_ = 0;
    u64 increment_ = 1;
};

}  // namespace vayu
