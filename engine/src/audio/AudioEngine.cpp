#include "vayu/audio/AudioEngine.h"

#include "vayu/core/Log.h"
#include "vayu/math/Math.h"

#include <algorithm>

namespace vayu {

AudioEngine::~AudioEngine() { shutdown(); }

bool AudioEngine::init(AudioDevice* device) {
    shutdown();
    device_ = device;
    if (!device_) return true;  // silent mode

    running_ = device_->start([this](f32* out, u32 frames) { mixer_.render(out, frames); });
    if (!running_) {
        VAYU_LOGE("audio", "audio device '%s' could not be started: running without sound", device_->name());
        return false;
    }
    mixer_.setSampleRate(device_->sampleRate());
    VAYU_LOGI("audio", "audio device '%s' at %u Hz", device_->name(), device_->sampleRate());
    return true;
}

void AudioEngine::shutdown() {
    if (device_ && running_) device_->stop();  // the device thread must be gone before the mixer is
    running_ = false;
    device_ = nullptr;
    mixer_.stopAll();
    fades_.clear();
    music_ = {};
}

void AudioEngine::pause() {
    mixer_.setPaused(true);
    if (device_ && running_) {
        device_->stop();
        running_ = false;
    }
}

void AudioEngine::resume() {
    if (device_ && !running_) {
        running_ = device_->start([this](f32* out, u32 frames) { mixer_.render(out, frames); });
        if (running_) mixer_.setSampleRate(device_->sampleRate());
    }
    mixer_.setPaused(false);
}

// ------------------------------------------------------------------ music

f32 AudioEngine::fadeValue(VoiceId voice, f32 fallback) const {
    for (const Fade& f : fades_) {
        if (f.voice == voice) return f.value;
    }
    return fallback;
}

void AudioEngine::startFade(VoiceId voice, f32 from, f32 to, f32 seconds, bool stopWhenDone) {
    fades_.erase(std::remove_if(fades_.begin(), fades_.end(), [&](const Fade& f) { return f.voice == voice; }),
                 fades_.end());
    if (seconds <= 0.0f) {
        if (stopWhenDone) {
            mixer_.stop(voice);
        } else {
            mixer_.setVolume(voice, to);
        }
        return;
    }
    Fade f;
    f.voice = voice;
    f.from = f.value = from;
    f.to = to;
    f.duration = seconds;
    f.stopWhenDone = stopWhenDone;
    fades_.push_back(f);
}

void AudioEngine::playMusic(const AudioClipPtr& clip, f32 volume, f32 fadeSeconds) {
    if (music_.valid()) {
        const f32 current = fadeValue(music_, volume);
        startFade(music_, current, 0.0f, fadeSeconds, true);
        music_ = {};
    }
    PlayParams params;
    params.loop = true;
    params.bus = AudioBus::Music;
    params.volume = fadeSeconds > 0.0f ? 0.0f : volume;
    music_ = mixer_.play(clip, params);
    if (music_.valid() && fadeSeconds > 0.0f) startFade(music_, 0.0f, volume, fadeSeconds, false);
}

void AudioEngine::stopMusic(f32 fadeSeconds) {
    if (!music_.valid()) return;
    startFade(music_, fadeValue(music_, 1.0f), 0.0f, fadeSeconds, true);
    music_ = {};
}

void AudioEngine::update(f32 dt) {
    if (device_ && running_) device_->update();
    for (usize i = 0; i < fades_.size();) {
        Fade& f = fades_[i];
        f.elapsed += dt;
        const f32 t = clamp(f.elapsed / f.duration, 0.0f, 1.0f);
        f.value = f.from + (f.to - f.from) * t;
        const bool alive = mixer_.isPlaying(f.voice);
        if (alive) mixer_.setVolume(f.voice, f.value);
        if (!alive || t >= 1.0f) {
            if (alive && f.stopWhenDone) mixer_.stop(f.voice);
            fades_.erase(fades_.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

}  // namespace vayu
