#pragma once
// High-level renderer: queues 3D meshes, world-space sprites and screen-space overlay, culls them
// against the camera, sorts and batches them, and issues the draw calls at endFrame().
//
// Frame:
//   renderer.beginFrame(w, h, clear);
//   renderer.setCamera(camera2D); renderer.setCamera(camera3D);   // before submitting
//   renderer.drawMesh(...); renderer.drawSprite(...); renderer.drawScreenText(...);
//   renderer.endFrame();
//
// Draw order: 3D meshes (opaque, then transparent back-to-front), world sprites by `layer`
// (submission order inside a layer), then the screen overlay in submission order.
#include "vayu/gfx/Camera.h"
#include "vayu/gfx/GraphicsDevice.h"
#include "vayu/gfx/Resources.h"

#include <string>
#include <vector>

namespace vayu {

enum class SpriteBlend : u8 { Alpha, Additive };

struct SpriteDraw {
    const Texture* texture = nullptr;  // nullptr = solid colour
    Vec2 position;                     // world position of the pivot
    Vec2 size{1.0f, 1.0f};             // world units
    Vec2 pivot{0.5f, 0.5f};            // (0,0) = bottom-left, (1,1) = top-right of the sprite
    f32 rotation = 0.0f;               // radians, counter-clockwise, about the pivot
    Rect uv{0.0f, 0.0f, 1.0f, 1.0f};   // sub-rectangle of the texture (v grows downwards)
    Color color;                       // multiplied with the texture
    i32 layer = 0;                     // higher layers are drawn on top
    SpriteBlend blend = SpriteBlend::Alpha;
    bool flipX = false;
    bool flipY = false;
};

struct MeshDraw {
    const Mesh* mesh = nullptr;
    const Texture* texture = nullptr;  // nullptr = white
    Mat4 model;
    Color tint;  // alpha < 1 draws the mesh in the transparent pass
};

/// Single directional light plus ambient term.
struct Light {
    Vec3 direction{-0.4f, -1.0f, -0.3f};  // direction the light travels
    Color color{1.0f, 1.0f, 1.0f, 1.0f};
    Color ambient{0.25f, 0.25f, 0.3f, 1.0f};
};

struct RenderStats {
    u32 drawCalls = 0;
    u32 triangles = 0;
    u32 spritesSubmitted = 0;
    u32 spritesCulled = 0;
    u32 meshesSubmitted = 0;
    u32 meshesCulled = 0;
};

class Renderer {
public:
    static constexpr u32 kMaxBatchSprites = 2048;

    explicit Renderer(gfx::GraphicsDevice& device);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool init();
    void shutdown();
    /// Rebuilds the renderer's own GPU buffers/textures after GraphicsDevice::onContextLost().
    void recreateResources();

    void beginFrame(u32 widthPx, u32 heightPx, const Color& clearColor);
    /// The camera's aspect ratio is replaced by the framebuffer aspect. Call before submitting draws.
    void setCamera(const Camera2D& camera);
    void setCamera(const Camera3D& camera);
    void setLight(const Light& light) { light_ = light; }

    // ---- world-space 2D
    void drawSprite(const SpriteDraw& sprite);
    void drawQuad(Vec2 center, Vec2 size, f32 rotation, const Color& color, i32 layer = 0);
    void drawLine(Vec2 a, Vec2 b, f32 thickness, const Color& color, i32 layer = 0);

    // ---- 3D
    void drawMesh(const MeshDraw& mesh);

    // ---- screen-space overlay (pixels, origin top-left)
    void drawScreenQuad(Vec2 topLeft, Vec2 size, const Color& color);
    /// `pixelScale` = screen pixels per font pixel (glyphs are 3x5 font pixels).
    void drawScreenText(const std::string& text, Vec2 topLeft, f32 pixelScale, const Color& color);
    Vec2 measureText(const std::string& text, f32 pixelScale) const;

    void endFrame();

    Vec2 screenSize() const { return {static_cast<f32>(width_), static_cast<f32>(height_)}; }
    const RenderStats& stats() const { return stats_; }
    gfx::GraphicsDevice& device() { return device_; }

private:
    struct QueuedSprite {
        i32 layer = 0;
        u32 textureId = 0;
        u8 blend = 0;
        gfx::Vertex2D v[4];
    };
    struct QueuedMesh {
        const Mesh* mesh = nullptr;
        u32 textureId = 0;
        Mat4 model;
        Color tint;
        f32 viewDepth = 0.0f;
        bool blended = false;
    };

    u32 textureIdOf(const Texture* texture) const;
    f32 aspect() const { return height_ ? static_cast<f32>(width_) / static_cast<f32>(height_) : 1.0f; }
    void pushScreenQuad(u32 textureId, f32 x, f32 y, f32 w, f32 h, const Rect& uv, const Color& color);
    void drawMeshes();
    void drawSpriteList(std::vector<QueuedSprite>& list, bool sortByLayer, const Mat4& viewProjection);
    void flushBatch();
    void createGpuResources(bool restore);

    gfx::GraphicsDevice& device_;
    bool initialized_ = false;

    gfx::ShaderHandle spriteShader_, litShader_;
    gfx::PipelineHandle pipelineSpriteAlpha_, pipelineSpriteAdditive_, pipelineLitOpaque_, pipelineLitAlpha_;
    gfx::BufferHandle spriteVB_, spriteIB_;
    gfx::TextureHandle whiteTexture_, fontTexture_;
    std::vector<u16> quadIndices_;  // kept so the index buffer can be restored
    std::vector<u32> fontPixels_;

    u32 width_ = 0;
    u32 height_ = 0;
    Camera2D camera2D_;
    Camera3D camera3D_;
    Mat4 viewProj2D_;
    Mat4 view3D_;
    Mat4 viewProj3D_;
    Frustum frustum_;
    Rect cullBounds_;
    Light light_;

    std::vector<QueuedSprite> sprites_;
    std::vector<QueuedSprite> overlay_;
    std::vector<QueuedMesh> meshes_;
    std::vector<const QueuedMesh*> meshOrder_;
    std::vector<gfx::Vertex2D> batchVertices_;
    u32 batchCount_ = 0;
    u32 batchTexture_ = 0;
    u8 batchBlend_ = 0;
    RenderStats stats_;
};

}  // namespace vayu
