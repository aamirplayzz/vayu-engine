#pragma once
// Vertex formats used by the built-in shaders.
#include "vayu/gfx/GraphicsTypes.h"

namespace vayu::gfx {

/// Sprite2D shader: location 0 = position, 1 = uv, 2 = colour.
struct Vertex2D {
    f32 x, y;
    f32 u, v;
    u32 color;  // Color::pack()
};

/// Lit3D shader: location 0 = position, 1 = normal, 2 = uv.
struct Vertex3D {
    f32 px, py, pz;
    f32 nx, ny, nz;
    f32 u, v;
};

static_assert(sizeof(Vertex2D) == 20, "Vertex2D must be tightly packed");
static_assert(sizeof(Vertex3D) == 32, "Vertex3D must be tightly packed");

inline VertexLayout vertex2DLayout() {
    VertexLayout layout;
    layout.stride = sizeof(Vertex2D);
    layout.add(0, VertexFormat::Float2, 0).add(1, VertexFormat::Float2, 8).add(2, VertexFormat::UByte4N, 16);
    return layout;
}

inline VertexLayout vertex3DLayout() {
    VertexLayout layout;
    layout.stride = sizeof(Vertex3D);
    layout.add(0, VertexFormat::Float3, 0).add(1, VertexFormat::Float3, 12).add(2, VertexFormat::Float2, 24);
    return layout;
}

}  // namespace vayu::gfx
