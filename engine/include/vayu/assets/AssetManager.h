#pragma once
// Loads and caches textures, meshes and audio from a virtual file system.
//
//   * Loaded assets are cached weakly: an asset stays cached while something holds its shared_ptr.
//   * loadTextureAsync() decodes on the job system and uploads to the GPU in update() (main thread).
//   * reloadGraphics() restores GPU data after a GL context loss.
//
// The file system must be safe for concurrent reads (all built-in ones are).
#include "vayu/assets/Image.h"
#include "vayu/audio/AudioClip.h"
#include "vayu/core/FileSystem.h"
#include "vayu/core/JobSystem.h"
#include "vayu/gfx/Resources.h"

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace vayu {

class AssetManager {
public:
    using TextureCallback = std::function<void(TexturePtr)>;

    AssetManager(gfx::GraphicsDevice& device, IFileSystem& fileSystem, JobSystem& jobs);
    ~AssetManager();
    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    // ---- textures
    /// Loads a PNG. Returns nullptr (and logs) on failure.
    TexturePtr loadTexture(const std::string& path, const TextureOptions& options = {});
    /// `onLoaded` runs from update() on the main thread; it receives nullptr on failure.
    void loadTextureAsync(const std::string& path, TextureCallback onLoaded, const TextureOptions& options = {});
    TexturePtr createTexture(u32 width, u32 height, const void* rgba, const TextureOptions& options = {});
    TexturePtr createTexture(const Image& image, const TextureOptions& options = {});

    // ---- meshes
    /// Loads a Wavefront .obj file.
    MeshPtr loadMesh(const std::string& path);
    /// Uses 16-bit indices when the mesh has at most 65535 vertices. `keepCpuCopy` keeps the data in RAM
    /// so procedural meshes survive a GPU context loss.
    MeshPtr createMesh(const MeshData& data, bool keepCpuCopy = true);

    // ---- audio
    /// Loads a .wav file.
    AudioClipPtr loadAudio(const std::string& path);

    bool loadText(const std::string& path, std::string& out) const;

    /// Call once per frame from the main thread: finishes asynchronous loads.
    void update();
    /// Number of asynchronous loads whose callback has not run yet.
    usize pendingAsyncLoads() const { return pending_.load(); }

    /// Forgets cache entries whose assets have been released.
    void collectGarbage();
    /// Re-uploads every live texture and mesh after GraphicsDevice::onContextLost().
    void reloadGraphics();
    /// Drops all cache entries (assets that are still referenced stay alive).
    void releaseAll();

    IFileSystem& fileSystem() { return fs_; }

private:
    struct AsyncResult {
        std::string path;
        TextureOptions options;
        Image image;
        bool ok = false;
        TexturePtr preloaded;  // set when the request was satisfied from the cache
        TextureCallback callback;
    };

    bool decodeImageFile(const std::string& path, Image& out) const;
    void pruneRegistry();

    gfx::GraphicsDevice& device_;
    IFileSystem& fs_;
    JobSystem& jobs_;

    std::unordered_map<std::string, std::weak_ptr<Texture>> textureCache_;
    std::unordered_map<std::string, std::weak_ptr<Mesh>> meshCache_;
    std::unordered_map<std::string, std::weak_ptr<AudioClip>> audioCache_;
    std::vector<std::weak_ptr<Texture>> allTextures_;
    std::vector<std::weak_ptr<Mesh>> allMeshes_;
    usize registrations_ = 0;

    std::mutex asyncMutex_;
    std::vector<AsyncResult> finished_;
    std::atomic<usize> pending_{0};
};

}  // namespace vayu
