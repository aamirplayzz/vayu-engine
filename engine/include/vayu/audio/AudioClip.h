#pragma once
#include "vayu/core/Types.h"

#include <memory>
#include <vector>

namespace vayu {

/// Decoded PCM audio: interleaved signed 16-bit samples, mono or stereo.
struct AudioClip {
    u32 sampleRate = 0;
    u32 channels = 0;
    std::vector<i16> samples;  // frames * channels

    usize frames() const { return channels ? samples.size() / channels : 0; }
    f32 duration() const {
        return sampleRate ? static_cast<f32>(frames()) / static_cast<f32>(sampleRate) : 0.0f;
    }
};

using AudioClipPtr = std::shared_ptr<AudioClip>;

}  // namespace vayu
