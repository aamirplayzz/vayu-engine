#include "vayu/core/Compression.h"

#include <algorithm>
#include <array>

namespace vayu {
namespace {

std::array<u32, 256> makeCrcTable() {
    std::array<u32, 256> table{};
    for (u32 n = 0; n < 256; ++n) {
        u32 c = n;
        for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        table[n] = c;
    }
    return table;
}

constexpr int kMaxBits = 15;
constexpr int kMaxLiteralCodes = 286;
constexpr int kMaxDistanceCodes = 30;
constexpr int kFixedLiteralCodes = 288;

/// Canonical Huffman code described by the number of codes per length and the symbols in code order.
struct Huffman {
    i16 count[kMaxBits + 1];
    i16 symbol[kFixedLiteralCodes];
};

/// Builds the decoding tables. Returns 0 for a complete code, >0 for an incomplete one and <0 for
/// an over-subscribed (invalid) one.
int construct(Huffman& h, const i16* length, int n) {
    for (int len = 0; len <= kMaxBits; ++len) h.count[len] = 0;
    for (int s = 0; s < n; ++s) ++h.count[length[s]];
    if (h.count[0] == n) return 0;  // no codes at all; decode() will fail on use

    int left = 1;
    for (int len = 1; len <= kMaxBits; ++len) {
        left <<= 1;
        left -= h.count[len];
        if (left < 0) return left;
    }
    i16 offsets[kMaxBits + 1];
    offsets[1] = 0;
    for (int len = 1; len < kMaxBits; ++len) offsets[len + 1] = static_cast<i16>(offsets[len] + h.count[len]);
    for (int s = 0; s < n; ++s) {
        if (length[s] != 0) h.symbol[offsets[length[s]]++] = static_cast<i16>(s);
    }
    return left;
}

class Inflater {
public:
    Inflater(const u8* data, usize size, std::vector<u8>& out, usize maxOutput)
        : data_(data), size_(size), out_(out), maxOutput_(maxOutput) {}

    bool run() {
        bool last = false;
        do {
            last = bits(1) != 0;
            const int type = bits(2);
            if (eof_) return false;
            bool ok = false;
            switch (type) {
                case 0: ok = storedBlock(); break;
                case 1: ok = fixedBlock(); break;
                case 2: ok = dynamicBlock(); break;
                default: ok = false; break;
            }
            if (!ok || eof_) return false;
        } while (!last);
        return true;
    }

private:
    int bits(int need) {
        u32 value = bitBuffer_;
        while (bitCount_ < need) {
            if (pos_ >= size_) {
                eof_ = true;
                return 0;
            }
            value |= static_cast<u32>(data_[pos_++]) << bitCount_;
            bitCount_ += 8;
        }
        bitBuffer_ = value >> need;
        bitCount_ -= need;
        return static_cast<int>(value & ((1u << need) - 1u));
    }

    /// Returns the next symbol or -1 on invalid data / end of input.
    int decode(const Huffman& h) {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            code |= bits(1);
            if (eof_) return -1;
            const int count = h.count[len];
            if (code - count < first) return h.symbol[index + (code - first)];
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        return -1;
    }

    bool emit(u8 byte) {
        if (out_.size() >= maxOutput_) return false;
        out_.push_back(byte);
        return true;
    }

    bool storedBlock() {
        bitBuffer_ = 0;  // discard the rest of the current byte
        bitCount_ = 0;
        if (pos_ + 4 > size_) return false;
        const u32 len = data_[pos_] | (static_cast<u32>(data_[pos_ + 1]) << 8);
        const u32 nlen = data_[pos_ + 2] | (static_cast<u32>(data_[pos_ + 3]) << 8);
        pos_ += 4;
        if ((len ^ 0xFFFFu) != nlen) return false;
        if (pos_ + len > size_) return false;
        if (out_.size() + len > maxOutput_) return false;
        out_.insert(out_.end(), data_ + pos_, data_ + pos_ + len);
        pos_ += len;
        return true;
    }

    bool codes(const Huffman& literals, const Huffman& distances) {
        static const i16 kLengthBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                            31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const i16 kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const i16 kDistBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                          193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        static const i16 kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

        for (;;) {
            int symbol = decode(literals);
            if (symbol < 0) return false;
            if (symbol < 256) {
                if (!emit(static_cast<u8>(symbol))) return false;
            } else if (symbol == 256) {
                return true;
            } else {
                symbol -= 257;
                if (symbol >= 29) return false;
                const int length = kLengthBase[symbol] + bits(kLengthExtra[symbol]);
                const int distSymbol = decode(distances);
                if (distSymbol < 0 || distSymbol >= kMaxDistanceCodes) return false;
                const usize distance = static_cast<usize>(kDistBase[distSymbol] + bits(kDistExtra[distSymbol]));
                if (eof_ || distance > out_.size()) return false;
                for (int i = 0; i < length; ++i) {
                    const u8 byte = out_[out_.size() - distance];
                    if (!emit(byte)) return false;
                }
            }
        }
    }

    bool fixedBlock() {
        // Function-local statics are initialised exactly once, even with concurrent first use.
        struct FixedTables {
            Huffman literals;
            Huffman distances;
            FixedTables() {
                i16 lengths[kFixedLiteralCodes];
                int s = 0;
                for (; s < 144; ++s) lengths[s] = 8;
                for (; s < 256; ++s) lengths[s] = 9;
                for (; s < 280; ++s) lengths[s] = 7;
                for (; s < kFixedLiteralCodes; ++s) lengths[s] = 8;
                construct(literals, lengths, kFixedLiteralCodes);
                for (s = 0; s < kMaxDistanceCodes; ++s) lengths[s] = 5;
                construct(distances, lengths, kMaxDistanceCodes);
            }
        };
        static const FixedTables tables;
        return codes(tables.literals, tables.distances);
    }

    bool dynamicBlock() {
        static const u8 kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        const int nlen = bits(5) + 257;
        const int ndist = bits(5) + 1;
        const int ncode = bits(4) + 4;
        if (eof_ || nlen > kMaxLiteralCodes || ndist > kMaxDistanceCodes) return false;

        i16 lengths[kMaxLiteralCodes + kMaxDistanceCodes];
        int index = 0;
        for (; index < ncode; ++index) lengths[kOrder[index]] = static_cast<i16>(bits(3));
        for (; index < 19; ++index) lengths[kOrder[index]] = 0;
        if (eof_) return false;

        Huffman lengthCode;
        if (construct(lengthCode, lengths, 19) != 0) return false;  // must be complete

        index = 0;
        while (index < nlen + ndist) {
            int symbol = decode(lengthCode);
            if (symbol < 0) return false;
            if (symbol < 16) {
                lengths[index++] = static_cast<i16>(symbol);
            } else {
                i16 previous = 0;
                int repeat;
                if (symbol == 16) {
                    if (index == 0) return false;
                    previous = lengths[index - 1];
                    repeat = 3 + bits(2);
                } else if (symbol == 17) {
                    repeat = 3 + bits(3);
                } else {
                    repeat = 11 + bits(7);
                }
                if (eof_ || index + repeat > nlen + ndist) return false;
                while (repeat-- > 0) lengths[index++] = previous;
            }
        }
        if (lengths[256] == 0) return false;  // an end-of-block code is mandatory

        Huffman literals, distances;
        int err = construct(literals, lengths, nlen);
        if (err != 0 && (err < 0 || nlen != literals.count[0] + literals.count[1])) return false;
        err = construct(distances, lengths + nlen, ndist);
        if (err != 0 && (err < 0 || ndist != distances.count[0] + distances.count[1])) return false;
        return codes(literals, distances);
    }

    const u8* data_;
    usize size_;
    std::vector<u8>& out_;
    usize maxOutput_;
    usize pos_ = 0;
    u32 bitBuffer_ = 0;
    int bitCount_ = 0;
    bool eof_ = false;
};

}  // namespace

u32 crc32(const void* data, usize size, u32 seed) {
    static const std::array<u32, 256> table = makeCrcTable();
    const u8* bytes = static_cast<const u8*>(data);
    u32 c = ~seed;
    for (usize i = 0; i < size; ++i) c = table[(c ^ bytes[i]) & 0xFFu] ^ (c >> 8);
    return ~c;
}

u32 adler32(const void* data, usize size, u32 seed) {
    const u8* bytes = static_cast<const u8*>(data);
    u32 a = seed & 0xFFFFu;
    u32 b = seed >> 16;
    while (size > 0) {
        const usize chunk = std::min<usize>(size, 5552);  // largest run before the sums can overflow 32 bits
        for (usize i = 0; i < chunk; ++i) {
            a += bytes[i];
            b += a;
        }
        a %= 65521u;
        b %= 65521u;
        bytes += chunk;
        size -= chunk;
    }
    return (b << 16) | a;
}

bool inflate(const u8* data, usize size, std::vector<u8>& out, usize maxOutput) {
    out.clear();
    Inflater inflater(data, size, out, maxOutput);
    return inflater.run();
}

bool zlibDecompress(const u8* data, usize size, std::vector<u8>& out, usize maxOutput) {
    if (size < 6) return false;
    const u32 cmf = data[0];
    const u32 flg = data[1];
    if ((cmf & 0x0Fu) != 8u || ((cmf << 8) | flg) % 31u != 0u || (flg & 0x20u) != 0u) return false;
    if (!inflate(data + 2, size - 6, out, maxOutput)) return false;
    const u8* tail = data + size - 4;
    const u32 expected = (static_cast<u32>(tail[0]) << 24) | (static_cast<u32>(tail[1]) << 16) |
                         (static_cast<u32>(tail[2]) << 8) | tail[3];
    return adler32(out.data(), out.size()) == expected;
}

std::vector<u8> zlibStore(const u8* data, usize size) {
    std::vector<u8> out;
    out.reserve(size + size / 65535 * 5 + 16);
    out.push_back(0x78);
    out.push_back(0x01);
    usize offset = 0;
    do {
        const usize chunk = std::min<usize>(size - offset, 65535);
        const bool last = offset + chunk >= size;
        out.push_back(last ? 1 : 0);
        out.push_back(static_cast<u8>(chunk & 0xFFu));
        out.push_back(static_cast<u8>(chunk >> 8));
        out.push_back(static_cast<u8>(~chunk & 0xFFu));
        out.push_back(static_cast<u8>((~chunk >> 8) & 0xFFu));
        out.insert(out.end(), data + offset, data + offset + chunk);
        offset += chunk;
    } while (offset < size);
    const u32 sum = adler32(data, size);
    out.push_back(static_cast<u8>(sum >> 24));
    out.push_back(static_cast<u8>(sum >> 16));
    out.push_back(static_cast<u8>(sum >> 8));
    out.push_back(static_cast<u8>(sum));
    return out;
}

}  // namespace vayu
