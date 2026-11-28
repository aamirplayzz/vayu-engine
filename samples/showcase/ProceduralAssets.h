#pragma once
// Textures and sounds generated in code, so the showcase needs no asset files at all.
#include "vayu/engine/Engine.h"

namespace vayu::showcase {

/// White disc with a soft edge, a light-to-dark shading and a dark stripe so that rotation is visible.
TexturePtr makeDiscTexture(Engine& engine, u32 size = 64);
/// White rounded square with a darker border and a diagonal stripe.
TexturePtr makeBoxTexture(Engine& engine, u32 size = 64);
/// Radial falloff (white in the middle, transparent at the edge) for additive particles.
TexturePtr makeGlowTexture(Engine& engine, u32 size = 64);
TexturePtr makeCheckerTexture(Engine& engine, u32 size, u32 cells, const Color& a, const Color& b);

/// Short decaying sine blip.
AudioClipPtr makeBlip(f32 frequency, f32 seconds, f32 volume = 0.6f, u32 sampleRate = 44100);

/// A pleasant saturated colour.
Color paletteColor(Random& random);

}  // namespace vayu::showcase
