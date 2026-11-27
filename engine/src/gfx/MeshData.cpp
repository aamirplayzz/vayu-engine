#include "vayu/gfx/Resources.h"

namespace vayu {

AABB MeshData::bounds() const {
    AABB box;
    for (const gfx::Vertex3D& v : vertices) box.expand(Vec3{v.px, v.py, v.pz});
    return box;
}

void MeshData::computeNormals() {
    std::vector<Vec3> accum(vertices.size());
    for (usize i = 0; i + 2 < indices.size(); i += 3) {
        const u32 ia = indices[i], ib = indices[i + 1], ic = indices[i + 2];
        if (ia >= vertices.size() || ib >= vertices.size() || ic >= vertices.size()) continue;
        const Vec3 a{vertices[ia].px, vertices[ia].py, vertices[ia].pz};
        const Vec3 b{vertices[ib].px, vertices[ib].py, vertices[ib].pz};
        const Vec3 c{vertices[ic].px, vertices[ic].py, vertices[ic].pz};
        const Vec3 faceNormal = cross(b - a, c - a);  // length = 2 * area, so larger faces weigh more
        accum[ia] += faceNormal;
        accum[ib] += faceNormal;
        accum[ic] += faceNormal;
    }
    for (usize i = 0; i < vertices.size(); ++i) {
        const Vec3 n = accum[i].normalized();
        vertices[i].nx = n.x;
        vertices[i].ny = n.y;
        vertices[i].nz = n.z;
    }
}

namespace {

/// Appends one quad: corners are centre + normal*h +/- u*hu +/- v*hv with u x v == normal.
void addQuad(MeshData& mesh, Vec3 normal, Vec3 u, Vec3 v, Vec3 center, f32 hu, f32 hv) {
    const u32 base = static_cast<u32>(mesh.vertices.size());
    const Vec3 corners[4] = {center - u * hu - v * hv, center + u * hu - v * hv, center + u * hu + v * hv,
                             center - u * hu + v * hv};
    const f32 uvs[4][2] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
    for (int i = 0; i < 4; ++i) {
        mesh.vertices.push_back(
            {corners[i].x, corners[i].y, corners[i].z, normal.x, normal.y, normal.z, uvs[i][0], uvs[i][1]});
    }
    const u32 quad[6] = {0, 1, 2, 0, 2, 3};
    for (u32 index : quad) mesh.indices.push_back(base + index);
}

}  // namespace

MeshData MeshData::cube(f32 size) {
    MeshData mesh;
    const f32 h = size * 0.5f;
    struct Face {
        Vec3 n, u, v;
    };
    const Face faces[6] = {
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},
        {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},  {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
    };
    for (const Face& f : faces) addQuad(mesh, f.n, f.u, f.v, f.n * h, h, h);
    return mesh;
}

MeshData MeshData::plane(f32 width, f32 depth) {
    MeshData mesh;
    addQuad(mesh, {0, 1, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 0}, width * 0.5f, depth * 0.5f);
    return mesh;
}

MeshData MeshData::sphere(f32 radius, u32 segments, u32 rings) {
    MeshData mesh;
    if (segments < 3) segments = 3;
    if (rings < 2) rings = 2;
    for (u32 r = 0; r <= rings; ++r) {
        const f32 theta = kPi * static_cast<f32>(r) / static_cast<f32>(rings);
        for (u32 s = 0; s <= segments; ++s) {
            const f32 phi = kTwoPi * static_cast<f32>(s) / static_cast<f32>(segments);
            const Vec3 n{std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi)};
            mesh.vertices.push_back({n.x * radius, n.y * radius, n.z * radius, n.x, n.y, n.z,
                                     static_cast<f32>(s) / static_cast<f32>(segments),
                                     static_cast<f32>(r) / static_cast<f32>(rings)});
        }
    }
    for (u32 r = 0; r < rings; ++r) {
        for (u32 s = 0; s < segments; ++s) {
            const u32 a = r * (segments + 1) + s;
            const u32 b = a + segments + 1;
            mesh.indices.insert(mesh.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
    }
    return mesh;
}

}  // namespace vayu
