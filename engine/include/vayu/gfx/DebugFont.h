#pragma once
// Built-in 3x5 pixel font for on-screen debug text (FPS, scores, labels).
// Supports digits, A-Z (lower case is mapped to upper case) and  . : - / % + , ! ? ( )
#include "vayu/core/Types.h"

namespace vayu::gfx::debugfont {

constexpr u32 kGlyphWidth = 3;
constexpr u32 kGlyphHeight = 5;
constexpr u32 kCellWidth = 4;   // glyph + 1px spacing
constexpr u32 kCellHeight = 6;  // glyph + 1px spacing
constexpr u32 kAtlasColumns = 16;
constexpr u32 kAtlasRows = 4;
constexpr u32 kAtlasWidth = kAtlasColumns * kCellWidth;
constexpr u32 kAtlasHeight = kAtlasRows * kCellHeight;

inline constexpr const char* kCharacters = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.:-/%+,!?()";

constexpr u16 rows(u8 r0, u8 r1, u8 r2, u8 r3, u8 r4) {
    return static_cast<u16>((r0 << 12) | (r1 << 9) | (r2 << 6) | (r3 << 3) | r4);
}

// One entry per character of kCharacters; 3 bits per row, top row first, MSB = left pixel.
inline constexpr u16 kGlyphs[] = {
    rows(0b111, 0b101, 0b101, 0b101, 0b111),  // 0
    rows(0b010, 0b110, 0b010, 0b010, 0b111),  // 1
    rows(0b111, 0b001, 0b111, 0b100, 0b111),  // 2
    rows(0b111, 0b001, 0b111, 0b001, 0b111),  // 3
    rows(0b101, 0b101, 0b111, 0b001, 0b001),  // 4
    rows(0b111, 0b100, 0b111, 0b001, 0b111),  // 5
    rows(0b111, 0b100, 0b111, 0b101, 0b111),  // 6
    rows(0b111, 0b001, 0b001, 0b001, 0b001),  // 7
    rows(0b111, 0b101, 0b111, 0b101, 0b111),  // 8
    rows(0b111, 0b101, 0b111, 0b001, 0b111),  // 9
    rows(0b010, 0b101, 0b111, 0b101, 0b101),  // A
    rows(0b110, 0b101, 0b110, 0b101, 0b110),  // B
    rows(0b011, 0b100, 0b100, 0b100, 0b011),  // C
    rows(0b110, 0b101, 0b101, 0b101, 0b110),  // D
    rows(0b111, 0b100, 0b110, 0b100, 0b111),  // E
    rows(0b111, 0b100, 0b110, 0b100, 0b100),  // F
    rows(0b011, 0b100, 0b101, 0b101, 0b011),  // G
    rows(0b101, 0b101, 0b111, 0b101, 0b101),  // H
    rows(0b111, 0b010, 0b010, 0b010, 0b111),  // I
    rows(0b001, 0b001, 0b001, 0b101, 0b010),  // J
    rows(0b101, 0b101, 0b110, 0b101, 0b101),  // K
    rows(0b100, 0b100, 0b100, 0b100, 0b111),  // L
    rows(0b101, 0b111, 0b111, 0b101, 0b101),  // M
    rows(0b110, 0b101, 0b101, 0b101, 0b101),  // N
    rows(0b010, 0b101, 0b101, 0b101, 0b010),  // O
    rows(0b110, 0b101, 0b110, 0b100, 0b100),  // P
    rows(0b010, 0b101, 0b101, 0b110, 0b011),  // Q
    rows(0b110, 0b101, 0b110, 0b101, 0b101),  // R
    rows(0b011, 0b100, 0b010, 0b001, 0b110),  // S
    rows(0b111, 0b010, 0b010, 0b010, 0b010),  // T
    rows(0b101, 0b101, 0b101, 0b101, 0b111),  // U
    rows(0b101, 0b101, 0b101, 0b101, 0b010),  // V
    rows(0b101, 0b101, 0b111, 0b111, 0b101),  // W
    rows(0b101, 0b101, 0b010, 0b101, 0b101),  // X
    rows(0b101, 0b101, 0b010, 0b010, 0b010),  // Y
    rows(0b111, 0b001, 0b010, 0b100, 0b111),  // Z
    rows(0b000, 0b000, 0b000, 0b000, 0b010),  // .
    rows(0b000, 0b010, 0b000, 0b010, 0b000),  // :
    rows(0b000, 0b000, 0b111, 0b000, 0b000),  // -
    rows(0b001, 0b001, 0b010, 0b100, 0b100),  // /
    rows(0b101, 0b001, 0b010, 0b100, 0b101),  // %
    rows(0b000, 0b010, 0b111, 0b010, 0b000),  // +
    rows(0b000, 0b000, 0b000, 0b010, 0b100),  // ,
    rows(0b010, 0b010, 0b010, 0b000, 0b010),  // !
    rows(0b111, 0b001, 0b011, 0b000, 0b010),  // ?
    rows(0b001, 0b010, 0b010, 0b010, 0b001),  // (
    rows(0b100, 0b010, 0b010, 0b010, 0b100),  // )
};

constexpr int kGlyphCount = static_cast<int>(sizeof(kGlyphs) / sizeof(kGlyphs[0]));

/// Index into kGlyphs for `c`, or -1 for characters without a glyph (space, unknown).
inline int glyphIndex(char c) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    for (int i = 0; kCharacters[i] != '\0'; ++i) {
        if (kCharacters[i] == c) return i;
    }
    return -1;
}

}  // namespace vayu::gfx::debugfont
