#include "vayu/assets/Image.h"

#include "vayu/core/Compression.h"

#include <cstdlib>
#include <cstring>

namespace vayu {
namespace {

u32 readBE32(const u8* p) {
    return (static_cast<u32>(p[0]) << 24) | (static_cast<u32>(p[1]) << 16) | (static_cast<u32>(p[2]) << 8) | p[3];
}

void writeBE32(std::vector<u8>& out, u32 v) {
    out.push_back(static_cast<u8>(v >> 24));
    out.push_back(static_cast<u8>(v >> 16));
    out.push_back(static_cast<u8>(v >> 8));
    out.push_back(static_cast<u8>(v));
}

bool isChunk(const u8* type, const char* name) { return std::memcmp(type, name, 4) == 0; }

/// Raw sample `index` (x * channels + channel) of a scanline for any PNG bit depth.
u32 sampleAt(const u8* row, u32 depth, u32 index) {
    switch (depth) {
        case 8: return row[index];
        case 16: return (static_cast<u32>(row[index * 2]) << 8) | row[index * 2 + 1];
        default: {
            const u32 bitPos = index * depth;
            const u32 shift = 8 - depth - (bitPos & 7u);
            return (static_cast<u32>(row[bitPos >> 3]) >> shift) & ((1u << depth) - 1u);
        }
    }
}

u8 scaleTo8(u32 value, u32 depth) {
    if (depth == 8) return static_cast<u8>(value);
    if (depth == 16) return static_cast<u8>(value >> 8);
    return static_cast<u8>(value * 255u / ((1u << depth) - 1u));
}

u32 channelsFor(u8 colorType) {
    switch (colorType) {
        case 0: return 1;
        case 2: return 3;
        case 3: return 1;
        case 4: return 2;
        default: return 4;  // 6
    }
}

bool validDepth(u8 colorType, u8 depth) {
    switch (colorType) {
        case 0: return depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16;
        case 2: return depth == 8 || depth == 16;
        case 3: return depth == 1 || depth == 2 || depth == 4 || depth == 8;
        case 4: return depth == 8 || depth == 16;
        case 6: return depth == 8 || depth == 16;
        default: return false;
    }
}

void unfilterRow(u8 filter, u8* cur, const u8* prev, usize rowBytes, usize bpp) {
    for (usize i = 0; i < rowBytes; ++i) {
        const int a = i >= bpp ? cur[i - bpp] : 0;
        const int b = prev[i];
        const int c = i >= bpp ? prev[i - bpp] : 0;
        int predictor = 0;
        switch (filter) {
            case 1: predictor = a; break;
            case 2: predictor = b; break;
            case 3: predictor = (a + b) / 2; break;
            case 4: {
                const int p = a + b - c;
                const int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                predictor = (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
                break;
            }
            default: break;
        }
        cur[i] = static_cast<u8>(cur[i] + predictor);
    }
}

}  // namespace

bool decodePNG(const u8* data, usize size, Image& out, std::string* error) {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };

    static const u8 kSignature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (size < 8 || std::memcmp(data, kSignature, 8) != 0) return fail("not a PNG file");

    u32 width = 0, height = 0;
    u8 depth = 0, colorType = 0;
    bool haveHeader = false, haveEnd = false;
    std::vector<u8> palette, transparency, compressed;

    usize pos = 8;
    while (pos + 12 <= size && !haveEnd) {
        const u32 length = readBE32(data + pos);
        const u8* type = data + pos + 4;
        const u8* body = data + pos + 8;
        if (length > size - pos - 12) return fail("truncated chunk");
        if (crc32(type, 4 + static_cast<usize>(length)) != readBE32(body + length)) return fail("chunk CRC mismatch");

        if (isChunk(type, "IHDR")) {
            if (length != 13) return fail("bad IHDR");
            width = readBE32(body);
            height = readBE32(body + 4);
            depth = body[8];
            colorType = body[9];
            if (body[10] != 0 || body[11] != 0) return fail("unsupported compression/filter method");
            if (body[12] != 0) return fail("interlaced PNG is not supported");
            if (!validDepth(colorType, depth)) return fail("invalid colour type / bit depth combination");
            if (width == 0 || height == 0 || width > 16384 || height > 16384 ||
                static_cast<u64>(width) * height > (1u << 25)) {
                return fail("unsupported image dimensions");
            }
            haveHeader = true;
        } else if (isChunk(type, "PLTE")) {
            if (length % 3 != 0 || length > 768) return fail("bad PLTE");
            palette.assign(body, body + length);
        } else if (isChunk(type, "tRNS")) {
            transparency.assign(body, body + length);
        } else if (isChunk(type, "IDAT")) {
            if (!haveHeader) return fail("IDAT before IHDR");
            compressed.insert(compressed.end(), body, body + length);
        } else if (isChunk(type, "IEND")) {
            haveEnd = true;
        }
        pos += 12 + static_cast<usize>(length);
    }
    if (!haveHeader || compressed.empty()) return fail("missing image data");
    if (!haveEnd) return fail("truncated file (missing IEND)");
    if (colorType == 3 && palette.empty()) return fail("palette image without PLTE");

    const u32 channels = channelsFor(colorType);
    const usize bitsPerPixel = static_cast<usize>(channels) * depth;
    const usize rowBytes = (static_cast<usize>(width) * bitsPerPixel + 7) / 8;
    const usize bpp = std::max<usize>(1, bitsPerPixel / 8);
    const usize expected = (rowBytes + 1) * height;

    std::vector<u8> raw;
    if (!zlibDecompress(compressed.data(), compressed.size(), raw, expected)) return fail("corrupt image data");
    if (raw.size() != expected) return fail("image data has the wrong size");

    std::vector<u8> zeroRow(rowBytes, 0);
    for (u32 y = 0; y < height; ++y) {
        u8* row = &raw[static_cast<usize>(y) * (rowBytes + 1)];
        const u8* prev = y == 0 ? zeroRow.data() : row - (rowBytes + 1) + 1;
        if (row[0] > 4) return fail("bad scanline filter");
        unfilterRow(row[0], row + 1, prev, rowBytes, bpp);
    }

    // tRNS: palette alpha table, or a single transparent colour key for gray / RGB images.
    const bool hasKey = (colorType == 0 && transparency.size() >= 2) || (colorType == 2 && transparency.size() >= 6);
    u32 key[3] = {0, 0, 0};
    if (hasKey) {
        for (u32 c = 0; c < (colorType == 0 ? 1u : 3u); ++c) {
            key[c] = (static_cast<u32>(transparency[c * 2]) << 8) | transparency[c * 2 + 1];
        }
        if (depth < 16) {
            for (u32& k : key) k &= (1u << depth) - 1u;
        }
    }

    out.width = width;
    out.height = height;
    out.rgba.assign(static_cast<usize>(width) * height * 4, 255);

    for (u32 y = 0; y < height; ++y) {
        const u8* row = &raw[static_cast<usize>(y) * (rowBytes + 1) + 1];
        u8* dst = &out.rgba[static_cast<usize>(y) * width * 4];
        for (u32 x = 0; x < width; ++x, dst += 4) {
            switch (colorType) {
                case 0: {
                    const u32 v = sampleAt(row, depth, x);
                    dst[0] = dst[1] = dst[2] = scaleTo8(v, depth);
                    dst[3] = (hasKey && v == key[0]) ? 0 : 255;
                    break;
                }
                case 2: {
                    const u32 r = sampleAt(row, depth, x * 3), g = sampleAt(row, depth, x * 3 + 1),
                              b = sampleAt(row, depth, x * 3 + 2);
                    dst[0] = scaleTo8(r, depth);
                    dst[1] = scaleTo8(g, depth);
                    dst[2] = scaleTo8(b, depth);
                    dst[3] = (hasKey && r == key[0] && g == key[1] && b == key[2]) ? 0 : 255;
                    break;
                }
                case 3: {
                    const u32 index = sampleAt(row, depth, x);
                    if (index * 3 + 2 >= palette.size()) return fail("palette index out of range");
                    dst[0] = palette[index * 3];
                    dst[1] = palette[index * 3 + 1];
                    dst[2] = palette[index * 3 + 2];
                    dst[3] = index < transparency.size() ? transparency[index] : 255;
                    break;
                }
                case 4: {
                    dst[0] = dst[1] = dst[2] = scaleTo8(sampleAt(row, depth, x * 2), depth);
                    dst[3] = scaleTo8(sampleAt(row, depth, x * 2 + 1), depth);
                    break;
                }
                default: {  // 6
                    dst[0] = scaleTo8(sampleAt(row, depth, x * 4), depth);
                    dst[1] = scaleTo8(sampleAt(row, depth, x * 4 + 1), depth);
                    dst[2] = scaleTo8(sampleAt(row, depth, x * 4 + 2), depth);
                    dst[3] = scaleTo8(sampleAt(row, depth, x * 4 + 3), depth);
                    break;
                }
            }
        }
    }
    return true;
}

bool encodePNG(const Image& image, std::vector<u8>& out) {
    if (image.empty() || image.rgba.size() != static_cast<usize>(image.width) * image.height * 4) return false;

    auto writeChunk = [&out](const char* type, const std::vector<u8>& body) {
        writeBE32(out, static_cast<u32>(body.size()));
        const usize start = out.size();
        out.insert(out.end(), type, type + 4);
        out.insert(out.end(), body.begin(), body.end());
        writeBE32(out, crc32(out.data() + start, out.size() - start));
    };

    out.clear();
    static const u8 kSignature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    out.insert(out.end(), kSignature, kSignature + 8);

    std::vector<u8> header;
    writeBE32(header, image.width);
    writeBE32(header, image.height);
    header.insert(header.end(), {8, 6, 0, 0, 0});  // 8-bit RGBA, deflate, adaptive filtering, no interlace
    writeChunk("IHDR", header);

    const usize rowBytes = static_cast<usize>(image.width) * 4;
    std::vector<u8> scanlines;
    scanlines.reserve((rowBytes + 1) * image.height);
    for (u32 y = 0; y < image.height; ++y) {
        scanlines.push_back(0);  // filter type "none"
        scanlines.insert(scanlines.end(), image.rgba.begin() + static_cast<std::ptrdiff_t>(y * rowBytes),
                         image.rgba.begin() + static_cast<std::ptrdiff_t>((y + 1) * rowBytes));
    }
    writeChunk("IDAT", zlibStore(scanlines.data(), scanlines.size()));
    writeChunk("IEND", {});
    return true;
}

}  // namespace vayu
