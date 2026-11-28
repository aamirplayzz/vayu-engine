#pragma once
// Audio output through AAudio (Android 8.0 / API level 26 and newer). Only built for Android.
//
// The OS calls back from its own audio thread, so the render function must be real-time safe (the
// Mixer is). If the output goes away - headphones unplugged, the audio server restarts - the stream
// reports an error; update() (called once per frame by AudioEngine) then opens a new stream.
#include "vayu/audio/AudioDevice.h"

#include <aaudio/AAudio.h>

#include <atomic>

namespace vayu {

class AAudioDevice final : public AudioDevice {
public:
    AAudioDevice() = default;
    ~AAudioDevice() override;
    AAudioDevice(const AAudioDevice&) = delete;
    AAudioDevice& operator=(const AAudioDevice&) = delete;

    const char* name() const override { return "AAudio"; }
    bool start(RenderFunction render) override;
    void stop() override;
    u32 sampleRate() const override { return sampleRate_; }
    void update() override;

private:
    bool openStream(u32 requestedRate);
    static aaudio_data_callback_result_t onData(AAudioStream* stream, void* userData, void* audioData, int32_t numFrames);
    static void onError(AAudioStream* stream, void* userData, aaudio_result_t error);

    AAudioStream* stream_ = nullptr;
    RenderFunction render_;
    u32 sampleRate_ = 48000;
    std::atomic<bool> needsRestart_{false};
    int framesUntilRetry_ = 0;
};

}  // namespace vayu
