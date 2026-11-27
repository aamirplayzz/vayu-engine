#pragma once
// High level audio: owns a Mixer, connects it to an AudioDevice and adds music crossfades.
//
//   AudioEngine audio;
//   audio.init(&device);                      // nullptr = silent, drive Mixer::render() by hand
//   PlayParams shot; shot.volume = 0.8f; audio.play(clip, shot);
//   audio.playMusic(song, 0.6f, 2.0f);        // fades in over 2 s, replacing any current music
//   audio.update(dt);                         // once per frame, advances the fades
//   audio.pause(); / audio.resume();          // when the app goes to the background / returns
#include "vayu/audio/AudioDevice.h"
#include "vayu/audio/Mixer.h"

#include <vector>

namespace vayu {

class AudioEngine {
public:
    AudioEngine() = default;
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    /// `device` must outlive the engine. Returns false when the device could not be started; the
    /// engine then stays usable but silent.
    bool init(AudioDevice* device);
    void shutdown();
    bool deviceRunning() const { return running_; }

    Mixer& mixer() { return mixer_; }
    VoiceId play(const AudioClipPtr& clip, const PlayParams& params = {}) { return mixer_.play(clip, params); }

    /// Starts a looping track on the Music bus. A track that is already playing fades out over the
    /// same time, so the two cross-fade.
    void playMusic(const AudioClipPtr& clip, f32 volume = 1.0f, f32 fadeSeconds = 1.0f);
    void stopMusic(f32 fadeSeconds = 1.0f);
    VoiceId currentMusic() const { return music_; }

    /// Advances fades. Call once per frame.
    void update(f32 deltaSeconds);

    /// Stops the device and silences the mixer (sounds keep their position); resume() undoes it.
    void pause();
    void resume();

private:
    struct Fade {
        VoiceId voice;
        f32 from = 0.0f;
        f32 to = 0.0f;
        f32 duration = 1.0f;
        f32 elapsed = 0.0f;
        f32 value = 0.0f;  // last volume applied
        bool stopWhenDone = false;
    };

    void startFade(VoiceId voice, f32 from, f32 to, f32 seconds, bool stopWhenDone);
    f32 fadeValue(VoiceId voice, f32 fallback) const;

    Mixer mixer_;
    AudioDevice* device_ = nullptr;
    bool running_ = false;
    VoiceId music_;
    std::vector<Fade> fades_;
};

}  // namespace vayu
