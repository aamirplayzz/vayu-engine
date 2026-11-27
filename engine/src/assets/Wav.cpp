#include "vayu/assets/Wav.h"

#include "vayu/math/Math.h"

#include <cstring>

namespace vayu {
namespace {

u16 readLE16(const u8* p) { return static_cast<u16>(p[0] | (p[1] << 8)); }
u32 readLE32(const u8* p) {
    return static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8) | (static_cast<u32>(p[2]) << 16) |
           (static_cast<u32>(p[3]) << 24);
}

void writeLE16(std::vector<u8>& out, u16 v) {
    out.push_back(static_cast<u8>(v & 0xFFu));
    out.push_back(static_cast<u8>(v >> 8));
}
void writeLE32(std::vector<u8>& out, u32 v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>((v >> (8 * i)) & 0xFFu));
}

constexpr u16 kFormatPcm = 1;
constexpr u16 kFormatFloat = 3;
constexpr u16 kFormatExtensible = 0xFFFE;

}  // namespace

bool decodeWav(const u8* data, usize size, AudioClip& out, std::string* error) {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };
    if (size < 12 || std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "WAVE", 4) != 0) {
        return fail("not a WAV file");
    }

    u16 format = 0, channels = 0, bits = 0;
    u32 rate = 0;
    bool haveFormat = false;
    const u8* pcm = nullptr;
    usize pcmBytes = 0;

    usize pos = 12;
    while (pos + 8 <= size) {
        const u8* id = data + pos;
        usize length = readLE32(data + pos + 4);
        const u8* body = data + pos + 8;
        const usize available = size - pos - 8;
        if (length > available) length = available;  // tolerate bogus sizes from streaming writers

        if (std::memcmp(id, "fmt ", 4) == 0) {
            if (length < 16) return fail("bad fmt chunk");
            format = readLE16(body);
            channels = readLE16(body + 2);
            rate = readLE32(body + 4);
            bits = readLE16(body + 14);
            if (format == kFormatExtensible && length >= 26) format = readLE16(body + 24);  // sub-format GUID
            haveFormat = true;
        } else if (std::memcmp(id, "data", 4) == 0) {
            pcm = body;
            pcmBytes = length;
            break;
        }
        pos += 8 + length + (length & 1u);  // chunks are padded to an even size
    }
    if (!haveFormat) return fail("missing fmt chunk");
    if (!pcm) return fail("missing data chunk");
    if (channels < 1 || channels > 2) return fail("only mono and stereo are supported");
    if (rate < 4000 || rate > 384000) return fail("unsupported sample rate");

    const bool isPcm = format == kFormatPcm && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
    const bool isFloat = format == kFormatFloat && bits == 32;
    if (!isPcm && !isFloat) return fail("unsupported sample format");

    const usize bytesPerSample = bits / 8u;
    const usize sampleCount = (pcmBytes / (bytesPerSample * channels)) * channels;

    out.sampleRate = rate;
    out.channels = channels;
    out.samples.resize(sampleCount);
    for (usize i = 0; i < sampleCount; ++i) {
        const u8* s = pcm + i * bytesPerSample;
        i16 value = 0;
        if (isFloat) {
            u32 raw = readLE32(s);
            f32 f;
            std::memcpy(&f, &raw, sizeof f);
            value = static_cast<i16>(std::lround(clamp(f, -1.0f, 1.0f) * 32767.0f));
        } else if (bits == 8) {
            value = static_cast<i16>((static_cast<int>(s[0]) - 128) * 256);  // 8-bit WAV is unsigned
        } else if (bits == 16) {
            value = static_cast<i16>(readLE16(s));
        } else if (bits == 24) {
            value = static_cast<i16>(readLE16(s + 1));  // keep the top 16 bits
        } else {
            value = static_cast<i16>(readLE16(s + 2));
        }
        out.samples[i] = value;
    }
    return true;
}

std::vector<u8> encodeWav(const AudioClip& clip) {
    const u32 dataBytes = static_cast<u32>(clip.samples.size() * sizeof(i16));
    std::vector<u8> out;
    out.reserve(44 + dataBytes);
    out.insert(out.end(), {'R', 'I', 'F', 'F'});
    writeLE32(out, 36 + dataBytes);
    out.insert(out.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    writeLE32(out, 16);
    writeLE16(out, kFormatPcm);
    writeLE16(out, static_cast<u16>(clip.channels));
    writeLE32(out, clip.sampleRate);
    writeLE32(out, clip.sampleRate * clip.channels * 2);
    writeLE16(out, static_cast<u16>(clip.channels * 2));
    writeLE16(out, 16);
    out.insert(out.end(), {'d', 'a', 't', 'a'});
    writeLE32(out, dataBytes);
    for (const i16 s : clip.samples) writeLE16(out, static_cast<u16>(s));
    return out;
}

}  // namespace vayu
