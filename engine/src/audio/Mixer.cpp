#include "vayu/audio/Mixer.h"

#include "vayu/math/Math.h"

#include <algorithm>
#include <cmath>

namespace vayu {

Mixer::Mixer(u32 sampleRate) : sampleRate_(sampleRate >= 8000 ? sampleRate : 48000) { busVolume_.fill(1.0f); }

void Mixer::setSampleRate(u32 sampleRate) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (sampleRate >= 8000) sampleRate_ = sampleRate;
}

u32 Mixer::sampleRate() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sampleRate_;
}

// ------------------------------------------------------------------ voices

Mixer::Voice* Mixer::find(VoiceId id) {
    return const_cast<Voice*>(static_cast<const Mixer*>(this)->find(id));
}

const Mixer::Voice* Mixer::find(VoiceId id) const {
    const u32 slot = id.value & 0xFFu;
    if (slot == 0 || slot > kMaxVoices) return nullptr;
    const Voice& v = voices_[slot - 1];
    return (v.active && v.generation == (id.value >> 8)) ? &v : nullptr;
}

VoiceId Mixer::play(const AudioClipPtr& clip, const PlayParams& p) {
    if (!clip || clip->frames() == 0) return {};
    std::lock_guard<std::mutex> lock(mutex_);

    u32 slot = kMaxVoices;
    for (u32 i = 0; i < kMaxVoices; ++i) {
        if (!voices_[i].active) {
            slot = i;
            break;
        }
    }
    if (slot == kMaxVoices) {  // all busy: replace the least important, oldest sound
        u32 victim = 0;
        for (u32 i = 1; i < kMaxVoices; ++i) {
            const Voice& v = voices_[i];
            const Voice& best = voices_[victim];
            if (v.priority < best.priority || (v.priority == best.priority && v.startOrder < best.startOrder)) victim = i;
        }
        if (voices_[victim].priority > p.priority) return {};  // everything playing matters more
        slot = victim;
    }

    Voice& v = voices_[slot];
    u32 generation = (v.generation + 1) & 0xFFFFFFu;
    if (generation == 0) generation = 1;
    v = Voice{};
    v.generation = generation;
    v.active = true;
    v.startOrder = nextOrder_++;
    v.clip = clip;
    v.volume = std::max(p.volume, 0.0f);
    v.pan = clamp(p.pan, -1.0f, 1.0f);
    v.pitch = clamp(p.pitch, 0.01f, 16.0f);
    v.loop = p.loop;
    v.bus = p.bus < AudioBus::Count ? p.bus : AudioBus::Sfx;
    v.priority = p.priority;
    return makeId(slot, generation);
}

void Mixer::stop(VoiceId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (Voice* v = find(id)) {
        v->active = false;
        v->clip.reset();
    }
}

void Mixer::stopAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (Voice& v : voices_) {
        v.active = false;
        v.clip.reset();
    }
}

bool Mixer::isPlaying(VoiceId id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return find(id) != nullptr;
}

u32 Mixer::activeVoices() const {
    std::lock_guard<std::mutex> lock(mutex_);
    u32 n = 0;
    for (const Voice& v : voices_) n += v.active ? 1u : 0u;
    return n;
}

void Mixer::setVolume(VoiceId id, f32 volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (Voice* v = find(id)) v->volume = std::max(volume, 0.0f);
}

void Mixer::setPan(VoiceId id, f32 pan) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (Voice* v = find(id)) v->pan = clamp(pan, -1.0f, 1.0f);
}

void Mixer::setPitch(VoiceId id, f32 pitch) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (Voice* v = find(id)) v->pitch = clamp(pitch, 0.01f, 16.0f);
}

void Mixer::setBusVolume(AudioBus bus, f32 volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (bus < AudioBus::Count) busVolume_[static_cast<usize>(bus)] = std::max(volume, 0.0f);
}

f32 Mixer::busVolume(AudioBus bus) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return bus < AudioBus::Count ? busVolume_[static_cast<usize>(bus)] : 0.0f;
}

void Mixer::setMasterVolume(f32 volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    masterVolume_ = std::max(volume, 0.0f);
}

f32 Mixer::masterVolume() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return masterVolume_;
}

void Mixer::setPaused(bool paused) {
    std::lock_guard<std::mutex> lock(mutex_);
    paused_ = paused;
}

bool Mixer::paused() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return paused_;
}

// ------------------------------------------------------------------ mixing

void Mixer::gains(const Voice& v, f32& left, f32& right) const {
    const f32 base = v.volume * busVolume_[static_cast<usize>(v.bus)];
    left = base * clamp(1.0f - v.pan, 0.0f, 1.0f);
    right = base * clamp(1.0f + v.pan, 0.0f, 1.0f);
}

void Mixer::mixVoice(Voice& v, f32* out, u32 frames) {
    const AudioClip& clip = *v.clip;
    const u32 length = clip.frames();
    const bool stereo = clip.channels == 2;
    const i16* s = clip.samples.data();
    const f64 step = static_cast<f64>(v.pitch) * static_cast<f64>(clip.sampleRate) / static_cast<f64>(sampleRate_);

    f32 targetLeft;
    f32 targetRight;
    gains(v, targetLeft, targetRight);
    if (v.fresh) {  // a new sound starts at its full level so that its attack is not softened
        v.gainLeft = targetLeft;
        v.gainRight = targetRight;
        v.fresh = false;
    }
    const f32 invFrames = 1.0f / static_cast<f32>(frames);
    const f32 stepLeft = (targetLeft - v.gainLeft) * invFrames;  // gain changes are ramped over the buffer
    const f32 stepRight = (targetRight - v.gainRight) * invFrames;
    f32 gainLeft = v.gainLeft;
    f32 gainRight = v.gainRight;
    f64 pos = v.position;
    constexpr f32 kScale = 1.0f / 32768.0f;

    for (u32 f = 0; f < frames; ++f) {
        if (pos >= static_cast<f64>(length)) {
            if (!v.loop) {
                v.active = false;
                break;
            }
            pos = std::fmod(pos, static_cast<f64>(length));
        }
        const u32 i0 = static_cast<u32>(pos);
        const f32 frac = static_cast<f32>(pos - static_cast<f64>(i0));
        u32 i1 = i0 + 1;
        if (i1 >= length) i1 = v.loop ? 0 : i0;  // a one-shot holds its last sample

        f32 l;
        f32 r;
        if (stereo) {
            const f32 l0 = s[2 * i0];
            const f32 r0 = s[2 * i0 + 1];
            l = l0 + (static_cast<f32>(s[2 * i1]) - l0) * frac;
            r = r0 + (static_cast<f32>(s[2 * i1 + 1]) - r0) * frac;
        } else {
            const f32 m0 = s[i0];
            l = r = m0 + (static_cast<f32>(s[i1]) - m0) * frac;
        }
        out[2 * f] += l * kScale * gainLeft;
        out[2 * f + 1] += r * kScale * gainRight;
        gainLeft += stepLeft;
        gainRight += stepRight;
        pos += step;
    }

    if (v.active) {
        v.position = pos;
        v.gainLeft = targetLeft;
        v.gainRight = targetRight;
    } else {
        v.clip.reset();
    }
}

void Mixer::render(f32* out, u32 frames) {
    std::fill(out, out + static_cast<usize>(frames) * 2, 0.0f);
    if (frames == 0) return;

    std::lock_guard<std::mutex> lock(mutex_);
    if (paused_) return;
    for (Voice& v : voices_) {
        if (v.active) mixVoice(v, out, frames);
    }
    const f32 master = masterVolume_;
    for (usize i = 0; i < static_cast<usize>(frames) * 2; ++i) out[i] = clamp(out[i] * master, -1.0f, 1.0f);
}

}  // namespace vayu
