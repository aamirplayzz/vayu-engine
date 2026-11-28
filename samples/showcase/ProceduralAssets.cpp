#include "ProceduralAssets.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace vayu::showcase {

namespace {

TextureOptions persistentOptions() {
    TextureOptions o;
    o.keepCpuCopy = true;  // generated textures have no file to be re-read from after a GPU context loss
    o.generateMipmaps = false;
    return o;
}

void put(std::vector<u8>& rgba, u32 size, u32 x, u32 y, f32 r, f32 g, f32 b, f32 a) {
    u8* p = &rgba[(static_cast<usize>(y) * size + x) * 4];
    p[0] = static_cast<u8>(clamp(r, 0.0f, 1.0f) * 255.0f + 0.5f);
    p[1] = static_cast<u8>(clamp(g, 0.0f, 1.0f) * 255.0f + 0.5f);
    p[2] = static_cast<u8>(clamp(b, 0.0f, 1.0f) * 255.0f + 0.5f);
    p[3] = static_cast<u8>(clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f);
}

}  // namespace

TexturePtr makeDiscTexture(Engine& engine, u32 size) {
    std::vector<u8> rgba(static_cast<usize>(size) * size * 4);
    const f32 half = static_cast<f32>(size) * 0.5f;
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const f32 dx = (static_cast<f32>(x) + 0.5f - half) / half;
            const f32 dy = (static_cast<f32>(y) + 0.5f - half) / half;
            const f32 d = std::sqrt(dx * dx + dy * dy);
            const f32 alpha = clamp((1.0f - d) * half, 0.0f, 1.0f);  // one pixel of anti-aliasing
            f32 shade = 1.0f - 0.22f * d;                            // darker towards the rim
            const f32 hx = dx + 0.35f;                               // highlight up and to the left
            const f32 hy = dy + 0.35f;
            shade += 0.20f * std::max(0.0f, 1.0f - std::sqrt(hx * hx + hy * hy) * 1.6f);
            if (std::fabs(dx) < 0.09f && d < 0.92f) shade *= 0.62f;  // stripe: shows the rotation
            put(rgba, size, x, y, shade, shade, shade, alpha);
        }
    }
    return engine.assets().createTexture(size, size, rgba.data(), persistentOptions());
}

TexturePtr makeBoxTexture(Engine& engine, u32 size) {
    std::vector<u8> rgba(static_cast<usize>(size) * size * 4);
    const f32 half = static_cast<f32>(size) * 0.5f;
    const f32 corner = 0.22f;  // corner radius as a fraction of the half size
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const f32 dx = std::fabs((static_cast<f32>(x) + 0.5f - half) / half);
            const f32 dy = std::fabs((static_cast<f32>(y) + 0.5f - half) / half);
            // Signed distance to a rounded square of half size 1.
            const f32 qx = std::max(dx - (1.0f - corner), 0.0f);
            const f32 qy = std::max(dy - (1.0f - corner), 0.0f);
            const f32 outside = std::sqrt(qx * qx + qy * qy) - corner;
            const f32 alpha = clamp(0.5f - outside * half, 0.0f, 1.0f);
            f32 shade = 0.95f;
            if (outside > -0.14f) shade = 0.72f;                                      // border
            if (std::fabs((dx - dy)) < 0.07f && std::max(dx, dy) < 0.8f) shade *= 0.8f;  // diagonal marking
            put(rgba, size, x, y, shade, shade, shade, alpha);
        }
    }
    return engine.assets().createTexture(size, size, rgba.data(), persistentOptions());
}

TexturePtr makeGlowTexture(Engine& engine, u32 size) {
    std::vector<u8> rgba(static_cast<usize>(size) * size * 4);
    const f32 half = static_cast<f32>(size) * 0.5f;
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const f32 dx = (static_cast<f32>(x) + 0.5f - half) / half;
            const f32 dy = (static_cast<f32>(y) + 0.5f - half) / half;
            const f32 d = std::min(1.0f, std::sqrt(dx * dx + dy * dy));
            const f32 falloff = (1.0f - d) * (1.0f - d);
            put(rgba, size, x, y, 1.0f, 1.0f, 1.0f, falloff);
        }
    }
    return engine.assets().createTexture(size, size, rgba.data(), persistentOptions());
}

TexturePtr makeCheckerTexture(Engine& engine, u32 size, u32 cells, const Color& a, const Color& b) {
    std::vector<u8> rgba(static_cast<usize>(size) * size * 4);
    const u32 cell = std::max(1u, size / std::max(1u, cells));
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const Color& c = (((x / cell) + (y / cell)) % 2 == 0) ? a : b;
            put(rgba, size, x, y, c.r, c.g, c.b, c.a);
        }
    }
    TextureOptions options = persistentOptions();
    options.wrap = gfx::WrapMode::Repeat;
    return engine.assets().createTexture(size, size, rgba.data(), options);
}

AudioClipPtr makeBlip(f32 frequency, f32 seconds, f32 volume, u32 sampleRate) {
    auto clip = std::make_shared<AudioClip>();
    clip->sampleRate = sampleRate;
    clip->channels = 1;
    const u32 frames = static_cast<u32>(seconds * static_cast<f32>(sampleRate));
    clip->samples.resize(frames);
    for (u32 i = 0; i < frames; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(sampleRate);
        const f32 envelope = std::exp(-t * 7.0f / seconds) * clamp(t * 400.0f, 0.0f, 1.0f);  // fast attack, decay
        const f32 sample = std::sin(kTwoPi * frequency * t) * envelope * volume;
        clip->samples[i] = static_cast<i16>(clamp(sample, -1.0f, 1.0f) * 32767.0f);
    }
    return clip;
}

Color paletteColor(Random& random) {
    static const u32 kColors[] = {0xFF5D73, 0xFFB347, 0xFFE066, 0x6BD968, 0x4ECDC4, 0x4D9DE0, 0x9B6DFF, 0xFF7BAC};
    return Color::fromHex(kColors[random.rangeInt(0, 7)]);
}

}  // namespace vayu::showcase
