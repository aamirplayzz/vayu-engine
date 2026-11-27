#pragma once
// Abstract rendering device. Back ends: SoftwareDevice (CPU, used for tests/headless) and
// GLES3Device (OpenGL ES 3.0, used on Android). All calls must come from the render thread.
#include "vayu/gfx/GraphicsTypes.h"

#include <vector>

namespace vayu::gfx {

class GraphicsDevice {
public:
    virtual ~GraphicsDevice() = default;
    virtual const char* name() const = 0;

    // ---- resources
    virtual BufferHandle createBuffer(const BufferDesc& desc) = 0;
    virtual void updateBuffer(BufferHandle buffer, usize offset, const void* data, usize size) = 0;
    virtual void destroyBuffer(BufferHandle buffer) = 0;

    virtual TextureHandle createTexture(const TextureDesc& desc) = 0;
    virtual void destroyTexture(TextureHandle texture) = 0;

    virtual ShaderHandle createShader(const ShaderDesc& desc) = 0;
    virtual void destroyShader(ShaderHandle shader) = 0;

    virtual PipelineHandle createPipeline(const PipelineDesc& desc) = 0;
    virtual void destroyPipeline(PipelineHandle pipeline) = 0;

    // ---- per-frame commands
    /// Starts a frame on the default framebuffer of the given size and resets per-frame statistics.
    virtual void beginFrame(u32 width, u32 height) = 0;
    virtual void clear(const ClearDesc& desc) = 0;
    virtual void setViewport(const IRect& rect) = 0;
    virtual void setScissor(bool enabled, const IRect& rect) = 0;
    virtual void bindPipeline(PipelineHandle pipeline) = 0;
    virtual void bindTexture(u32 slot, TextureHandle texture) = 0;
    virtual void setConstants(const DrawConstants& constants) = 0;
    virtual void drawIndexed(BufferHandle vertices, BufferHandle indices, IndexType indexType, u32 indexCount,
                             u32 firstIndex) = 0;
    /// Finishes the frame. Presenting (eglSwapBuffers) is the platform host's job.
    virtual void endFrame() = 0;

    // ---- diagnostics
    virtual DeviceStats stats() const = 0;

    /// Copies the default framebuffer as RGBA8, top row first, alpha forced to 255.
    /// Call after endFrame() and before presenting. Returns false if unsupported.
    virtual bool readPixels(std::vector<u8>& rgbaTopDown, u32& width, u32& height) {
        (void)rgbaTopDown;
        (void)width;
        (void)height;
        return false;
    }

    // ---- context loss recovery (GPU back ends)
    /// The underlying GL context was destroyed: every GPU object is gone but handles stay valid.
    virtual void onContextLost() {}
    /// Re-creates the GPU object behind an existing handle after onContextLost().
    virtual bool restoreBuffer(BufferHandle buffer, const BufferDesc& desc) {
        (void)buffer;
        (void)desc;
        return false;
    }
    virtual bool restoreTexture(TextureHandle texture, const TextureDesc& desc) {
        (void)texture;
        (void)desc;
        return false;
    }
};

}  // namespace vayu::gfx
