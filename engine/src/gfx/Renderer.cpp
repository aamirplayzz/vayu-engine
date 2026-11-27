#include "vayu/gfx/Renderer.h"

#include "vayu/core/Log.h"
#include "vayu/gfx/DebugFont.h"
#include "vayu/gfx/ShaderSources.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace vayu {
namespace {

std::vector<u32> buildFontAtlas() {
    using namespace gfx::debugfont;
    std::vector<u32> pixels(static_cast<usize>(kAtlasWidth) * kAtlasHeight, 0x00FFFFFFu);  // white, transparent
    for (int g = 0; g < kGlyphCount; ++g) {
        const u32 col = static_cast<u32>(g) % kAtlasColumns;
        const u32 row = static_cast<u32>(g) / kAtlasColumns;
        const u16 bits = kGlyphs[g];
        for (u32 y = 0; y < kGlyphHeight; ++y) {
            for (u32 x = 0; x < kGlyphWidth; ++x) {
                const u32 shift = (kGlyphHeight - 1 - y) * 3 + (kGlyphWidth - 1 - x);
                if ((bits >> shift) & 1u) {
                    pixels[static_cast<usize>(row * kCellHeight + y) * kAtlasWidth + col * kCellWidth + x] = 0xFFFFFFFFu;
                }
            }
        }
    }
    return pixels;
}

Vec4 toVec4(const Color& c) { return {c.r, c.g, c.b, c.a}; }

}  // namespace

Renderer::Renderer(gfx::GraphicsDevice& device) : device_(device) { batchVertices_.resize(kMaxBatchSprites * 4); }

Renderer::~Renderer() { shutdown(); }

bool Renderer::init() {
    if (initialized_) return true;
    using namespace gfx;

    ShaderDesc sprite;
    sprite.builtin = BuiltinShader::Sprite2D;
    sprite.vertexSource = shaders::kSprite2DVertex;
    sprite.fragmentSource = shaders::kSprite2DFragment;
    ShaderDesc lit;
    lit.builtin = BuiltinShader::Lit3D;
    lit.vertexSource = shaders::kLit3DVertex;
    lit.fragmentSource = shaders::kLit3DFragment;
    spriteShader_ = device_.createShader(sprite);
    litShader_ = device_.createShader(lit);

    PipelineDesc pd;
    pd.shader = spriteShader_;
    pd.layout = vertex2DLayout();
    pd.blend = BlendMode::Alpha;
    pipelineSpriteAlpha_ = device_.createPipeline(pd);
    pd.blend = BlendMode::Additive;
    pipelineSpriteAdditive_ = device_.createPipeline(pd);

    PipelineDesc ld;
    ld.shader = litShader_;
    ld.layout = vertex3DLayout();
    ld.cull = CullMode::Back;
    ld.depthTest = true;
    ld.depthWrite = true;
    ld.blend = BlendMode::Opaque;
    pipelineLitOpaque_ = device_.createPipeline(ld);
    ld.blend = BlendMode::Alpha;
    ld.depthWrite = false;
    pipelineLitAlpha_ = device_.createPipeline(ld);

    createGpuResources(false);

    const bool ok = spriteShader_ && litShader_ && pipelineSpriteAlpha_ && pipelineSpriteAdditive_ &&
                    pipelineLitOpaque_ && pipelineLitAlpha_ && spriteVB_ && spriteIB_ && whiteTexture_ && fontTexture_;
    if (!ok) {
        VAYU_LOGE("render", "failed to create the renderer's GPU resources");
        shutdown();
        return false;
    }
    initialized_ = true;
    return true;
}

void Renderer::createGpuResources(bool restore) {
    using namespace gfx;

    BufferDesc vb;
    vb.type = BufferType::Vertex;
    vb.usage = BufferUsage::Dynamic;
    vb.size = static_cast<usize>(kMaxBatchSprites) * 4 * sizeof(Vertex2D);

    if (quadIndices_.empty()) {
        quadIndices_.resize(static_cast<usize>(kMaxBatchSprites) * 6);
        for (u32 i = 0; i < kMaxBatchSprites; ++i) {
            const u16 base = static_cast<u16>(i * 4);
            u16* q = &quadIndices_[static_cast<usize>(i) * 6];
            q[0] = base;
            q[1] = static_cast<u16>(base + 1);
            q[2] = static_cast<u16>(base + 2);
            q[3] = base;
            q[4] = static_cast<u16>(base + 2);
            q[5] = static_cast<u16>(base + 3);
        }
    }
    BufferDesc ib;
    ib.type = BufferType::Index;
    ib.usage = BufferUsage::Static;
    ib.size = quadIndices_.size() * sizeof(u16);
    ib.data = quadIndices_.data();

    static const u32 kWhitePixel = 0xFFFFFFFFu;
    TextureDesc white;
    white.width = 1;
    white.height = 1;
    white.filter = FilterMode::Nearest;
    white.data = &kWhitePixel;

    if (fontPixels_.empty()) fontPixels_ = buildFontAtlas();
    TextureDesc font;
    font.width = debugfont::kAtlasWidth;
    font.height = debugfont::kAtlasHeight;
    font.filter = FilterMode::Nearest;
    font.data = fontPixels_.data();

    if (restore) {
        device_.restoreBuffer(spriteVB_, vb);
        device_.restoreBuffer(spriteIB_, ib);
        device_.restoreTexture(whiteTexture_, white);
        device_.restoreTexture(fontTexture_, font);
    } else {
        spriteVB_ = device_.createBuffer(vb);
        spriteIB_ = device_.createBuffer(ib);
        whiteTexture_ = device_.createTexture(white);
        fontTexture_ = device_.createTexture(font);
    }
}

void Renderer::recreateResources() {
    if (initialized_) createGpuResources(true);
}

void Renderer::shutdown() {
    if (spriteVB_) device_.destroyBuffer(spriteVB_);
    if (spriteIB_) device_.destroyBuffer(spriteIB_);
    if (whiteTexture_) device_.destroyTexture(whiteTexture_);
    if (fontTexture_) device_.destroyTexture(fontTexture_);
    if (pipelineSpriteAlpha_) device_.destroyPipeline(pipelineSpriteAlpha_);
    if (pipelineSpriteAdditive_) device_.destroyPipeline(pipelineSpriteAdditive_);
    if (pipelineLitOpaque_) device_.destroyPipeline(pipelineLitOpaque_);
    if (pipelineLitAlpha_) device_.destroyPipeline(pipelineLitAlpha_);
    if (spriteShader_) device_.destroyShader(spriteShader_);
    if (litShader_) device_.destroyShader(litShader_);
    spriteVB_ = {};
    spriteIB_ = {};
    whiteTexture_ = {};
    fontTexture_ = {};
    pipelineSpriteAlpha_ = {};
    pipelineSpriteAdditive_ = {};
    pipelineLitOpaque_ = {};
    pipelineLitAlpha_ = {};
    spriteShader_ = {};
    litShader_ = {};
    initialized_ = false;
}

u32 Renderer::textureIdOf(const Texture* texture) const {
    return texture ? texture->handle().id : whiteTexture_.id;
}

// ------------------------------------------------------------------ frame

void Renderer::beginFrame(u32 widthPx, u32 heightPx, const Color& clearColor) {
    width_ = widthPx;
    height_ = heightPx;
    device_.beginFrame(widthPx, heightPx);
    gfx::ClearDesc clear;
    clear.color = clearColor;
    device_.clear(clear);
    device_.setViewport(gfx::IRect{0, 0, static_cast<i32>(widthPx), static_cast<i32>(heightPx)});

    sprites_.clear();
    overlay_.clear();
    meshes_.clear();
    stats_ = RenderStats{};
    setCamera(Camera2D{});
    setCamera(Camera3D{});
}

void Renderer::setCamera(const Camera2D& camera) {
    camera2D_ = camera;
    camera2D_.aspect = aspect();
    viewProj2D_ = camera2D_.viewProjection();
    cullBounds_ = camera2D_.visibleBounds();
}

void Renderer::setCamera(const Camera3D& camera) {
    camera3D_ = camera;
    camera3D_.aspect = aspect();
    view3D_ = camera3D_.view();
    viewProj3D_ = camera3D_.projection() * view3D_;
    frustum_ = Frustum::fromViewProjection(viewProj3D_);
}

// ------------------------------------------------------------------ submission

void Renderer::drawSprite(const SpriteDraw& s) {
    ++stats_.spritesSubmitted;
    if (!cullBounds_.expanded(s.size.length()).contains(s.position)) {
        ++stats_.spritesCulled;
        return;
    }

    const f32 x0 = -s.pivot.x * s.size.x;
    const f32 x1 = (1.0f - s.pivot.x) * s.size.x;
    const f32 y0 = -s.pivot.y * s.size.y;
    const f32 y1 = (1.0f - s.pivot.y) * s.size.y;
    f32 u0 = s.uv.x, u1 = s.uv.x + s.uv.w;
    f32 v0 = s.uv.y, v1 = s.uv.y + s.uv.h;
    if (s.flipX) std::swap(u0, u1);
    if (s.flipY) std::swap(v0, v1);

    const f32 c = std::cos(s.rotation);
    const f32 sn = std::sin(s.rotation);
    auto place = [&](f32 lx, f32 ly) {
        return Vec2{s.position.x + lx * c - ly * sn, s.position.y + lx * sn + ly * c};
    };
    const Vec2 p0 = place(x0, y0), p1 = place(x1, y0), p2 = place(x1, y1), p3 = place(x0, y1);
    const u32 color = s.color.pack();

    QueuedSprite q;
    q.layer = s.layer;
    q.textureId = textureIdOf(s.texture);
    q.blend = static_cast<u8>(s.blend);
    q.v[0] = {p0.x, p0.y, u0, v1, color};  // bottom-left
    q.v[1] = {p1.x, p1.y, u1, v1, color};  // bottom-right
    q.v[2] = {p2.x, p2.y, u1, v0, color};  // top-right
    q.v[3] = {p3.x, p3.y, u0, v0, color};  // top-left
    sprites_.push_back(q);
}

void Renderer::drawQuad(Vec2 center, Vec2 size, f32 rotation, const Color& color, i32 layer) {
    SpriteDraw s;
    s.position = center;
    s.size = size;
    s.rotation = rotation;
    s.color = color;
    s.layer = layer;
    drawSprite(s);
}

void Renderer::drawLine(Vec2 a, Vec2 b, f32 thickness, const Color& color, i32 layer) {
    const Vec2 d = b - a;
    drawQuad((a + b) * 0.5f, {d.length(), thickness}, std::atan2(d.y, d.x), color, layer);
}

void Renderer::drawMesh(const MeshDraw& d) {
    if (!d.mesh) return;
    ++stats_.meshesSubmitted;

    const AABB& box = d.mesh->bounds();
    const Vec3 center = d.model.transformPoint(box.valid() ? box.center() : Vec3{});
    if (box.valid()) {
        const Vec3 ax{d.model.m[0], d.model.m[1], d.model.m[2]};
        const Vec3 ay{d.model.m[4], d.model.m[5], d.model.m[6]};
        const Vec3 az{d.model.m[8], d.model.m[9], d.model.m[10]};
        const f32 maxScale = std::max({ax.length(), ay.length(), az.length()});
        if (!frustum_.intersects(Sphere{center, box.extents().length() * maxScale})) {
            ++stats_.meshesCulled;
            return;
        }
    }

    QueuedMesh q;
    q.mesh = d.mesh;
    q.textureId = textureIdOf(d.texture);
    q.model = d.model;
    q.tint = d.tint;
    q.blended = d.tint.a < 0.999f;
    q.viewDepth = view3D_.transformPoint(center).z;  // more negative = farther away
    meshes_.push_back(q);
}

void Renderer::pushScreenQuad(u32 textureId, f32 x, f32 y, f32 w, f32 h, const Rect& uv, const Color& color) {
    const u32 packed = color.pack();
    QueuedSprite q;
    q.textureId = textureId;
    q.v[0] = {x, y, uv.x, uv.y, packed};
    q.v[1] = {x + w, y, uv.x + uv.w, uv.y, packed};
    q.v[2] = {x + w, y + h, uv.x + uv.w, uv.y + uv.h, packed};
    q.v[3] = {x, y + h, uv.x, uv.y + uv.h, packed};
    overlay_.push_back(q);
}

void Renderer::drawScreenQuad(Vec2 topLeft, Vec2 size, const Color& color) {
    pushScreenQuad(whiteTexture_.id, topLeft.x, topLeft.y, size.x, size.y, Rect{0, 0, 1, 1}, color);
}

void Renderer::drawScreenText(const std::string& text, Vec2 topLeft, f32 pixelScale, const Color& color) {
    using namespace gfx::debugfont;
    f32 x = topLeft.x;
    f32 y = topLeft.y;
    for (const char ch : text) {
        if (ch == '\n') {
            x = topLeft.x;
            y += static_cast<f32>(kCellHeight) * pixelScale;
            continue;
        }
        const int glyph = glyphIndex(ch);
        if (glyph >= 0) {
            const u32 col = static_cast<u32>(glyph) % kAtlasColumns;
            const u32 row = static_cast<u32>(glyph) / kAtlasColumns;
            const Rect uv{static_cast<f32>(col * kCellWidth) / static_cast<f32>(kAtlasWidth),
                          static_cast<f32>(row * kCellHeight) / static_cast<f32>(kAtlasHeight),
                          static_cast<f32>(kGlyphWidth) / static_cast<f32>(kAtlasWidth),
                          static_cast<f32>(kGlyphHeight) / static_cast<f32>(kAtlasHeight)};
            pushScreenQuad(fontTexture_.id, x, y, static_cast<f32>(kGlyphWidth) * pixelScale,
                           static_cast<f32>(kGlyphHeight) * pixelScale, uv, color);
        }
        x += static_cast<f32>(kCellWidth) * pixelScale;
    }
}

Vec2 Renderer::measureText(const std::string& text, f32 pixelScale) const {
    using namespace gfx::debugfont;
    u32 widest = 0;
    u32 current = 0;
    u32 lines = 1;
    for (const char ch : text) {
        if (ch == '\n') {
            widest = std::max(widest, current);
            current = 0;
            ++lines;
        } else {
            ++current;
        }
    }
    widest = std::max(widest, current);
    if (widest == 0) return {0.0f, 0.0f};
    return {static_cast<f32>(widest * kCellWidth - 1) * pixelScale, static_cast<f32>(lines * kCellHeight - 1) * pixelScale};
}

// ------------------------------------------------------------------ drawing

void Renderer::endFrame() {
    drawMeshes();
    drawSpriteList(sprites_, true, viewProj2D_);
    const f32 w = static_cast<f32>(width_);
    const f32 h = static_cast<f32>(height_);
    drawSpriteList(overlay_, false, Mat4::ortho(0.0f, w, h, 0.0f, -1.0f, 1.0f));
    device_.endFrame();

    const gfx::DeviceStats ds = device_.stats();
    stats_.drawCalls = ds.drawCalls;
    stats_.triangles = ds.triangles;
}

void Renderer::drawMeshes() {
    if (meshes_.empty()) return;

    meshOrder_.clear();
    for (const QueuedMesh& m : meshes_) {
        if (!m.blended) meshOrder_.push_back(&m);
    }
    // Opaque: group by mesh and texture to minimise state changes.
    std::sort(meshOrder_.begin(), meshOrder_.end(), [](const QueuedMesh* a, const QueuedMesh* b) {
        if (a->mesh != b->mesh) return std::less<const Mesh*>()(a->mesh, b->mesh);
        return a->textureId < b->textureId;
    });
    const auto opaqueEnd = static_cast<std::ptrdiff_t>(meshOrder_.size());
    for (const QueuedMesh& m : meshes_) {
        if (m.blended) meshOrder_.push_back(&m);
    }
    // Transparent: farthest first.
    std::sort(meshOrder_.begin() + opaqueEnd, meshOrder_.end(),
              [](const QueuedMesh* a, const QueuedMesh* b) { return a->viewDepth < b->viewDepth; });

    for (const QueuedMesh* m : meshOrder_) {
        device_.bindPipeline(m->blended ? pipelineLitAlpha_ : pipelineLitOpaque_);
        device_.bindTexture(0, gfx::TextureHandle{m->textureId});

        gfx::DrawConstants dc;
        dc.mvp = viewProj3D_ * m->model;
        dc.model = m->model;
        dc.tint = toVec4(m->tint);
        dc.lightDir = Vec4{light_.direction, 0.0f};
        dc.lightColor = toVec4(light_.color);
        dc.ambient = toVec4(light_.ambient);
        device_.setConstants(dc);
        device_.drawIndexed(m->mesh->vertexBuffer(), m->mesh->indexBuffer(), m->mesh->indexType(),
                            m->mesh->indexCount(), 0);
    }
}

void Renderer::drawSpriteList(std::vector<QueuedSprite>& list, bool sortByLayer, const Mat4& viewProjection) {
    if (list.empty()) return;
    if (sortByLayer) {
        std::stable_sort(list.begin(), list.end(),
                         [](const QueuedSprite& a, const QueuedSprite& b) { return a.layer < b.layer; });
    }

    gfx::DrawConstants dc;
    dc.mvp = viewProjection;
    device_.setConstants(dc);

    batchCount_ = 0;
    for (const QueuedSprite& s : list) {
        const bool stateChanged = batchCount_ > 0 && (s.textureId != batchTexture_ || s.blend != batchBlend_);
        if (stateChanged || batchCount_ == kMaxBatchSprites) flushBatch();
        if (batchCount_ == 0) {
            batchTexture_ = s.textureId;
            batchBlend_ = s.blend;
        }
        gfx::Vertex2D* dst = &batchVertices_[static_cast<usize>(batchCount_) * 4];
        for (int i = 0; i < 4; ++i) dst[i] = s.v[i];
        ++batchCount_;
    }
    flushBatch();
}

void Renderer::flushBatch() {
    if (batchCount_ == 0) return;
    device_.bindPipeline(batchBlend_ == static_cast<u8>(SpriteBlend::Additive) ? pipelineSpriteAdditive_
                                                                             : pipelineSpriteAlpha_);
    device_.bindTexture(0, gfx::TextureHandle{batchTexture_});
    device_.updateBuffer(spriteVB_, 0, batchVertices_.data(), static_cast<usize>(batchCount_) * 4 * sizeof(gfx::Vertex2D));
    device_.drawIndexed(spriteVB_, spriteIB_, gfx::IndexType::U16, batchCount_ * 6, 0);
    batchCount_ = 0;
}

}  // namespace vayu
