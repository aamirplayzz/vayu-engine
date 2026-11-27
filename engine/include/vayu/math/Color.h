#pragma once
#include "vayu/math/Math.h"

namespace vayu {

/// Non-premultiplied RGBA colour, components in [0, 1].
struct Color {
    f32 r = 1.0f;
    f32 g = 1.0f;
    f32 b = 1.0f;
    f32 a = 1.0f;

    constexpr Color() = default;
    constexpr Color(f32 r_, f32 g_, f32 b_, f32 a_ = 1.0f) : r(r_), g(g_), b(b_), a(a_) {}

    static constexpr Color fromBytes(u8 r8, u8 g8, u8 b8, u8 a8 = 255) {
        return {r8 / 255.0f, g8 / 255.0f, b8 / 255.0f, a8 / 255.0f};
    }
    /// 0xRRGGBB
    static constexpr Color fromHex(u32 rgb, f32 alpha = 1.0f) {
        return {((rgb >> 16) & 0xFFu) / 255.0f, ((rgb >> 8) & 0xFFu) / 255.0f, (rgb & 0xFFu) / 255.0f, alpha};
    }

    /// Packs to 8 bits per channel; byte order in memory is R, G, B, A (little-endian u32: 0xAABBGGRR).
    constexpr u32 pack() const {
        return quantize(r) | (quantize(g) << 8) | (quantize(b) << 16) | (quantize(a) << 24);
    }

    constexpr Color withAlpha(f32 alpha) const { return {r, g, b, alpha}; }
    constexpr Color operator*(const Color& o) const { return {r * o.r, g * o.g, b * o.b, a * o.a}; }
    constexpr Color operator*(f32 s) const { return {r * s, g * s, b * s, a}; }

private:
    static constexpr u32 quantize(f32 v) {
        return static_cast<u32>(clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    }
};

namespace colors {
inline constexpr Color white{1.0f, 1.0f, 1.0f, 1.0f};
inline constexpr Color black{0.0f, 0.0f, 0.0f, 1.0f};
inline constexpr Color red{1.0f, 0.2f, 0.2f, 1.0f};
inline constexpr Color green{0.3f, 0.9f, 0.4f, 1.0f};
inline constexpr Color blue{0.25f, 0.5f, 1.0f, 1.0f};
inline constexpr Color yellow{1.0f, 0.9f, 0.3f, 1.0f};
inline constexpr Color orange{1.0f, 0.6f, 0.2f, 1.0f};
inline constexpr Color transparent{0.0f, 0.0f, 0.0f, 0.0f};
}  // namespace colors

}  // namespace vayu
