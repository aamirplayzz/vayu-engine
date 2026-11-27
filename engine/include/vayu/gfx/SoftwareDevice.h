#pragma once
// CPU rasteriser implementing the complete GraphicsDevice contract. It is slow, but deterministic
// and available everywhere, which makes it ideal for headless runs, screenshots and unit tests.
// Supports the built-in Sprite2D and Lit3D shaders, depth testing, culling, blending, scissor,
// nearest/bilinear filtering and perspective-correct interpolation.
#include "vayu/gfx/GraphicsDevice.h"
#include "vayu/gfx/HandleTable.h"

#include <vector>

namespace vayu::gfx {

class SoftwareDevice final : public GraphicsDevice {
public:
    SoftwareDevice(u32 width, u32 height);

    const char* name() const override { return "Software"; }

    BufferHandle createBuffer(const BufferDesc& desc) override;
    void updateBuffer(BufferHandle buffer, usize offset, const void* data, usize size) override;
    void destroyBuffer(BufferHandle buffer) override;
    TextureHandle createTexture(const TextureDesc& desc) override;
    void destroyTexture(TextureHandle texture) override;
    ShaderHandle createShader(const ShaderDesc& desc) override;
    void destroyShader(ShaderHandle shader) override;
    PipelineHandle createPipeline(const PipelineDesc& desc) override;
    void destroyPipeline(PipelineHandle pipeline) override;

    void beginFrame(u32 width, u32 height) override;
    void clear(const ClearDesc& desc) override;
    void setViewport(const IRect& rect) override;
    void setScissor(bool enabled, const IRect& rect) override;
    void bindPipeline(PipelineHandle pipeline) override;
    void bindTexture(u32 slot, TextureHandle texture) override;
    void setConstants(const DrawConstants& constants) override;
    void drawIndexed(BufferHandle vertices, BufferHandle indices, IndexType indexType, u32 indexCount,
                     u32 firstIndex) override;
    void endFrame() override {}

    DeviceStats stats() const override;
    bool readPixels(std::vector<u8>& rgbaTopDown, u32& width, u32& height) override;

    u32 width() const { return width_; }
    u32 height() const { return height_; }
    /// Packed RGBA8 pixels (red in the low byte), row 0 at the top.
    const std::vector<u32>& colorBuffer() const { return color_; }

private:
    struct BufferObject {
        BufferDesc desc;
        std::vector<u8> bytes;
    };
    struct TextureObject {
        u32 width = 0;
        u32 height = 0;
        FilterMode filter = FilterMode::Linear;
        WrapMode wrap = WrapMode::Clamp;
        std::vector<u32> texels;
    };
    struct ShaderObject {
        BuiltinShader builtin = BuiltinShader::None;
    };
    struct PipelineObject {
        PipelineDesc desc;
        BuiltinShader builtin = BuiltinShader::None;
    };
    struct ShadedVertex {
        Vec4 clip;
        f32 varying[6] = {};
    };
    struct ScreenVertex {
        f32 x = 0, y = 0, z = 0, invW = 0;
        f32 varying[6] = {};
    };
    struct PixelRect {
        i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // [x0,x1) x [y0,y1), top-down rows
    };

    static constexpr u32 kMaxTextureSlots = 4;

    bool shadeVertex(const PipelineObject& pipe, const BufferObject& vb, u32 vertexIndex, ShadedVertex& out) const;
    void drawTriangle(const PipelineObject& pipe, const ShadedVertex tri[3]);
    void rasterize(const PipelineObject& pipe, const ShadedVertex& a, const ShadedVertex& b, const ShadedVertex& c);
    Vec4 shadeFragment(const PipelineObject& pipe, const f32* varying) const;
    static Vec4 sampleTexture(const TextureObject& texture, f32 u, f32 v);
    PixelRect drawRegion() const;
    PixelRect scissorRegion() const;
    void resizeTargets(u32 width, u32 height);

    u32 width_ = 0;
    u32 height_ = 0;
    std::vector<u32> color_;
    std::vector<f32> depth_;

    HandleTable<BufferObject> buffers_;
    HandleTable<TextureObject> textures_;
    HandleTable<ShaderObject> shaders_;
    HandleTable<PipelineObject> pipelines_;

    PipelineHandle boundPipeline_;
    TextureHandle boundTextures_[kMaxTextureSlots];
    DrawConstants constants_;
    IRect viewport_;
    IRect scissor_;
    bool scissorEnabled_ = false;
    DeviceStats stats_;
};

}  // namespace vayu::gfx
