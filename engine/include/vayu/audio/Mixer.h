#pragma once
// Software mixer: plays many AudioClips at once with volume, pan, pitch, looping, buses and priorities.
//
// Threading: every public method may be called from any thread. A single mutex guards the voice
// table; critical sections are tiny and allocation free (voices live in a fixed array), so the audio
// thread is never held up for long. A clip whose last reference is dropped by the mixer is freed on
// the audio thread: keep your own reference to clips you play to avoid that.
#include "vayu/audio/AudioClip.h"

#include <array>
#include <mutex>

namespace vayu {

enum class AudioBus : u8 { Sfx, Music, Ui, Count };

/// Handle to a playing sound. Becomes invalid by itself when the sound ends or is stopped.
struct VoiceId {
    u32 value = 0;
    constexpr bool valid() const { return value != 0; }
    friend constexpr bool operator==(VoiceId a, VoiceId b) { return a.value == b.value; }
    friend constexpr bool operator!=(VoiceId a, VoiceId b) { return a.value != b.value; }
};

struct PlayParams {
    f32 volume = 1.0f;
    f32 pan = 0.0f;    // -1 = left, 0 = centre, +1 = right (a balance: the centre keeps full level)
    f32 pitch = 1.0f;  // playback speed, 2 = one octave up
    bool loop = false;
    AudioBus bus = AudioBus::Sfx;
    /// When every voice is busy the lowest priority (then the oldest) sound is replaced, unless the
    /// new sound has a lower priority than all of them, in which case it is dropped.
    i32 priority = 0;
};

class Mixer {
public:
    static constexpr u32 kMaxVoices = 64;

    explicit Mixer(u32 sampleRate = 48000);

    void setSampleRate(u32 sampleRate);
    u32 sampleRate() const;

    /// Returns an invalid id when the clip is empty or the sound was dropped for lack of voices.
    VoiceId play(const AudioClipPtr& clip, const PlayParams& params = {});
    void stop(VoiceId id);
    void stopAll();
    bool isPlaying(VoiceId id) const;
    u32 activeVoices() const;

    void setVolume(VoiceId id, f32 volume);
    void setPan(VoiceId id, f32 pan);
    void setPitch(VoiceId id, f32 pitch);

    void setBusVolume(AudioBus bus, f32 volume);
    f32 busVolume(AudioBus bus) const;
    void setMasterVolume(f32 volume);
    f32 masterVolume() const;

    /// While paused the mixer outputs silence and sounds keep their position.
    void setPaused(bool paused);
    bool paused() const;

    /// Mixes `frames` stereo frames into `out` (interleaved, overwritten). Called by the device.
    void render(f32* out, u32 frames);

private:
    struct Voice {
        bool active = false;
        u32 generation = 0;
        u64 startOrder = 0;
        AudioClipPtr clip;
        f64 position = 0.0;  // in source frames
        f32 volume = 1.0f;
        f32 pan = 0.0f;
        f32 pitch = 1.0f;
        bool loop = false;
        AudioBus bus = AudioBus::Sfx;
        i32 priority = 0;
        f32 gainLeft = 0.0f;   // gains reached at the end of the previous buffer
        f32 gainRight = 0.0f;
        bool fresh = true;     // first buffer: start at full gain instead of ramping up from silence
    };

    static VoiceId makeId(u32 slot, u32 generation) { return VoiceId{(generation << 8) | (slot + 1)}; }
    Voice* find(VoiceId id);
    const Voice* find(VoiceId id) const;
    void gains(const Voice& voice, f32& left, f32& right) const;
    void mixVoice(Voice& voice, f32* out, u32 frames);

    mutable std::mutex mutex_;
    std::array<Voice, kMaxVoices> voices_{};
    std::array<f32, static_cast<usize>(AudioBus::Count)> busVolume_{};
    f32 masterVolume_ = 1.0f;
    u32 sampleRate_;
    u64 nextOrder_ = 1;
    bool paused_ = false;
};

}  // namespace vayu
