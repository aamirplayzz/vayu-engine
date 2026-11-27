#include "vayu/assets/ObjLoader.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <map>

namespace vayu {
namespace {

const char* skipSpaces(const char* p, const char* end) {
    while (p < end && (*p == ' ' || *p == '\t')) ++p;
    return p;
}

bool isTokenEnd(const char* p, const char* end) { return p >= end || *p == ' ' || *p == '\t' || *p == '\r'; }

/// Parses up to `count` floats; returns how many were read.
int parseFloats(const char* p, const char* end, f32* values, int count) {
    int n = 0;
    while (n < count) {
        p = skipSpaces(p, end);
        if (p >= end || *p == '\r') break;
        char* next = nullptr;
        values[n] = std::strtof(p, &next);
        if (next == p || !std::isfinite(values[n])) break;  // rejects "nan" / "inf" as well as garbage
        p = next;
        ++n;
    }
    return n;
}

/// Parses one face corner "v", "v/t", "v//n" or "v/t/n". Missing parts stay 0 (OBJ indices are 1-based).
bool parseCorner(const char*& p, const char* end, long idx[3]) {
    idx[0] = idx[1] = idx[2] = 0;
    char* next = nullptr;
    idx[0] = std::strtol(p, &next, 10);
    if (next == p) return false;
    p = next;
    if (p < end && *p == '/') {
        ++p;
        if (p < end && *p != '/') {
            idx[1] = std::strtol(p, &next, 10);
            if (next == p) return false;
            p = next;
        }
        if (p < end && *p == '/') {
            ++p;
            idx[2] = std::strtol(p, &next, 10);
            if (next == p) return false;
            p = next;
        }
    }
    return isTokenEnd(p, end);
}

/// Converts a 1-based (or negative, relative) OBJ index into a 0-based one; -1 = absent, -2 = invalid.
long resolveIndex(long value, usize count) {
    if (value == 0) return -1;
    const long resolved = value > 0 ? value - 1 : static_cast<long>(count) + value;
    return (resolved >= 0 && resolved < static_cast<long>(count)) ? resolved : -2;
}

}  // namespace

bool parseObj(const std::string& text, MeshData& out, std::string* error) {
    auto fail = [&](const std::string& message, usize lineNumber) {
        if (error) *error = "line " + std::to_string(lineNumber) + ": " + message;
        return false;
    };

    std::vector<Vec3> positions, normals;
    std::vector<Vec2> uvs;
    std::map<std::array<long, 3>, u32> cache;
    std::vector<bool> hasNormal;
    bool needNormals = false;
    out = MeshData{};

    usize lineNumber = 0;
    usize start = 0;
    while (start <= text.size()) {
        usize stop = text.find('\n', start);
        if (stop == std::string::npos) stop = text.size();
        ++lineNumber;
        const char* p = text.data() + start;
        const char* end = text.data() + stop;
        start = stop + 1;

        p = skipSpaces(p, end);
        if (p >= end || *p == '#') continue;

        if (p[0] == 'v' && p + 1 < end && (p[1] == ' ' || p[1] == '\t')) {
            f32 v[3];
            if (parseFloats(p + 1, end, v, 3) < 3) return fail("bad vertex position", lineNumber);
            positions.push_back({v[0], v[1], v[2]});
        } else if (p[0] == 'v' && p + 2 < end && p[1] == 't' && (p[2] == ' ' || p[2] == '\t')) {
            f32 v[2];
            if (parseFloats(p + 2, end, v, 2) < 2) return fail("bad texture coordinate", lineNumber);
            uvs.push_back({v[0], 1.0f - v[1]});  // OBJ's V origin is at the bottom
        } else if (p[0] == 'v' && p + 2 < end && p[1] == 'n' && (p[2] == ' ' || p[2] == '\t')) {
            f32 v[3];
            if (parseFloats(p + 2, end, v, 3) < 3) return fail("bad normal", lineNumber);
            normals.push_back({v[0], v[1], v[2]});
        } else if (p[0] == 'f' && p + 1 < end && (p[1] == ' ' || p[1] == '\t')) {
            p += 1;
            std::vector<u32> corners;
            for (;;) {
                p = skipSpaces(p, end);
                if (p >= end || *p == '\r') break;
                long raw[3];
                if (!parseCorner(p, end, raw)) return fail("bad face element", lineNumber);
                const std::array<long, 3> key = {resolveIndex(raw[0], positions.size()),
                                                 resolveIndex(raw[1], uvs.size()),
                                                 resolveIndex(raw[2], normals.size())};
                if (key[0] < 0 || key[1] == -2 || key[2] == -2) return fail("index out of range", lineNumber);

                auto it = cache.find(key);
                if (it == cache.end()) {
                    const Vec3 pos = positions[static_cast<usize>(key[0])];
                    const Vec2 uv = key[1] >= 0 ? uvs[static_cast<usize>(key[1])] : Vec2{};
                    const Vec3 nrm = key[2] >= 0 ? normals[static_cast<usize>(key[2])] : Vec3{};
                    out.vertices.push_back({pos.x, pos.y, pos.z, nrm.x, nrm.y, nrm.z, uv.x, uv.y});
                    hasNormal.push_back(key[2] >= 0);
                    needNormals = needNormals || key[2] < 0;
                    it = cache.emplace(key, static_cast<u32>(out.vertices.size() - 1)).first;
                }
                corners.push_back(it->second);
            }
            if (corners.size() < 3) return fail("face with fewer than 3 vertices", lineNumber);
            for (usize i = 1; i + 1 < corners.size(); ++i) {  // triangle fan
                out.indices.push_back(corners[0]);
                out.indices.push_back(corners[i]);
                out.indices.push_back(corners[i + 1]);
            }
        }
    }

    if (out.indices.empty()) return fail("file contains no faces", lineNumber);

    if (needNormals) {
        const std::vector<gfx::Vertex3D> authored = out.vertices;
        out.computeNormals();
        for (usize i = 0; i < out.vertices.size(); ++i) {  // keep the normals the file provided
            if (hasNormal[i]) {
                out.vertices[i].nx = authored[i].nx;
                out.vertices[i].ny = authored[i].ny;
                out.vertices[i].nz = authored[i].nz;
            }
        }
    }
    return true;
}

}  // namespace vayu
