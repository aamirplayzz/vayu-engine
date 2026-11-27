#include "vayu/gfx/SoftwareDevice.h"

#include "vayu/core/Log.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace vayu::gfx {
namespace {

constexpr f32 kInv255 = 1.0f / 255.0f;
constexpr u32 kMaxTextureSize = 8192;

Vec4 unpackColor(u32 c) {
    return {(c & 0xFFu) * kInv255, ((c >> 8) & 0xFFu) * kInv255, ((c >> 16) & 0xFFu) * kInv255,
            ((c >> 24) & 0xFFu) * kInv255};
}

u32 packColor(const Vec4& c) {
    auto q = [](f32 v) { return static_cast<u32>(clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return q(c.x) | (q(c.y) << 8) | (q(c.z) << 16) | (q(c.w) << 24);
}

Vec4 mul(const Vec4& a, const Vec4& b) { return {a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w}; }

f32 readFloat(const u8* p) {
    f32 v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

const VertexAttribute* findAttribute(const VertexLayout& layout, u8 location) {
    for (u8 i = 0; i < layout.count; ++i) {
        if (layout.attributes[i].location == location) return &layout.attributes[i];
    }
    return nullptr;
}

/// Missing components follow the GL defaults (0, 0, 0, 1); a missing attribute yields `fallback`.
Vec4 fetchAttribute(const u8* vertex, const VertexAttribute* attr, const Vec4& fallback) {
    if (!attr) return fallback;
    const u8* p = vertex + attr->offset;
    switch (attr->format) {
        case VertexFormat::Float2: return {readFloat(p), readFloat(p + 4), 0.0f, 1.0f};
        case VertexFormat::Float3: return {readFloat(p), readFloat(p + 4), readFloat(p + 8), 1.0f};
        case VertexFormat::Float4: return {readFloat(p), readFloat(p + 4), readFloat(p + 8), readFloat(p + 12)};
        case VertexFormat::UByte4N: return {p[0] * kInv255, p[1] * kInv255, p[2] * kInv255, p[3] * kInv255};
    }
    return fallback;
}

u32 readIndex(const std::vector<u8>& bytes, IndexType type, u32 i) {
    if (type == IndexType::U16) {
        u16 v;
        std::memcpy(&v, bytes.data() + static_cast<usize>(i) * 2, sizeof v);
        return v;
    }
    u32 v;
    std::memcpy(&v, bytes.data() + static_cast<usize>(i) * 4, sizeof v);
    return v;
}

}  // namespace

SoftwareDevice::SoftwareDevice(u32 width, u32 height) {
    resizeTargets(width, height);
    viewport_ = IRect{0, 0, static_cast<i32>(width_), static_cast<i32>(height_)};
}

void SoftwareDevice::resizeTargets(u32 width, u32 height) {
    width_ = width;
    height_ = height;
    color_.assign(static_cast<usize>(width) * height, 0xFF000000u);
    depth_.assign(static_cast<usize>(width) * height, 1.0f);
}

// ------------------------------------------------------------------ resources

BufferHandle SoftwareDevice::createBuffer(const BufferDesc& desc) {
    const u32 id = buffers_.allocate();
    BufferObject* b = buffers_.get(id);
    b->desc = desc;
    b->desc.data = nullptr;
    b->bytes.assign(desc.size, 0);
    if (desc.data && desc.size > 0) std::memcpy(b->bytes.data(), desc.data, desc.size);
    return BufferHandle{id};
}

void SoftwareDevice::updateBuffer(BufferHandle buffer, usize offset, const void* data, usize size) {
    BufferObject* b = buffers_.get(buffer.id);
    if (!b || !data || offset > b->bytes.size() || size > b->bytes.size() - offset) {
        VAYU_LOGW("gfx", "SoftwareDevice::updateBuffer: invalid buffer or range");
        return;
    }
    std::memcpy(b->bytes.data() + offset, data, size);
}

void SoftwareDevice::destroyBuffer(BufferHandle buffer) { buffers_.release(buffer.id); }

TextureHandle SoftwareDevice::createTexture(const TextureDesc& desc) {
    if (desc.width == 0 || desc.height == 0 || desc.width > kMaxTextureSize || desc.height > kMaxTextureSize) {
        VAYU_LOGE("gfx", "SoftwareDevice::createTexture: invalid size %ux%u", desc.width, desc.height);
        return {};
    }
    const u32 id = textures_.allocate();
    TextureObject* t = textures_.get(id);
    t->width = desc.width;
    t->height = desc.height;
    t->filter = desc.filter;
    t->wrap = desc.wrap;
    t->texels.assign(static_cast<usize>(desc.width) * desc.height, 0u);
    if (desc.data) std::memcpy(t->texels.data(), desc.data, t->texels.size() * sizeof(u32));
    return TextureHandle{id};
}

void SoftwareDevice::destroyTexture(TextureHandle texture) { textures_.release(texture.id); }

ShaderHandle SoftwareDevice::createShader(const ShaderDesc& desc) {
    if (desc.builtin == BuiltinShader::None) {
        VAYU_LOGE("gfx", "SoftwareDevice cannot execute custom GLSL; use a built-in shader");
        return {};
    }
    const u32 id = shaders_.allocate();
    shaders_.get(id)->builtin = desc.builtin;
    return ShaderHandle{id};
}

void SoftwareDevice::destroyShader(ShaderHandle shader) { shaders_.release(shader.id); }

PipelineHandle SoftwareDevice::createPipeline(const PipelineDesc& desc) {
    const ShaderObject* shader = shaders_.get(desc.shader.id);
    if (!shader) {
        VAYU_LOGE("gfx", "SoftwareDevice::createPipeline: invalid shader");
        return {};
    }
    const BuiltinShader builtin = shader->builtin;
    const u32 id = pipelines_.allocate();
    PipelineObject* p = pipelines_.get(id);
    p->desc = desc;
    p->builtin = builtin;
    return PipelineHandle{id};
}

void SoftwareDevice::destroyPipeline(PipelineHandle pipeline) { pipelines_.release(pipeline.id); }

// ------------------------------------------------------------------ frame state

void SoftwareDevice::beginFrame(u32 width, u32 height) {
    if (width != width_ || height != height_) resizeTargets(width, height);
    viewport_ = IRect{0, 0, static_cast<i32>(width_), static_cast<i32>(height_)};
    scissorEnabled_ = false;
    boundPipeline_ = {};
    for (TextureHandle& t : boundTextures_) t = {};
    constants_ = DrawConstants{};
    stats_.drawCalls = 0;
    stats_.triangles = 0;
}

SoftwareDevice::PixelRect SoftwareDevice::scissorRegion() const {
    PixelRect r;
    const i32 top = static_cast<i32>(height_) - (scissor_.y + scissor_.h);
    r.x0 = std::max(scissor_.x, 0);
    r.x1 = std::min(scissor_.x + scissor_.w, static_cast<i32>(width_));
    r.y0 = std::max(top, 0);
    r.y1 = std::min(top + scissor_.h, static_cast<i32>(height_));
    return r;
}

SoftwareDevice::PixelRect SoftwareDevice::drawRegion() const {
    PixelRect r;
    const i32 top = static_cast<i32>(height_) - (viewport_.y + viewport_.h);
    r.x0 = std::max(viewport_.x, 0);
    r.x1 = std::min(viewport_.x + viewport_.w, static_cast<i32>(width_));
    r.y0 = std::max(top, 0);
    r.y1 = std::min(top + viewport_.h, static_cast<i32>(height_));
    if (scissorEnabled_) {
        const PixelRect s = scissorRegion();
        r.x0 = std::max(r.x0, s.x0);
        r.y0 = std::max(r.y0, s.y0);
        r.x1 = std::min(r.x1, s.x1);
        r.y1 = std::min(r.y1, s.y1);
    }
    return r;
}

void SoftwareDevice::clear(const ClearDesc& desc) {
    PixelRect r{0, 0, static_cast<i32>(width_), static_cast<i32>(height_)};  // like GL: honours scissor only
    if (scissorEnabled_) r = scissorRegion();
    const u32 packed = desc.color.pack();
    for (i32 y = r.y0; y < r.y1; ++y) {
        for (i32 x = r.x0; x < r.x1; ++x) {
            const usize idx = static_cast<usize>(y) * width_ + static_cast<usize>(x);
            if (desc.clearColor) color_[idx] = packed;
            if (desc.clearDepth) depth_[idx] = desc.depth;
        }
    }
}

void SoftwareDevice::setViewport(const IRect& rect) { viewport_ = rect; }

void SoftwareDevice::setScissor(bool enabled, const IRect& rect) {
    scissorEnabled_ = enabled;
    scissor_ = rect;
}

void SoftwareDevice::bindPipeline(PipelineHandle pipeline) { boundPipeline_ = pipeline; }

void SoftwareDevice::bindTexture(u32 slot, TextureHandle texture) {
    if (slot < kMaxTextureSlots) boundTextures_[slot] = texture;
}

void SoftwareDevice::setConstants(const DrawConstants& constants) { constants_ = constants; }

DeviceStats SoftwareDevice::stats() const {
    DeviceStats s = stats_;
    s.textures = static_cast<u32>(textures_.liveCount());
    s.buffers = static_cast<u32>(buffers_.liveCount());
    return s;
}

bool SoftwareDevice::readPixels(std::vector<u8>& rgbaTopDown, u32& width, u32& height) {
    width = width_;
    height = height_;
    rgbaTopDown.resize(color_.size() * 4);
    for (usize i = 0; i < color_.size(); ++i) {
        const u32 c = color_[i];
        rgbaTopDown[i * 4 + 0] = static_cast<u8>(c & 0xFFu);
        rgbaTopDown[i * 4 + 1] = static_cast<u8>((c >> 8) & 0xFFu);
        rgbaTopDown[i * 4 + 2] = static_cast<u8>((c >> 16) & 0xFFu);
        rgbaTopDown[i * 4 + 3] = 255;
    }
    return true;
}

// ------------------------------------------------------------------ drawing

bool SoftwareDevice::shadeVertex(const PipelineObject& pipe, const BufferObject& vb, u32 vertexIndex,
                                 ShadedVertex& out) const {
    const VertexLayout& layout = pipe.desc.layout;
    const usize offset = static_cast<usize>(vertexIndex) * layout.stride;
    if (layout.stride == 0 || offset + layout.stride > vb.bytes.size()) return false;
    const u8* v = vb.bytes.data() + offset;

    if (pipe.builtin == BuiltinShader::Sprite2D) {
        const Vec4 pos = fetchAttribute(v, findAttribute(layout, 0), Vec4{0, 0, 0, 1});
        const Vec4 uv = fetchAttribute(v, findAttribute(layout, 1), Vec4{0, 0, 0, 1});
        const Vec4 col = fetchAttribute(v, findAttribute(layout, 2), Vec4{1, 1, 1, 1});
        out.clip = constants_.mvp * Vec4{pos.x, pos.y, 0.0f, 1.0f};
        out.varying[0] = uv.x;
        out.varying[1] = uv.y;
        out.varying[2] = col.x;
        out.varying[3] = col.y;
        out.varying[4] = col.z;
        out.varying[5] = col.w;
    } else {  // Lit3D
        const Vec4 pos = fetchAttribute(v, findAttribute(layout, 0), Vec4{0, 0, 0, 1});
        const Vec4 nrm = fetchAttribute(v, findAttribute(layout, 1), Vec4{0, 1, 0, 0});
        const Vec4 uv = fetchAttribute(v, findAttribute(layout, 2), Vec4{0, 0, 0, 1});
        out.clip = constants_.mvp * Vec4{pos.x, pos.y, pos.z, 1.0f};
        const Vec3 n = constants_.model.transformDirection({nrm.x, nrm.y, nrm.z});
        out.varying[0] = uv.x;
        out.varying[1] = uv.y;
        out.varying[2] = n.x;
        out.varying[3] = n.y;
        out.varying[4] = n.z;
        out.varying[5] = 0.0f;
    }
    return true;
}

void SoftwareDevice::drawIndexed(BufferHandle vertices, BufferHandle indices, IndexType indexType, u32 indexCount,
                                 u32 firstIndex) {
    const PipelineObject* pipe = pipelines_.get(boundPipeline_.id);
    const BufferObject* vb = buffers_.get(vertices.id);
    const BufferObject* ib = buffers_.get(indices.id);
    if (!pipe || !vb || !ib || pipe->builtin == BuiltinShader::None) {
        VAYU_LOGW("gfx", "SoftwareDevice::drawIndexed: missing pipeline or buffer");
        return;
    }
    const usize indexSize = indexType == IndexType::U16 ? 2 : 4;
    const usize available = ib->bytes.size() / indexSize;
    if (firstIndex > available || indexCount > available - firstIndex) {
        VAYU_LOGW("gfx", "SoftwareDevice::drawIndexed: index range outside the index buffer");
        return;
    }

    ++stats_.drawCalls;
    for (u32 i = 0; i + 2 < indexCount; i += 3) {
        ShadedVertex tri[3];
        bool valid = true;
        for (u32 k = 0; k < 3 && valid; ++k) {
            valid = shadeVertex(*pipe, *vb, readIndex(ib->bytes, indexType, firstIndex + i + k), tri[k]);
        }
        if (!valid) continue;
        ++stats_.triangles;
        drawTriangle(*pipe, tri);
    }
}

void SoftwareDevice::drawTriangle(const PipelineObject& pipe, const ShadedVertex tri[3]) {
    // Clip against the near plane (z >= -w). The remaining planes are handled by the pixel bounds.
    ShadedVertex poly[4];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const ShadedVertex& a = tri[i];
        const ShadedVertex& b = tri[(i + 1) % 3];
        const f32 da = a.clip.z + a.clip.w;
        const f32 db = b.clip.z + b.clip.w;
        if (da >= 0.0f) poly[count++] = a;
        if ((da >= 0.0f) != (db >= 0.0f)) {
            const f32 t = da / (da - db);
            ShadedVertex v;
            v.clip = a.clip + (b.clip - a.clip) * t;
            for (int k = 0; k < 6; ++k) v.varying[k] = a.varying[k] + (b.varying[k] - a.varying[k]) * t;
            poly[count++] = v;
        }
    }
    for (int i = 1; i + 1 < count; ++i) rasterize(pipe, poly[0], poly[i], poly[i + 1]);
}

void SoftwareDevice::rasterize(const PipelineObject& pipe, const ShadedVertex& a, const ShadedVertex& b,
                               const ShadedVertex& c) {
    const ShadedVertex* in[3] = {&a, &b, &c};
    ScreenVertex s[3];
    const f32 viewportTop = static_cast<f32>(static_cast<i32>(height_) - viewport_.y - viewport_.h);

    for (int k = 0; k < 3; ++k) {
        const f32 w = in[k]->clip.w;
        if (!(w > 1e-8f)) return;
        const f32 invW = 1.0f / w;
        const f32 ndcX = in[k]->clip.x * invW;
        const f32 ndcY = in[k]->clip.y * invW;
        const f32 ndcZ = in[k]->clip.z * invW;
        s[k].x = static_cast<f32>(viewport_.x) + (ndcX * 0.5f + 0.5f) * static_cast<f32>(viewport_.w);
        s[k].y = viewportTop + (0.5f - ndcY * 0.5f) * static_cast<f32>(viewport_.h);
        s[k].z = ndcZ * 0.5f + 0.5f;
        s[k].invW = invW;
        for (int i = 0; i < 6; ++i) s[k].varying[i] = in[k]->varying[i];
    }

    // Signed area in top-down pixel space: counter-clockwise (in NDC) triangles are negative here.
    f32 area = (s[1].x - s[0].x) * (s[2].y - s[0].y) - (s[2].x - s[0].x) * (s[1].y - s[0].y);
    if (!(area != 0.0f) || !std::isfinite(area)) return;
    const bool frontFacing = area < 0.0f;
    if (pipe.desc.cull == CullMode::Back && !frontFacing) return;
    if (pipe.desc.cull == CullMode::Front && frontFacing) return;
    if (area < 0.0f) {  // orient so all edge functions are positive inside the triangle
        std::swap(s[1], s[2]);
        area = -area;
    }

    const PixelRect region = drawRegion();
    const f32 minX = std::min({s[0].x, s[1].x, s[2].x});
    const f32 maxX = std::max({s[0].x, s[1].x, s[2].x});
    const f32 minY = std::min({s[0].y, s[1].y, s[2].y});
    const f32 maxY = std::max({s[0].y, s[1].y, s[2].y});
    if (maxX < static_cast<f32>(region.x0) || minX > static_cast<f32>(region.x1) || maxY < static_cast<f32>(region.y0) ||
        minY > static_cast<f32>(region.y1)) {
        return;
    }
    const i32 x0 = std::max(region.x0, static_cast<i32>(std::floor(std::max(minX, -1.0e6f))));
    const i32 x1 = std::min(region.x1, static_cast<i32>(std::ceil(std::min(maxX, 1.0e6f))));
    const i32 y0 = std::max(region.y0, static_cast<i32>(std::floor(std::max(minY, -1.0e6f))));
    const i32 y1 = std::min(region.y1, static_cast<i32>(std::ceil(std::min(maxY, 1.0e6f))));

    auto edge = [](const ScreenVertex& p, const ScreenVertex& q, f32 px, f32 py) {
        return (q.x - p.x) * (py - p.y) - (q.y - p.y) * (px - p.x);
    };
    // Top-left fill rule so shared edges are drawn exactly once (matters for blending).
    auto topLeft = [](const ScreenVertex& p, const ScreenVertex& q) {
        const f32 dx = q.x - p.x;
        const f32 dy = q.y - p.y;
        return dy < 0.0f || (dy == 0.0f && dx > 0.0f);
    };
    const bool tl0 = topLeft(s[1], s[2]);
    const bool tl1 = topLeft(s[2], s[0]);
    const bool tl2 = topLeft(s[0], s[1]);
    const f32 invArea = 1.0f / area;

    for (i32 y = y0; y < y1; ++y) {
        for (i32 x = x0; x < x1; ++x) {
            const f32 px = static_cast<f32>(x) + 0.5f;
            const f32 py = static_cast<f32>(y) + 0.5f;
            const f32 e0 = edge(s[1], s[2], px, py);
            const f32 e1 = edge(s[2], s[0], px, py);
            const f32 e2 = edge(s[0], s[1], px, py);
            if (!(e0 > 0.0f || (e0 == 0.0f && tl0))) continue;
            if (!(e1 > 0.0f || (e1 == 0.0f && tl1))) continue;
            if (!(e2 > 0.0f || (e2 == 0.0f && tl2))) continue;

            const f32 l0 = e0 * invArea;
            const f32 l1 = e1 * invArea;
            const f32 l2 = e2 * invArea;
            const f32 z = l0 * s[0].z + l1 * s[1].z + l2 * s[2].z;
            if (z < 0.0f || z > 1.0f) continue;

            const usize idx = static_cast<usize>(y) * width_ + static_cast<usize>(x);
            if (pipe.desc.depthTest && !(z < depth_[idx])) continue;

            // Perspective-correct interpolation of the varyings.
            const f32 p0 = l0 * s[0].invW;
            const f32 p1 = l1 * s[1].invW;
            const f32 p2 = l2 * s[2].invW;
            const f32 norm = 1.0f / (p0 + p1 + p2);
            f32 varying[6];
            for (int k = 0; k < 6; ++k) {
                varying[k] = (p0 * s[0].varying[k] + p1 * s[1].varying[k] + p2 * s[2].varying[k]) * norm;
            }

            const Vec4 src = shadeFragment(pipe, varying);
            const Vec4 dst = unpackColor(color_[idx]);
            Vec4 out = src;
            if (pipe.desc.blend == BlendMode::Alpha) {
                const f32 inv = 1.0f - src.w;
                out = {src.x * src.w + dst.x * inv, src.y * src.w + dst.y * inv, src.z * src.w + dst.z * inv,
                       src.w + dst.w * inv};
            } else if (pipe.desc.blend == BlendMode::Additive) {
                out = {src.x * src.w + dst.x, src.y * src.w + dst.y, src.z * src.w + dst.z, dst.w};
            }
            color_[idx] = packColor(out);
            if (pipe.desc.depthWrite) depth_[idx] = z;
        }
    }
}

Vec4 SoftwareDevice::shadeFragment(const PipelineObject& pipe, const f32* varying) const {
    // An unbound sampler reads as opaque black, like an incomplete texture on a GPU.
    const TextureObject* tex = textures_.get(boundTextures_[0].id);
    const Vec4 texel = tex ? sampleTexture(*tex, varying[0], varying[1]) : Vec4{0, 0, 0, 1};

    if (pipe.builtin == BuiltinShader::Sprite2D) {
        const Vec4 vertexColor{varying[2], varying[3], varying[4], varying[5]};
        return mul(mul(texel, vertexColor), constants_.tint);
    }

    const Vec3 n = Vec3{varying[2], varying[3], varying[4]}.normalized();
    const Vec3 toLight = -constants_.lightDir.xyz().normalized();
    const f32 ndl = std::max(dot(n, toLight), 0.0f);
    const Vec4 albedo = mul(texel, constants_.tint);
    const Vec3 ambient = constants_.ambient.xyz();
    const Vec3 lightColor = constants_.lightColor.xyz();
    return {albedo.x * (ambient.x + lightColor.x * ndl), albedo.y * (ambient.y + lightColor.y * ndl),
            albedo.z * (ambient.z + lightColor.z * ndl), albedo.w};
}

Vec4 SoftwareDevice::sampleTexture(const TextureObject& t, f32 u, f32 v) {
    if (!std::isfinite(u)) u = 0.0f;
    if (!std::isfinite(v)) v = 0.0f;
    const i32 w = static_cast<i32>(t.width);
    const i32 h = static_cast<i32>(t.height);

    if (t.wrap == WrapMode::Repeat) {
        u -= std::floor(u);
        v -= std::floor(v);
    } else {
        u = clamp(u, 0.0f, 1.0f);
        v = clamp(v, 0.0f, 1.0f);
    }

    auto wrapIndex = [&](i32 i, i32 n) {
        if (t.wrap == WrapMode::Repeat) {
            i %= n;
            return i < 0 ? i + n : i;
        }
        return clamp(i, 0, n - 1);
    };
    auto texel = [&](i32 x, i32 y) {
        return unpackColor(t.texels[static_cast<usize>(wrapIndex(y, h)) * t.width + static_cast<usize>(wrapIndex(x, w))]);
    };

    if (t.filter == FilterMode::Nearest) {
        return texel(static_cast<i32>(u * static_cast<f32>(w)), static_cast<i32>(v * static_cast<f32>(h)));
    }

    const f32 fx = u * static_cast<f32>(w) - 0.5f;
    const f32 fy = v * static_cast<f32>(h) - 0.5f;
    const i32 ix = static_cast<i32>(std::floor(fx));
    const i32 iy = static_cast<i32>(std::floor(fy));
    const f32 tx = fx - static_cast<f32>(ix);
    const f32 ty = fy - static_cast<f32>(iy);
    const Vec4 top = texel(ix, iy) * (1.0f - tx) + texel(ix + 1, iy) * tx;
    const Vec4 bottom = texel(ix, iy + 1) * (1.0f - tx) + texel(ix + 1, iy + 1) * tx;
    return top * (1.0f - ty) + bottom * ty;
}

}  // namespace vayu::gfx
