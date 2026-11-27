#pragma once
// GPU-backed resources owned through shared pointers: Texture and Mesh, plus CPU-side MeshData.
#include "vayu/gfx/GraphicsDevice.h"
#include "vayu/gfx/Vertices.h"
#include "vayu/math/Geometry.h"

#include <memory>
#include <string>
#include <vector>

namespace vayu {

struct TextureOptions {
    gfx::FilterMode filter = gfx::FilterMode::Linear;
    gfx::WrapMode wrap = gfx::WrapMode::Clamp;
    bool generateMipmaps = false;
    /// Keep the pixels in RAM so the texture can be rebuilt after a GPU context loss.
    /// Textures loaded from files are re-read from their file instead and don't need this.
    bool keepCpuCopy = false;
};

/// Release every Texture/Mesh before the GraphicsDevice they were created on is destroyed.
class Texture {
public:
    Texture(gfx::GraphicsDevice& device, gfx::TextureHandle handle, u32 width, u32 height)
        : device_(&device), handle_(handle), width_(width), height_(height) {}
    ~Texture() {
        if (handle_) device_->destroyTexture(handle_);
    }
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    gfx::TextureHandle handle() const { return handle_; }
    u32 width() const { return width_; }
    u32 height() const { return height_; }
    Vec2 size() const { return {static_cast<f32>(width_), static_cast<f32>(height_)}; }

    // Bookkeeping used by AssetManager for context-loss recovery.
    std::string sourcePath;
    TextureOptions options;
    std::vector<u8> pixels;

private:
    gfx::GraphicsDevice* device_;
    gfx::TextureHandle handle_;
    u32 width_;
    u32 height_;
};
using TexturePtr = std::shared_ptr<Texture>;

/// CPU-side triangle mesh (Vertex3D layout, counter-clockwise front faces).
struct MeshData {
    std::vector<gfx::Vertex3D> vertices;
    std::vector<u32> indices;

    AABB bounds() const;
    /// Replaces all normals with smooth, area-weighted vertex normals.
    void computeNormals();

    /// Axis-aligned cube centred on the origin with flat-shaded faces.
    static MeshData cube(f32 size = 1.0f);
    /// Rectangle in the XZ plane facing +Y.
    static MeshData plane(f32 width, f32 depth);
    /// UV sphere centred on the origin.
    static MeshData sphere(f32 radius, u32 segments = 24, u32 rings = 12);
};

class Mesh {
public:
    Mesh(gfx::GraphicsDevice& device, gfx::BufferHandle vertices, gfx::BufferHandle indices, u32 indexCount,
         gfx::IndexType indexType, const AABB& bounds)
        : device_(&device),
          vertices_(vertices),
          indices_(indices),
          indexCount_(indexCount),
          indexType_(indexType),
          bounds_(bounds) {}
    ~Mesh() {
        if (vertices_) device_->destroyBuffer(vertices_);
        if (indices_) device_->destroyBuffer(indices_);
    }
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    gfx::BufferHandle vertexBuffer() const { return vertices_; }
    gfx::BufferHandle indexBuffer() const { return indices_; }
    u32 indexCount() const { return indexCount_; }
    gfx::IndexType indexType() const { return indexType_; }
    const AABB& bounds() const { return bounds_; }

    // Bookkeeping used by AssetManager for context-loss recovery.
    std::string sourcePath;
    std::shared_ptr<MeshData> cpuData;

private:
    gfx::GraphicsDevice* device_;
    gfx::BufferHandle vertices_;
    gfx::BufferHandle indices_;
    u32 indexCount_;
    gfx::IndexType indexType_;
    AABB bounds_;
};
using MeshPtr = std::shared_ptr<Mesh>;

}  // namespace vayu
