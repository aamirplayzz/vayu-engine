#include "vayu/gfx/GLES3Device.h"

#include "vayu/core/Log.h"
#include "vayu/gfx/ShaderSources.h"

#include <GLES3/gl3.h>

#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace vayu::gfx {

namespace {

const void* bufferOffset(usize bytes) { return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(bytes)); }

const char* builtinVertexSource(BuiltinShader b) {
    switch (b) {
        case BuiltinShader::Sprite2D: return shaders::kSprite2DVertex;
        case BuiltinShader::Lit3D: return shaders::kLit3DVertex;
        default: return nullptr;
    }
}

const char* builtinFragmentSource(BuiltinShader b) {
    switch (b) {
        case BuiltinShader::Sprite2D: return shaders::kSprite2DFragment;
        case BuiltinShader::Lit3D: return shaders::kLit3DFragment;
        default: return nullptr;
    }
}

GLuint compileStage(GLenum type, const std::string& source) {
    const GLuint shader = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint length = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> log(static_cast<usize>(length > 1 ? length : 1), 0);
        glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
        VAYU_LOGE("gles3", "%s shader failed to compile: %s", type == GL_VERTEX_SHADER ? "vertex" : "fragment",
                  log.data());
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

}  // namespace

GLES3Device::GLES3Device() = default;

GLES3Device::~GLES3Device() {
    if (!contextValid_) return;
    buffers_.forEach([](u32, BufferObject& b) {
        if (b.gl) glDeleteBuffers(1, &b.gl);
    });
    textures_.forEach([](u32, TextureObject& t) {
        if (t.gl) glDeleteTextures(1, &t.gl);
    });
    shaders_.forEach([](u32, ShaderObject& s) {
        if (s.program) glDeleteProgram(s.program);
    });
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

bool GLES3Device::initialize() {
    const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    if (!version) {
        VAYU_LOGE("gles3", "no OpenGL ES context is current");
        return false;
    }
    if (!std::strstr(version, "OpenGL ES 3")) {
        VAYU_LOGE("gles3", "OpenGL ES 3.0 is required but the context reports '%s'", version);
        return false;
    }
    const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    driverInfo_ = std::string(renderer ? renderer : "unknown renderer") + " / " + version;
    while (glGetError() != GL_NO_ERROR) {  // errors left behind by the host are not ours
    }

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    enabledAttributes_ = 0;
    contextValid_ = true;
    VAYU_LOGI("gles3", "%s", driverInfo_.c_str());
    return true;
}

void GLES3Device::invalidate() {
    buffers_.forEach([](u32, BufferObject& b) { b.gl = 0; });
    textures_.forEach([](u32, TextureObject& t) { t.gl = 0; });
    shaders_.forEach([](u32, ShaderObject& s) { s.program = 0; });
    vao_ = 0;
    boundPipeline_ = {};
    enabledAttributes_ = 0;
    constantsDirty_ = true;
    contextValid_ = false;
}

void GLES3Device::onContextLost() {
    invalidate();
    if (!initialize()) {
        VAYU_LOGE("gles3", "cannot rebuild the device: no usable context");
        return;
    }
    shaders_.forEach([this](u32, ShaderObject& s) {
        if (!linkProgram(s)) VAYU_LOGE("gles3", "a shader could not be rebuilt after the context was recreated");
    });
}

// ------------------------------------------------------------------ buffers

void GLES3Device::createGlBuffer(BufferObject& object, const BufferDesc& desc) {
    glGenBuffers(1, &object.gl);
    // COPY_WRITE_BUFFER keeps the vertex array object's element-buffer binding untouched.
    glBindBuffer(GL_COPY_WRITE_BUFFER, object.gl);
    glBufferData(GL_COPY_WRITE_BUFFER, static_cast<GLsizeiptr>(desc.size), desc.data,
                 desc.usage == BufferUsage::Dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
    glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
}

BufferHandle GLES3Device::createBuffer(const BufferDesc& desc) {
    if (desc.size == 0) return {};
    const u32 id = buffers_.allocate();
    BufferObject* object = buffers_.get(id);
    object->type = desc.type;
    object->usage = desc.usage;
    object->size = desc.size;
    createGlBuffer(*object, desc);
    return BufferHandle{id};
}

bool GLES3Device::restoreBuffer(BufferHandle buffer, const BufferDesc& desc) {
    BufferObject* object = buffers_.get(buffer.id);
    if (!object || desc.size == 0) return false;
    if (object->gl) glDeleteBuffers(1, &object->gl);
    object->type = desc.type;
    object->usage = desc.usage;
    object->size = desc.size;
    createGlBuffer(*object, desc);
    return true;
}

void GLES3Device::updateBuffer(BufferHandle buffer, usize offset, const void* data, usize size) {
    BufferObject* object = buffers_.get(buffer.id);
    if (!object || !object->gl || !data || size == 0 || offset + size > object->size) return;
    glBindBuffer(GL_COPY_WRITE_BUFFER, object->gl);
    if (object->usage == BufferUsage::Dynamic && offset == 0) {
        // Orphan the old storage so the GPU never has to wait for draws that still read it.
        glBufferData(GL_COPY_WRITE_BUFFER, static_cast<GLsizeiptr>(object->size), nullptr, GL_DYNAMIC_DRAW);
    }
    glBufferSubData(GL_COPY_WRITE_BUFFER, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size), data);
    glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
}

void GLES3Device::destroyBuffer(BufferHandle buffer) {
    BufferObject* object = buffers_.get(buffer.id);
    if (!object) return;
    if (object->gl && contextValid_) glDeleteBuffers(1, &object->gl);
    buffers_.release(buffer.id);
}

// ------------------------------------------------------------------ textures

void GLES3Device::createGlTexture(TextureObject& object, const TextureDesc& desc) {
    glGenTextures(1, &object.gl);
    glBindTexture(GL_TEXTURE_2D, object.gl);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(desc.width), static_cast<GLsizei>(desc.height), 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, desc.data);

    const bool linear = desc.filter == FilterMode::Linear;
    GLint minFilter = linear ? GL_LINEAR : GL_NEAREST;
    if (desc.generateMipmaps && desc.data) {
        glGenerateMipmap(GL_TEXTURE_2D);
        minFilter = linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    const GLint wrap = desc.wrap == WrapMode::Repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glBindTexture(GL_TEXTURE_2D, 0);
}

TextureHandle GLES3Device::createTexture(const TextureDesc& desc) {
    if (desc.width == 0 || desc.height == 0) return {};
    const u32 id = textures_.allocate();
    TextureObject* object = textures_.get(id);
    object->width = desc.width;
    object->height = desc.height;
    createGlTexture(*object, desc);
    return TextureHandle{id};
}

bool GLES3Device::restoreTexture(TextureHandle texture, const TextureDesc& desc) {
    TextureObject* object = textures_.get(texture.id);
    if (!object || desc.width == 0 || desc.height == 0) return false;
    if (object->gl) glDeleteTextures(1, &object->gl);
    object->width = desc.width;
    object->height = desc.height;
    createGlTexture(*object, desc);
    return true;
}

void GLES3Device::destroyTexture(TextureHandle texture) {
    TextureObject* object = textures_.get(texture.id);
    if (!object) return;
    if (object->gl && contextValid_) glDeleteTextures(1, &object->gl);
    textures_.release(texture.id);
}

// ------------------------------------------------------------------ shaders and pipelines

bool GLES3Device::linkProgram(ShaderObject& shader) {
    const GLuint vs = compileStage(GL_VERTEX_SHADER, shader.vertexSource);
    const GLuint fs = compileStage(GL_FRAGMENT_SHADER, shader.fragmentSource);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }
    const GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);  // flagged for deletion together with the program
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint length = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> log(static_cast<usize>(length > 1 ? length : 1), 0);
        glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
        VAYU_LOGE("gles3", "shader program failed to link: %s", log.data());
        glDeleteProgram(program);
        return false;
    }
    shader.program = program;
    shader.uMVP = glGetUniformLocation(program, "uMVP");
    shader.uModel = glGetUniformLocation(program, "uModel");
    shader.uTint = glGetUniformLocation(program, "uTint");
    shader.uLightDir = glGetUniformLocation(program, "uLightDir");
    shader.uLightColor = glGetUniformLocation(program, "uLightColor");
    shader.uAmbient = glGetUniformLocation(program, "uAmbient");
    // The sampler "uTex" needs no setup: uniforms start at 0, which is texture unit 0, the only slot used.
    return true;
}

ShaderHandle GLES3Device::createShader(const ShaderDesc& desc) {
    ShaderObject shader;
    shader.builtin = desc.builtin;
    const char* vs = desc.vertexSource ? desc.vertexSource : builtinVertexSource(desc.builtin);
    const char* fs = desc.fragmentSource ? desc.fragmentSource : builtinFragmentSource(desc.builtin);
    if (!vs || !fs) {
        VAYU_LOGE("gles3", "createShader: no GLSL source and no built-in shader selected");
        return {};
    }
    shader.vertexSource = vs;
    shader.fragmentSource = fs;
    if (!linkProgram(shader)) return {};
    const u32 id = shaders_.allocate();
    *shaders_.get(id) = std::move(shader);
    return ShaderHandle{id};
}

void GLES3Device::destroyShader(ShaderHandle shader) {
    ShaderObject* object = shaders_.get(shader.id);
    if (!object) return;
    if (object->program && contextValid_) glDeleteProgram(object->program);
    shaders_.release(shader.id);
}

PipelineHandle GLES3Device::createPipeline(const PipelineDesc& desc) {
    if (!shaders_.get(desc.shader.id)) return {};
    const u32 id = pipelines_.allocate();
    pipelines_.get(id)->desc = desc;
    return PipelineHandle{id};
}

void GLES3Device::destroyPipeline(PipelineHandle pipeline) {
    if (boundPipeline_ == pipeline) boundPipeline_ = {};
    pipelines_.release(pipeline.id);
}

// ------------------------------------------------------------------ frame commands

void GLES3Device::setEnabled(unsigned capability, bool enabled) {
    if (enabled) {
        glEnable(capability);
    } else {
        glDisable(capability);
    }
}

void GLES3Device::beginFrame(u32 width, u32 height) {
    width_ = width;
    height_ = height;
    drawCalls_ = 0;
    triangles_ = 0;
    boundPipeline_ = {};
    constantsDirty_ = true;
    glBindVertexArray(vao_);
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
}

void GLES3Device::clear(const ClearDesc& desc) {
    GLbitfield mask = 0;
    if (desc.clearColor) {
        glClearColor(desc.color.r, desc.color.g, desc.color.b, desc.color.a);
        mask |= GL_COLOR_BUFFER_BIT;
    }
    if (desc.clearDepth) {
        glDepthMask(GL_TRUE);  // a disabled depth mask would also block the clear
        glClearDepthf(desc.depth);
        mask |= GL_DEPTH_BUFFER_BIT;
    }
    if (mask) glClear(mask);
}

void GLES3Device::setViewport(const IRect& rect) { glViewport(rect.x, rect.y, rect.w, rect.h); }

void GLES3Device::setScissor(bool enabled, const IRect& rect) {
    setEnabled(GL_SCISSOR_TEST, enabled);
    if (enabled) glScissor(rect.x, rect.y, rect.w, rect.h);
}

void GLES3Device::applyPipelineState(const PipelineDesc& desc) {
    switch (desc.blend) {
        case BlendMode::Opaque:
            glDisable(GL_BLEND);
            break;
        case BlendMode::Alpha:
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            break;
        case BlendMode::Additive:
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
            break;
    }
    if (desc.cull == CullMode::None) {
        glDisable(GL_CULL_FACE);
    } else {
        glEnable(GL_CULL_FACE);
        glCullFace(desc.cull == CullMode::Back ? GL_BACK : GL_FRONT);
        glFrontFace(GL_CCW);
    }
    setEnabled(GL_DEPTH_TEST, desc.depthTest);
    if (desc.depthTest) glDepthFunc(GL_LEQUAL);
    glDepthMask(desc.depthTest && desc.depthWrite ? GL_TRUE : GL_FALSE);
}

void GLES3Device::bindPipeline(PipelineHandle pipeline) {
    const PipelineObject* object = pipelines_.get(pipeline.id);
    const ShaderObject* shader = object ? shaders_.get(object->desc.shader.id) : nullptr;
    if (!object || !shader || !shader->program) {
        boundPipeline_ = {};
        return;
    }
    boundPipeline_ = pipeline;
    glUseProgram(shader->program);
    applyPipelineState(object->desc);
    constantsDirty_ = true;
}

void GLES3Device::bindTexture(u32 slot, TextureHandle texture) {
    const TextureObject* object = textures_.get(texture.id);
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, object ? object->gl : 0);
}

void GLES3Device::setConstants(const DrawConstants& constants) {
    constants_ = constants;
    constantsDirty_ = true;
}

void GLES3Device::uploadConstants(const ShaderObject& shader) {
    if (shader.uMVP >= 0) glUniformMatrix4fv(shader.uMVP, 1, GL_FALSE, constants_.mvp.m);
    if (shader.uModel >= 0) glUniformMatrix4fv(shader.uModel, 1, GL_FALSE, constants_.model.m);
    if (shader.uTint >= 0) glUniform4f(shader.uTint, constants_.tint.x, constants_.tint.y, constants_.tint.z, constants_.tint.w);
    if (shader.uLightDir >= 0) {
        glUniform4f(shader.uLightDir, constants_.lightDir.x, constants_.lightDir.y, constants_.lightDir.z,
                    constants_.lightDir.w);
    }
    if (shader.uLightColor >= 0) {
        glUniform4f(shader.uLightColor, constants_.lightColor.x, constants_.lightColor.y, constants_.lightColor.z,
                    constants_.lightColor.w);
    }
    if (shader.uAmbient >= 0) {
        glUniform4f(shader.uAmbient, constants_.ambient.x, constants_.ambient.y, constants_.ambient.z,
                    constants_.ambient.w);
    }
    constantsDirty_ = false;
}

void GLES3Device::drawIndexed(BufferHandle vertices, BufferHandle indices, IndexType indexType, u32 indexCount,
                              u32 firstIndex) {
    const PipelineObject* pipeline = pipelines_.get(boundPipeline_.id);
    const BufferObject* vb = buffers_.get(vertices.id);
    const BufferObject* ib = buffers_.get(indices.id);
    if (!pipeline || !vb || !ib || !vb->gl || !ib->gl || indexCount == 0) return;
    const ShaderObject* shader = shaders_.get(pipeline->desc.shader.id);
    if (!shader || !shader->program) return;
    if (constantsDirty_) uploadConstants(*shader);

    const VertexLayout& layout = pipeline->desc.layout;
    glBindBuffer(GL_ARRAY_BUFFER, vb->gl);
    u32 wanted = 0;
    for (u32 i = 0; i < layout.count; ++i) {
        const VertexAttribute& a = layout.attributes[i];
        GLint components = 4;
        GLenum type = GL_FLOAT;
        GLboolean normalized = GL_FALSE;
        switch (a.format) {
            case VertexFormat::Float2: components = 2; break;
            case VertexFormat::Float3: components = 3; break;
            case VertexFormat::Float4: components = 4; break;
            case VertexFormat::UByte4N:
                type = GL_UNSIGNED_BYTE;
                normalized = GL_TRUE;
                break;
        }
        glVertexAttribPointer(a.location, components, type, normalized, layout.stride, bufferOffset(a.offset));
        wanted |= 1u << a.location;
    }
    for (u32 location = 0; location < 8; ++location) {
        const u32 bit = 1u << location;
        if ((wanted & bit) && !(enabledAttributes_ & bit)) glEnableVertexAttribArray(location);
        if (!(wanted & bit) && (enabledAttributes_ & bit)) glDisableVertexAttribArray(location);
    }
    enabledAttributes_ = wanted;

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib->gl);
    const bool wide = indexType == IndexType::U32;
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount), wide ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT,
                   bufferOffset(static_cast<usize>(firstIndex) * (wide ? 4u : 2u)));
    ++drawCalls_;
    triangles_ += indexCount / 3;
}

DeviceStats GLES3Device::stats() const {
    DeviceStats s;
    s.drawCalls = drawCalls_;
    s.triangles = triangles_;
    s.textures = static_cast<u32>(textures_.liveCount());
    s.buffers = static_cast<u32>(buffers_.liveCount());
    return s;
}

bool GLES3Device::readPixels(std::vector<u8>& rgbaTopDown, u32& width, u32& height) {
    if (!contextValid_ || width_ == 0 || height_ == 0) return false;
    const usize stride = static_cast<usize>(width_) * 4;
    std::vector<u8> raw(stride * height_);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_), GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
    rgbaTopDown.resize(raw.size());
    for (u32 y = 0; y < height_; ++y) {  // GL rows run bottom to top
        const u8* src = &raw[static_cast<usize>(height_ - 1 - y) * stride];
        u8* dst = &rgbaTopDown[static_cast<usize>(y) * stride];
        std::memcpy(dst, src, stride);
        for (u32 x = 0; x < width_; ++x) dst[x * 4 + 3] = 255;
    }
    width = width_;
    height = height_;
    return true;
}

}  // namespace vayu::gfx
