#pragma once
#include "vayu/audio/AudioClip.h"

#include <string>
#include <vector>

namespace vayu {

/// Decodes RIFF/WAVE: PCM 8/16/24/32-bit and IEEE float 32-bit, mono or stereo, any sample rate.
/// Everything is converted to 16-bit.
bool decodeWav(const u8* data, usize size, AudioClip& out, std::string* error = nullptr);

/// Encodes 16-bit PCM WAV.
std::vector<u8> encodeWav(const AudioClip& clip);

}  // namespace vayu
