#pragma once
// Plain data types shared by every graphics back end.
//
// Conventions
//   * Texture data is stored top row first; UV (0,0) is the top-left texel and v grows downwards.
//   * Viewport / scissor rectangles are in pixels with the origin at the BOTTOM-left (OpenGL style).
//   * Front faces are counter-clockwise in normalised device coordinates.
#include "vayu/core/Types.h"
#include "vayu/math/Color.h"
#include "vayu/math/Mat4.h"
#include "vayu/math/Vec4.h"

namespace vayu::gfx {

struct BufferTag {};
struct TextureTag {};
struct ShaderTag {};
struct PipelineTag {};
using BufferHandle = Handle<BufferTag>;
using TextureHandle = Handle<TextureTag>;
using ShaderHandle = Handle<ShaderTag>;
using PipelineHandle = Handle<PipelineTag>;

enum class BufferType : u8 { Vertex, Index };
enum class BufferUsage : u8 { Static, Dynamic };
enum class IndexType : u8 { U16, U32 };
enum class PixelFormat : u8 { RGBA8 };
enum class FilterMode : u8 { Nearest, Linear };
enum class WrapMode : u8 { Clamp, Repeat };
enum class BlendMode : u8 { Opaque, Alpha, Additive };
enum class CullMode : u8 { None, Back, Front };
enum class BuiltinShader : u8 { None, Sprite2D, Lit3D };
enum class VertexFormat : u8 { Float2, Float3, Float4, UByte4N };

struct BufferDesc {
    BufferType type = BufferType::Vertex;
    BufferUsage usage = BufferUsage::Static;
    usize size = 0;              // bytes
    const void* data = nullptr;  // optional initial contents (size bytes)
};

struct TextureDesc {
    u32 width = 0;
    u32 height = 0;
    PixelFormat format = PixelFormat::RGBA8;
    FilterMode filter = FilterMode::Linear;
    WrapMode wrap = WrapMode::Clamp;
    bool generateMipmaps = false;
    const void* data = nullptr;  // width*height*4 bytes, tightly packed, top row first
};

struct ShaderDesc {
    /// Software back ends execute the built-in shader of this kind.
    BuiltinShader builtin = BuiltinShader::None;
    /// GLSL ES 3.00 source for GPU back ends. When null the built-in source for `builtin` is used.
    const char* vertexSource = nullptr;
    const char* fragmentSource = nullptr;
};

struct VertexAttribute {
    u8 location = 0;
    VertexFormat format = VertexFormat::Float3;
    u16 offset = 0;
};

struct VertexLayout {
    static constexpr u32 kMaxAttributes = 8;
    u16 stride = 0;
    u8 count = 0;
    VertexAttribute attributes[kMaxAttributes];

    VertexLayout& add(u8 location, VertexFormat format, u16 offset) {
        if (count < kMaxAttributes) attributes[count++] = VertexAttribute{location, format, offset};
        return *this;
    }
};

struct PipelineDesc {
    ShaderHandle shader;
    VertexLayout layout;
    BlendMode blend = BlendMode::Opaque;
    CullMode cull = CullMode::None;
    bool depthTest = false;
    bool depthWrite = false;
};

/// Pixel rectangle, origin bottom-left.
struct IRect {
    i32 x = 0;
    i32 y = 0;
    i32 w = 0;
    i32 h = 0;
};

struct ClearDesc {
    Color color{0.0f, 0.0f, 0.0f, 1.0f};
    bool clearColor = true;
    bool clearDepth = true;
    f32 depth = 1.0f;
};

/// Uniform block understood by every built-in shader (custom shaders may use the same names:
/// uMVP, uModel, uTint, uLightDir, uLightColor, uAmbient).
struct DrawConstants {
    Mat4 mvp;
    Mat4 model;
    Vec4 tint{1.0f, 1.0f, 1.0f, 1.0f};
    Vec4 lightDir{0.0f, -1.0f, 0.0f, 0.0f};  // direction the light travels (towards the scene)
    Vec4 lightColor{1.0f, 1.0f, 1.0f, 1.0f};
    Vec4 ambient{0.2f, 0.2f, 0.2f, 1.0f};
};

struct DeviceStats {
    u32 drawCalls = 0;  // since beginFrame
    u32 triangles = 0;  // since beginFrame
    u32 textures = 0;   // live objects
    u32 buffers = 0;    // live objects
};

}  // namespace vayu::gfx
