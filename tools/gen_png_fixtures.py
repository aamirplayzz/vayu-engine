#!/usr/bin/env python3
"""Generates tests/fixtures/PngFixtures.h: PNG files covering every colour type, bit depth,
scanline filter and deflate block type, together with the CRC-32 of the expected RGBA8 pixels.

The PNGs are written with Python's zlib (an independent implementation), so the engine's own
decoder is checked against compressed data it did not produce.

    python3 tools/gen_png_fixtures.py > tests/fixtures/PngFixtures.h
"""
import random
import struct
import sys
import zlib

rng = random.Random(20260101)


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


def pack_row(samples, depth):
    if depth == 8:
        return bytes(samples)
    if depth == 16:
        return b"".join(struct.pack(">H", s) for s in samples)
    bits = "".join(format(s, "0%db" % depth) for s in samples)
    bits += "0" * (-len(bits) % 8)
    return bytes(int(bits[i:i + 8], 2) for i in range(0, len(bits), 8))


def filter_row(ftype, row, prev, bpp):
    out = bytearray(len(row))
    for i, x in enumerate(row):
        a = row[i - bpp] if i >= bpp else 0
        b = prev[i]
        c = prev[i - bpp] if i >= bpp else 0
        if ftype == 0:
            p = 0
        elif ftype == 1:
            p = a
        elif ftype == 2:
            p = b
        elif ftype == 3:
            p = (a + b) // 2
        else:
            pp = a + b - c
            pa, pb, pc = abs(pp - a), abs(pp - b), abs(pp - c)
            p = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
        out[i] = (x - p) & 0xFF
    return bytes([ftype]) + bytes(out)


def to8(v, depth):
    if depth == 8:
        return v
    if depth == 16:
        return v >> 8
    return v * 255 // ((1 << depth) - 1)


CHANNELS = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}


def make_case(name, w, h, color_type, depth, samples, palette=None, trns=None, level=9, strategy=zlib.Z_DEFAULT_STRATEGY,
              filters=(0, 1, 2, 3, 4)):
    ch = CHANNELS[color_type]
    bpp = max(1, ch * depth // 8)
    raw_rows = [pack_row(samples[y * w * ch:(y + 1) * w * ch], depth) for y in range(h)]
    prev = bytes(len(raw_rows[0]))
    scan = b""
    for y, row in enumerate(raw_rows):
        scan += filter_row(filters[y % len(filters)], row, prev, bpp)
        prev = row
    comp = zlib.compressobj(level, zlib.DEFLATED, 15, 8, strategy)
    idat = comp.compress(scan) + comp.flush()

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, depth, color_type, 0, 0, 0))
    if palette is not None:
        png += chunk(b"PLTE", bytes(c for rgb in palette for c in rgb))
    if trns is not None:
        png += chunk(b"tRNS", trns)
    # split IDAT in two chunks to exercise chunk concatenation
    half = max(1, len(idat) // 2)
    png += chunk(b"IDAT", idat[:half]) + chunk(b"IDAT", idat[half:])
    png += chunk(b"IEND", b"")

    # expected RGBA8
    rgba = bytearray()
    for i in range(w * h):
        s = samples[i * ch:(i + 1) * ch]
        if color_type == 0:
            g = to8(s[0], depth)
            a = 0 if trns is not None and s[0] == struct.unpack(">H", trns[:2])[0] & ((1 << depth) - 1 if depth < 16 else 0xFFFF) else 255
            rgba += bytes([g, g, g, a])
        elif color_type == 2:
            a = 255
            if trns is not None:
                key = struct.unpack(">HHH", trns[:6])
                if depth < 16:
                    key = tuple(k & ((1 << depth) - 1) for k in key)
                if tuple(s) == key:
                    a = 0
            rgba += bytes([to8(s[0], depth), to8(s[1], depth), to8(s[2], depth), a])
        elif color_type == 3:
            r, g, b = palette[s[0]]
            a = trns[s[0]] if trns is not None and s[0] < len(trns) else 255
            rgba += bytes([r, g, b, a])
        elif color_type == 4:
            g = to8(s[0], depth)
            rgba += bytes([g, g, g, to8(s[1], depth)])
        else:
            rgba += bytes(to8(v, depth) for v in s)
    return name, w, h, png, zlib.crc32(bytes(rgba)) & 0xFFFFFFFF


def rnd(n, depth):
    return [rng.randrange(1 << depth) for _ in range(n)]


cases = []
cases.append(make_case("RGBA8_random_filters", 31, 17, 6, 8, rnd(31 * 17 * 4, 8)))
cases.append(make_case("RGB8_gradient", 20, 20, 2, 8,
                       [(x * 12 + c * 40 + y * 3) & 255 for y in range(20) for x in range(20) for c in range(3)], level=6))
cases.append(make_case("RGB16_random", 9, 7, 2, 16, rnd(9 * 7 * 3, 16)))
cases.append(make_case("Gray8_fixed_huffman", 16, 16, 0, 8, [(x * 16 + y) & 255 for y in range(16) for x in range(16)],
                       level=6, strategy=zlib.Z_FIXED))
cases.append(make_case("Gray4_random", 13, 5, 0, 4, rnd(13 * 5, 4)))
cases.append(make_case("Gray1_checker", 17, 9, 0, 1, [(x + y) & 1 for y in range(9) for x in range(17)]))
g16 = rnd(5 * 5, 16)
cases.append(make_case("Gray16_colorkey", 5, 5, 0, 16, g16, trns=struct.pack(">H", g16[12])))
cases.append(make_case("GrayAlpha8_random", 12, 12, 4, 8, rnd(12 * 12 * 2, 8)))
pal = [(rng.randrange(256), rng.randrange(256), rng.randrange(256)) for _ in range(16)]
cases.append(make_case("Palette4_alpha", 10, 10, 3, 4, rnd(100, 4), palette=pal, trns=bytes([0, 128, 255])))
rgb_samples = rnd(8 * 8 * 3, 8)
rgb_samples[3 * 10:3 * 10 + 3] = [10, 20, 30]
cases.append(make_case("RGB8_colorkey", 8, 8, 2, 8, rgb_samples, trns=struct.pack(">HHH", 10, 20, 30)))
cases.append(make_case("RGBA8_large_gradient", 256, 192, 6, 8,
                       [((x + y) // 2 + c * 30 + (x * y) % 7) & 255 for y in range(192) for x in range(256) for c in range(4)]))
cases.append(make_case("RGBA8_stored_blocks", 40, 30, 6, 8, rnd(40 * 30 * 4, 8), level=0))

out = sys.stdout
out.write("// GENERATED by tools/gen_png_fixtures.py - do not edit.\n#pragma once\n#include <cstddef>\n#include <cstdint>\n\n")
out.write("struct PngFixture {\n    const char* name;\n    const unsigned char* data;\n    std::size_t size;\n"
          "    std::uint32_t width;\n    std::uint32_t height;\n    std::uint32_t rgbaCrc32;\n};\n\n")
for name, w, h, png, crc in cases:
    out.write("static const unsigned char kPng_%s[] = {" % name)
    for i, b in enumerate(png):
        if i % 20 == 0:
            out.write("\n    ")
        out.write("%d," % b)
    out.write("\n};\n\n")
out.write("static const PngFixture kPngFixtures[] = {\n")
for name, w, h, png, crc in cases:
    out.write('    {"%s", kPng_%s, sizeof(kPng_%s), %d, %d, 0x%08XU},\n' % (name, name, name, w, h, crc))
out.write("};\n")
