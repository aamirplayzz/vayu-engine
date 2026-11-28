#pragma once
// Abstraction of the platform's audio output. The device owns an audio thread (or a callback from
// the OS) and asks for interleaved stereo float samples through the render function.
#include "vayu/core/Types.h"

#include <functional>
#include <vector>

namespace vayu {

class AudioDevice {
public:
    /// Fills `frames` stereo frames (2 floats each, left first) with samples in [-1, 1].
    /// Called from the audio thread: keep it short and never block.
    using RenderFunction = std::function<void(f32* interleavedStereo, u32 frames)>;

    virtual ~AudioDevice() = default;
    virtual const char* name() const = 0;
    /// Starts calling `render`. Returns false when the device could not be opened.
    virtual bool start(RenderFunction render) = 0;
    virtual void stop() = 0;
    /// Output sample rate in Hz. Valid after a successful start().
    virtual u32 sampleRate() const = 0;
    /// Called once per frame from the game thread while the device is running. A device that lost its
    /// output (headphones unplugged, audio server restarted) reopens it here.
    virtual void update() {}
};

/// A silent device with no thread. Tests and headless runs drive it by hand with pump().
class NullAudioDevice final : public AudioDevice {
public:
    explicit NullAudioDevice(u32 sampleRate = 48000) : sampleRate_(sampleRate) {}

    const char* name() const override { return "null"; }
    bool start(RenderFunction render) override {
        render_ = std::move(render);
        running_ = true;
        return true;
    }
    void stop() override { running_ = false; }
    u32 sampleRate() const override { return sampleRate_; }

    bool running() const { return running_; }

    /// Renders `frames` frames as if the hardware had asked for them and returns the samples.
    const std::vector<f32>& pump(u32 frames) {
        output_.assign(static_cast<usize>(frames) * 2, 0.0f);
        if (running_ && render_) render_(output_.data(), frames);
        return output_;
    }

private:
    u32 sampleRate_;
    RenderFunction render_;
    bool running_ = false;
    std::vector<f32> output_;
};

}  // namespace vayu
