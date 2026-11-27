#pragma once
// CPU-side images and the PNG codec.
#include "vayu/core/Types.h"

#include <string>
#include <vector>

namespace vayu {

/// 8-bit RGBA image, tightly packed, top row first.
struct Image {
    u32 width = 0;
    u32 height = 0;
    std::vector<u8> rgba;

    bool empty() const { return width == 0 || height == 0; }
};

/// Decodes a non-interlaced PNG of any colour type / bit depth into RGBA8 (tRNS is honoured).
/// On failure returns false and, if `error` is non-null, stores a short reason.
bool decodePNG(const u8* data, usize size, Image& out, std::string* error = nullptr);

/// Encodes RGBA8 as a PNG using uncompressed (stored) deflate blocks: large files, but trivial
/// and fully portable. Used for screenshots and tests.
bool encodePNG(const Image& image, std::vector<u8>& out);

}  // namespace vayu
