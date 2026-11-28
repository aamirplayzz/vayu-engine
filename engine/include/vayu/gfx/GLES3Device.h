#pragma once
// OpenGL ES 3.0 back end of the GraphicsDevice interface (used on Android).
//
// Usage: create an EGL context, make it current, then
//     GLES3Device device;
//     device.initialize();
// Presenting (eglSwapBuffers) is the platform host's job.
//
// Losing the GL context: call invalidate() as soon as the old context is gone (no GL call is made,
// so it is safe with no context current). Once a new context is current, Engine::restoreGraphics()
// calls onContextLost(), which rebuilds the shaders; textures and buffers are re-uploaded by their
// owners through restoreTexture() / restoreBuffer().
#include "vayu/gfx/GraphicsDevice.h"
#include "vayu/gfx/HandleTable.h"

#include <string>

namespace vayu::gfx {

class GLES3Device final : public GraphicsDevice {
public:
    GLES3Device();
    ~GLES3Device() override;
    GLES3Device(const GLES3Device&) = delete;
    GLES3Device& operator=(const GLES3Device&) = delete;

    /// Requires a current OpenGL ES 3.0 context. Returns false if the context is not usable.
    bool initialize();
    /// The GL context was destroyed: forget every GL object without calling GL.
    void invalidate();

    const char* name() const override { return "OpenGL ES 3.0"; }
    /// GL_RENDERER / GL_VERSION of the current context (for logs and diagnostics).
    const std::string& driverInfo() const { return driverInfo_; }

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

    void onContextLost() override;
    bool restoreBuffer(BufferHandle buffer, const BufferDesc& desc) override;
    bool restoreTexture(TextureHandle texture, const TextureDesc& desc) override;

private:
    struct BufferObject {
        u32 gl = 0;  // 0 = no GL object (context lost, not yet restored)
        BufferType type = BufferType::Vertex;
        BufferUsage usage = BufferUsage::Static;
        usize size = 0;
    };
    struct TextureObject {
        u32 gl = 0;
        u32 width = 0;
        u32 height = 0;
    };
    struct ShaderObject {
        u32 program = 0;
        BuiltinShader builtin = BuiltinShader::None;
        std::string vertexSource;
        std::string fragmentSource;
        int uMVP = -1;
        int uModel = -1;
        int uTint = -1;
        int uLightDir = -1;
        int uLightColor = -1;
        int uAmbient = -1;
    };
    struct PipelineObject {
        PipelineDesc desc;
    };

    bool linkProgram(ShaderObject& shader);
    void createGlBuffer(BufferObject& object, const BufferDesc& desc);
    void createGlTexture(TextureObject& object, const TextureDesc& desc);
    void applyPipelineState(const PipelineDesc& desc);
    void uploadConstants(const ShaderObject& shader);
    void setEnabled(unsigned capability, bool enabled);

    HandleTable<BufferObject> buffers_;
    HandleTable<TextureObject> textures_;
    HandleTable<ShaderObject> shaders_;
    HandleTable<PipelineObject> pipelines_;

    bool contextValid_ = false;
    u32 vao_ = 0;
    PipelineHandle boundPipeline_;
    DrawConstants constants_;
    bool constantsDirty_ = true;
    u32 enabledAttributes_ = 0;  // bit mask of enabled vertex attribute arrays
    u32 width_ = 0;
    u32 height_ = 0;
    u32 drawCalls_ = 0;
    u32 triangles_ = 0;
    std::string driverInfo_;
};

}  // namespace vayu::gfx
