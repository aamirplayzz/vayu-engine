#pragma once
// Checksums and a from-scratch DEFLATE (RFC 1951) / zlib (RFC 1950) implementation, used by the
// PNG decoder. No third-party code is involved.
#include "vayu/core/Types.h"

#include <vector>

namespace vayu {

/// CRC-32 (IEEE 802.3, as used by PNG and zip). Chain calls by passing the previous result as `seed`.
u32 crc32(const void* data, usize size, u32 seed = 0);

/// Adler-32 (zlib). Chain calls by passing the previous result as `seed`.
u32 adler32(const void* data, usize size, u32 seed = 1);

/// Decompresses a raw DEFLATE stream. Returns false for malformed input or when the result would
/// exceed `maxOutput` bytes (protection against decompression bombs).
bool inflate(const u8* data, usize size, std::vector<u8>& out, usize maxOutput);

/// Decompresses a zlib stream and verifies its Adler-32 checksum.
bool zlibDecompress(const u8* data, usize size, std::vector<u8>& out, usize maxOutput);

/// Wraps data in a valid zlib stream made of stored (uncompressed) blocks.
std::vector<u8> zlibStore(const u8* data, usize size);

}  // namespace vayu
