#include "vayu/assets/AssetManager.h"

#include "vayu/assets/ObjLoader.h"
#include "vayu/assets/Wav.h"
#include "vayu/core/Log.h"

#include <algorithm>
#include <cctype>

namespace vayu {
namespace {

std::string textureKey(const std::string& path, const TextureOptions& o) {
    std::string key = path;
    key += '|';
    key += static_cast<char>('0' + static_cast<int>(o.filter));
    key += static_cast<char>('0' + static_cast<int>(o.wrap));
    key += o.generateMipmaps ? 'm' : '-';
    return key;
}

std::string lowerExtension(const std::string& path) {
    const usize dot = path.find_last_of('.');
    if (dot == std::string::npos) return {};
    std::string ext = path.substr(dot);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

gfx::TextureDesc describe(const TextureOptions& o, u32 width, u32 height, const void* pixels) {
    gfx::TextureDesc d;
    d.width = width;
    d.height = height;
    d.filter = o.filter;
    d.wrap = o.wrap;
    d.generateMipmaps = o.generateMipmaps;
    d.data = pixels;
    return d;
}

gfx::BufferDesc vertexDesc(const MeshData& data) {
    gfx::BufferDesc d;
    d.type = gfx::BufferType::Vertex;
    d.size = data.vertices.size() * sizeof(gfx::Vertex3D);
    d.data = data.vertices.data();
    return d;
}

}  // namespace

AssetManager::AssetManager(gfx::GraphicsDevice& device, IFileSystem& fileSystem, JobSystem& jobs)
    : device_(device), fs_(fileSystem), jobs_(jobs) {}

AssetManager::~AssetManager() {
    jobs_.waitIdle();  // asynchronous loads capture `this`
}

// ------------------------------------------------------------------ textures

bool AssetManager::decodeImageFile(const std::string& path, Image& out) const {
    std::vector<u8> bytes;
    if (!fs_.readFile(path, bytes)) {
        VAYU_LOGE("assets", "texture '%s' not found", path.c_str());
        return false;
    }
    std::string error;
    if (!decodePNG(bytes.data(), bytes.size(), out, &error)) {
        VAYU_LOGE("assets", "failed to decode texture '%s': %s", path.c_str(), error.c_str());
        return false;
    }
    return true;
}

TexturePtr AssetManager::loadTexture(const std::string& path, const TextureOptions& options) {
    const std::string key = textureKey(path, options);
    const auto it = textureCache_.find(key);
    if (it != textureCache_.end()) {
        if (TexturePtr cached = it->second.lock()) return cached;
    }
    Image image;
    if (!decodeImageFile(path, image)) return nullptr;
    TexturePtr texture = createTexture(image, options);
    if (texture) {
        texture->sourcePath = path;
        textureCache_[key] = texture;
    }
    return texture;
}

void AssetManager::loadTextureAsync(const std::string& path, TextureCallback onLoaded, const TextureOptions& options) {
    ++pending_;
    const auto it = textureCache_.find(textureKey(path, options));
    if (it != textureCache_.end()) {
        if (TexturePtr cached = it->second.lock()) {
            AsyncResult hit;
            hit.preloaded = std::move(cached);
            hit.callback = std::move(onLoaded);
            std::lock_guard<std::mutex> lock(asyncMutex_);
            finished_.push_back(std::move(hit));
            return;
        }
    }
    jobs_.submit([this, path, options, callback = std::move(onLoaded)]() mutable {
        AsyncResult result;
        result.path = path;
        result.options = options;
        result.callback = std::move(callback);
        result.ok = decodeImageFile(path, result.image);
        std::lock_guard<std::mutex> lock(asyncMutex_);
        finished_.push_back(std::move(result));
    });
}

void AssetManager::update() {
    std::vector<AsyncResult> done;
    {
        std::lock_guard<std::mutex> lock(asyncMutex_);
        done.swap(finished_);
    }
    for (AsyncResult& r : done) {
        TexturePtr texture = r.preloaded;
        if (!texture && r.ok) {
            const std::string key = textureKey(r.path, r.options);
            const auto known = textureCache_.find(key);
            if (known != textureCache_.end()) texture = known->second.lock();  // an earlier request already loaded it
            if (!texture) {
                texture = createTexture(r.image, r.options);
                if (texture) {
                    texture->sourcePath = r.path;
                    textureCache_[key] = texture;
                }
            }
        }
        --pending_;
        if (r.callback) r.callback(texture);
    }
}

TexturePtr AssetManager::createTexture(const Image& image, const TextureOptions& options) {
    if (image.empty()) return nullptr;
    return createTexture(image.width, image.height, image.rgba.data(), options);
}

TexturePtr AssetManager::createTexture(u32 width, u32 height, const void* rgba, const TextureOptions& options) {
    const gfx::TextureHandle handle = device_.createTexture(describe(options, width, height, rgba));
    if (!handle) return nullptr;

    auto texture = std::make_shared<Texture>(device_, handle, width, height);
    texture->options = options;
    if (options.keepCpuCopy && rgba) {
        const u8* bytes = static_cast<const u8*>(rgba);
        texture->pixels.assign(bytes, bytes + static_cast<usize>(width) * height * 4);
    }
    allTextures_.push_back(texture);
    if ((++registrations_ & 255u) == 0) pruneRegistry();
    return texture;
}

// ------------------------------------------------------------------ meshes

bool AssetManager::loadText(const std::string& path, std::string& out) const { return readTextFile(fs_, path, out); }

MeshPtr AssetManager::loadMesh(const std::string& path) {
    const auto it = meshCache_.find(path);
    if (it != meshCache_.end()) {
        if (MeshPtr cached = it->second.lock()) return cached;
    }
    if (lowerExtension(path) != ".obj") {
        VAYU_LOGE("assets", "unsupported mesh format '%s' (only .obj)", path.c_str());
        return nullptr;
    }
    std::string text;
    if (!readTextFile(fs_, path, text)) {
        VAYU_LOGE("assets", "mesh '%s' not found", path.c_str());
        return nullptr;
    }
    MeshData data;
    std::string error;
    if (!parseObj(text, data, &error)) {
        VAYU_LOGE("assets", "failed to parse mesh '%s': %s", path.c_str(), error.c_str());
        return nullptr;
    }
    MeshPtr mesh = createMesh(data, /*keepCpuCopy=*/false);
    if (mesh) {
        mesh->sourcePath = path;
        meshCache_[path] = mesh;
    }
    return mesh;
}

MeshPtr AssetManager::createMesh(const MeshData& data, bool keepCpuCopy) {
    if (data.vertices.empty() || data.indices.empty() || data.indices.size() % 3 != 0) return nullptr;
    for (const u32 index : data.indices) {
        if (index >= data.vertices.size()) {
            VAYU_LOGE("assets", "createMesh: index %u is out of range", index);
            return nullptr;
        }
    }

    const bool use16 = data.vertices.size() <= 65535;
    std::vector<u16> indices16;
    gfx::BufferDesc ib;
    ib.type = gfx::BufferType::Index;
    if (use16) {
        indices16.assign(data.indices.begin(), data.indices.end());
        ib.size = indices16.size() * sizeof(u16);
        ib.data = indices16.data();
    } else {
        ib.size = data.indices.size() * sizeof(u32);
        ib.data = data.indices.data();
    }

    const gfx::BufferHandle vertexBuffer = device_.createBuffer(vertexDesc(data));
    const gfx::BufferHandle indexBuffer = device_.createBuffer(ib);
    if (!vertexBuffer || !indexBuffer) {
        if (vertexBuffer) device_.destroyBuffer(vertexBuffer);
        if (indexBuffer) device_.destroyBuffer(indexBuffer);
        return nullptr;
    }

    auto mesh = std::make_shared<Mesh>(device_, vertexBuffer, indexBuffer, static_cast<u32>(data.indices.size()),
                                       use16 ? gfx::IndexType::U16 : gfx::IndexType::U32, data.bounds());
    if (keepCpuCopy) mesh->cpuData = std::make_shared<MeshData>(data);
    allMeshes_.push_back(mesh);
    if ((++registrations_ & 255u) == 0) pruneRegistry();
    return mesh;
}

// ------------------------------------------------------------------ audio

AudioClipPtr AssetManager::loadAudio(const std::string& path) {
    const auto it = audioCache_.find(path);
    if (it != audioCache_.end()) {
        if (AudioClipPtr cached = it->second.lock()) return cached;
    }
    std::vector<u8> bytes;
    if (!fs_.readFile(path, bytes)) {
        VAYU_LOGE("assets", "audio '%s' not found", path.c_str());
        return nullptr;
    }
    auto clip = std::make_shared<AudioClip>();
    std::string error;
    if (!decodeWav(bytes.data(), bytes.size(), *clip, &error)) {
        VAYU_LOGE("assets", "failed to decode audio '%s': %s", path.c_str(), error.c_str());
        return nullptr;
    }
    audioCache_[path] = clip;
    return clip;
}

// ------------------------------------------------------------------ maintenance

void AssetManager::pruneRegistry() {
    allTextures_.erase(std::remove_if(allTextures_.begin(), allTextures_.end(),
                                      [](const std::weak_ptr<Texture>& w) { return w.expired(); }),
                       allTextures_.end());
    allMeshes_.erase(std::remove_if(allMeshes_.begin(), allMeshes_.end(),
                                    [](const std::weak_ptr<Mesh>& w) { return w.expired(); }),
                     allMeshes_.end());
}

void AssetManager::collectGarbage() {
    auto sweep = [](auto& cache) {
        for (auto it = cache.begin(); it != cache.end();) {
            it = it->second.expired() ? cache.erase(it) : std::next(it);
        }
    };
    sweep(textureCache_);
    sweep(meshCache_);
    sweep(audioCache_);
    pruneRegistry();
}

void AssetManager::releaseAll() {
    textureCache_.clear();
    meshCache_.clear();
    audioCache_.clear();
    allTextures_.clear();
    allMeshes_.clear();
}

void AssetManager::reloadGraphics() {
    for (const std::weak_ptr<Texture>& weak : allTextures_) {
        const TexturePtr texture = weak.lock();
        if (!texture) continue;

        Image decoded;
        const u8* pixels = nullptr;
        if (!texture->pixels.empty()) {
            pixels = texture->pixels.data();
        } else if (!texture->sourcePath.empty() && decodeImageFile(texture->sourcePath, decoded) &&
                   decoded.width == texture->width() && decoded.height == texture->height()) {
            pixels = decoded.rgba.data();
        }
        if (!pixels) {
            VAYU_LOGW("assets", "cannot restore texture '%s' after context loss (no source)", texture->sourcePath.c_str());
            continue;
        }
        device_.restoreTexture(texture->handle(), describe(texture->options, texture->width(), texture->height(), pixels));
    }

    for (const std::weak_ptr<Mesh>& weak : allMeshes_) {
        const MeshPtr mesh = weak.lock();
        if (!mesh) continue;

        MeshData reloaded;
        const MeshData* data = mesh->cpuData.get();
        if (!data && !mesh->sourcePath.empty()) {
            std::string text;
            if (readTextFile(fs_, mesh->sourcePath, text) && parseObj(text, reloaded)) data = &reloaded;
        }
        if (!data) {
            VAYU_LOGW("assets", "cannot restore mesh '%s' after context loss (no source)", mesh->sourcePath.c_str());
            continue;
        }

        gfx::BufferDesc ib;
        ib.type = gfx::BufferType::Index;
        std::vector<u16> indices16;
        if (mesh->indexType() == gfx::IndexType::U16) {
            indices16.assign(data->indices.begin(), data->indices.end());
            ib.size = indices16.size() * sizeof(u16);
            ib.data = indices16.data();
        } else {
            ib.size = data->indices.size() * sizeof(u32);
            ib.data = data->indices.data();
        }
        device_.restoreBuffer(mesh->vertexBuffer(), vertexDesc(*data));
        device_.restoreBuffer(mesh->indexBuffer(), ib);
    }
}

}  // namespace vayu
