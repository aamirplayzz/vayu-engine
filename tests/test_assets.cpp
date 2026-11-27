// PNG / WAV / OBJ codecs and the AssetManager.
#include "TestFramework.h"

#include "fixtures/PngFixtures.h"
#include "vayu/assets/AssetManager.h"
#include "vayu/assets/Image.h"
#include "vayu/assets/ObjLoader.h"
#include "vayu/assets/Wav.h"
#include "vayu/core/Compression.h"
#include "vayu/core/Log.h"
#include "vayu/gfx/SoftwareDevice.h"

#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>

using namespace vayu;
using namespace vayu::gfx;

namespace {

/// Deterministic pseudo random numbers for the fuzz style tests.
struct Lcg {
    u32 state;
    explicit Lcg(u32 seed) : state(seed) {}
    u32 next() {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    }
};

/// Captures log output so expected errors don't clutter the test log.
struct LogCapture {
    std::vector<std::string> errors;
    LogCapture() {
        setLogSink([this](LogLevel level, const char*, const char* message) {
            if (level < LogLevel::Warn) return;
            std::lock_guard<std::mutex> lock(mutex_);  // worker threads log too
            errors.emplace_back(message);
        });
    }
    ~LogCapture() { setLogSink({}); }

private:
    std::mutex mutex_;
};

Image makeImage(u32 w, u32 h) {
    Image img;
    img.width = w;
    img.height = h;
    img.rgba.resize(static_cast<usize>(w) * h * 4);
    for (usize i = 0; i < img.rgba.size(); ++i) img.rgba[i] = static_cast<u8>(i * 7 + i / 13);
    return img;
}

std::vector<u8> pngBytes(const Image& image) {
    std::vector<u8> out;
    encodePNG(image, out);
    return out;
}

}  // namespace

// ============================================================================ PNG

TEST(Png_DecodesIndependentlyGeneratedFixtures) {
    for (const PngFixture& f : kPngFixtures) {
        Image img;
        std::string err;
        const bool ok = decodePNG(f.data, f.size, img, &err);
        const bool match = ok && img.width == f.width && img.height == f.height &&
                           crc32(img.rgba.data(), img.rgba.size()) == f.rgbaCrc32;
        ++vtest::checkCount();
        if (!match) {
            vtest::fail(__FILE__, __LINE__,
                        std::string("fixture ") + f.name + (ok ? std::string(" decoded to different pixels") : " failed: " + err));
        }
    }
}

TEST(Png_EncoderRoundTrip) {
    const Image src = makeImage(33, 21);
    const std::vector<u8> png = pngBytes(src);
    Image back;
    REQUIRE(decodePNG(png.data(), png.size(), back));
    CHECK_EQ(back.width, 33u);
    CHECK_EQ(back.height, 21u);
    CHECK(back.rgba == src.rgba);
}

TEST(Png_RejectsEveryTruncation) {
    const std::vector<u8> png = pngBytes(makeImage(9, 7));
    for (usize cut = 0; cut < png.size(); ++cut) {
        Image img;
        ++vtest::checkCount();
        if (decodePNG(png.data(), cut, img)) {
            vtest::fail(__FILE__, __LINE__, "truncated PNG accepted at " + std::to_string(cut) + " bytes");
            break;
        }
    }
    for (const PngFixture& f : kPngFixtures) {  // complete image data but no IEND chunk
        Image img;
        CHECK(!decodePNG(f.data, f.size - 12, img));
    }
}

TEST(Png_SurvivesCorruption) {
    Lcg rng(7);
    for (const PngFixture& f : kPngFixtures) {
        std::vector<u8> bytes(f.data, f.data + f.size);
        for (int round = 0; round < 60; ++round) {
            std::vector<u8> mutated = bytes;
            const int edits = 1 + static_cast<int>(rng.next() % 3);
            for (int e = 0; e < edits; ++e) mutated[rng.next() % mutated.size()] = static_cast<u8>(rng.next());
            Image img;
            if (decodePNG(mutated.data(), mutated.size(), img)) {  // rejecting is fine, crashing is not
                CHECK_EQ(img.rgba.size(), static_cast<usize>(img.width) * img.height * 4);
            }
        }
    }
}

// ============================================================================ WAV

namespace {

void put16(std::vector<u8>& v, u32 x) {
    v.push_back(static_cast<u8>(x & 0xFF));
    v.push_back(static_cast<u8>((x >> 8) & 0xFF));
}
void put32(std::vector<u8>& v, u32 x) {
    for (int i = 0; i < 4; ++i) v.push_back(static_cast<u8>((x >> (8 * i)) & 0xFF));
}
void tag(std::vector<u8>& v, const char* t) { v.insert(v.end(), t, t + 4); }

/// Builds a WAV file by hand so the decoder is tested against bytes it did not write itself.
std::vector<u8> makeWav(u16 format, u16 channels, u32 rate, u16 bits, const std::vector<u8>& payload,
                        bool extensible = false, bool oddChunkBeforeData = false) {
    std::vector<u8> fmt;
    put16(fmt, extensible ? 0xFFFE : format);
    put16(fmt, channels);
    put32(fmt, rate);
    put32(fmt, rate * channels * bits / 8);
    put16(fmt, static_cast<u32>(channels * bits / 8));
    put16(fmt, bits);
    if (extensible) {
        put16(fmt, 22);    // cbSize
        put16(fmt, bits);  // valid bits per sample
        put32(fmt, 0);     // channel mask
        put16(fmt, format);  // sub-format GUID: the first two bytes are the format code
        const u8 guidTail[14] = {0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71};
        fmt.insert(fmt.end(), guidTail, guidTail + 14);
    }
    std::vector<u8> out;
    tag(out, "RIFF");
    put32(out, 0);  // patched below
    tag(out, "WAVE");
    tag(out, "fmt ");
    put32(out, static_cast<u32>(fmt.size()));
    out.insert(out.end(), fmt.begin(), fmt.end());
    if (oddChunkBeforeData) {
        tag(out, "junk");
        put32(out, 3);
        out.insert(out.end(), {1, 2, 3, 0});  // 3 bytes of data + 1 pad byte
    }
    tag(out, "data");
    put32(out, static_cast<u32>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    const u32 riffSize = static_cast<u32>(out.size() - 8);
    for (int i = 0; i < 4; ++i) out[4 + i] = static_cast<u8>((riffSize >> (8 * i)) & 0xFF);
    return out;
}

std::vector<u8> floatPayload(const std::vector<f32>& values) {
    std::vector<u8> out;
    for (const f32 f : values) {
        u32 raw;
        std::memcpy(&raw, &f, sizeof raw);
        put32(out, raw);
    }
    return out;
}

bool decode(const std::vector<u8>& bytes, AudioClip& clip, std::string* err = nullptr) {
    return decodeWav(bytes.data(), bytes.size(), clip, err);
}

}  // namespace

TEST(Wav_RoundTripMonoAndStereo) {
    for (u32 channels = 1; channels <= 2; ++channels) {
        AudioClip clip;
        clip.sampleRate = 22050;
        clip.channels = channels;
        for (u32 i = 0; i < 64 * channels; ++i) clip.samples.push_back(static_cast<i16>((i * 7919u) % 65536u - 32768u));
        const std::vector<u8> bytes = encodeWav(clip);
        CHECK_EQ(bytes.size(), 44 + clip.samples.size() * 2);

        AudioClip back;
        REQUIRE(decode(bytes, back));
        CHECK_EQ(back.sampleRate, 22050u);
        CHECK_EQ(back.channels, channels);
        CHECK(back.samples == clip.samples);
        CHECK_EQ(back.frames(), 64u);
        CHECK_NEAR(back.duration(), 64.0 / 22050.0, 1e-7);
    }
}

TEST(Wav_DecodesOtherSampleFormats) {
    AudioClip clip;

    // 8-bit WAV is unsigned with 128 as silence.
    REQUIRE(decode(makeWav(1, 1, 8000, 8, {0, 128, 255, 64}), clip));
    CHECK(clip.samples == (std::vector<i16>{-32768, 0, 32512, -16384}));

    // 24-bit: the top 16 bits are kept.
    REQUIRE(decode(makeWav(1, 1, 44100, 24, {0x56, 0x34, 0x12, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x80}), clip));
    CHECK(clip.samples == (std::vector<i16>{0x1234, -1, -32768}));

    // 32-bit integer.
    REQUIRE(decode(makeWav(1, 1, 44100, 32, {0x78, 0x56, 0x34, 0x12, 0x00, 0x00, 0x00, 0x80}), clip));
    CHECK(clip.samples == (std::vector<i16>{0x1234, -32768}));

    // 32-bit float, including values that must be clamped.
    REQUIRE(decode(makeWav(3, 1, 44100, 32, floatPayload({0.0f, 1.0f, -1.0f, 0.5f, 2.0f, -3.0f})), clip));
    CHECK(clip.samples == (std::vector<i16>{0, 32767, -32767, 16384, 32767, -32767}));

    // WAVE_FORMAT_EXTENSIBLE carrying 16-bit PCM.
    REQUIRE(decode(makeWav(1, 2, 48000, 16, {0x01, 0x00, 0xFF, 0xFF}, /*extensible=*/true), clip));
    CHECK_EQ(clip.channels, 2u);
    CHECK_EQ(clip.sampleRate, 48000u);
    CHECK(clip.samples == (std::vector<i16>{1, -1}));
}

TEST(Wav_ChunkHandling) {
    AudioClip clip;
    // An odd sized chunk before "data" is followed by a pad byte that must be skipped.
    REQUIRE(decode(makeWav(1, 1, 8000, 16, {1, 0, 2, 0}, false, /*oddChunkBeforeData=*/true), clip));
    CHECK(clip.samples == (std::vector<i16>{1, 2}));

    // A trailing partial frame is dropped.
    REQUIRE(decode(makeWav(1, 2, 8000, 16, {1, 0, 2, 0, 3, 0}), clip));
    CHECK_EQ(clip.frames(), 1u);

    // Streaming writers leave bogus sizes behind; the data chunk is clamped to the file.
    std::vector<u8> bogus = makeWav(1, 1, 8000, 16, {5, 0, 6, 0});
    for (int i = 0; i < 4; ++i) bogus[bogus.size() - 8 + static_cast<usize>(i)] = 0xFF;
    REQUIRE(decode(bogus, clip));
    CHECK(clip.samples == (std::vector<i16>{5, 6}));
}

TEST(Wav_RejectsInvalidFiles) {
    AudioClip clip;
    std::string err;
    const std::vector<u8> good = makeWav(1, 1, 8000, 16, {1, 0});

    CHECK(!decodeWav(nullptr, 0, clip, &err));
    CHECK(!err.empty());
    CHECK(!decodeWav(good.data(), 11, clip, &err));

    std::vector<u8> wrongMagic = good;
    wrongMagic[3] = 'X';
    CHECK(!decode(wrongMagic, clip, &err));

    CHECK(!decode(makeWav(1, 3, 8000, 16, {0, 0, 0, 0, 0, 0}), clip, &err));  // 3 channels
    CHECK(!decode(makeWav(1, 1, 100, 16, {1, 0}), clip, &err));               // sample rate too low
    CHECK(!decode(makeWav(2, 1, 8000, 4, {1, 0}), clip, &err));               // ADPCM
    CHECK(!decode(makeWav(1, 1, 8000, 12, {1, 0}), clip, &err));              // 12-bit PCM
    CHECK(!decode(makeWav(3, 1, 8000, 64, {1, 0, 0, 0, 0, 0, 0, 0}), clip, &err));  // 64-bit float

    // fmt without data, and data without fmt.
    std::vector<u8> noData(good.begin(), good.end() - 10);
    CHECK(!decode(noData, clip, &err));
    std::vector<u8> noFmt;
    tag(noFmt, "RIFF");
    put32(noFmt, 16);
    tag(noFmt, "WAVE");
    tag(noFmt, "data");
    put32(noFmt, 2);
    put16(noFmt, 1);
    CHECK(!decode(noFmt, clip, &err));
}

TEST(Wav_SurvivesTruncationAndCorruption) {
    AudioClip source;
    source.sampleRate = 8000;
    source.channels = 2;
    for (int i = 0; i < 40; ++i) source.samples.push_back(static_cast<i16>(i * 100));
    const std::vector<u8> good = encodeWav(source);

    for (usize cut = 0; cut <= good.size(); ++cut) {
        AudioClip clip;
        decodeWav(good.data(), cut, clip);
    }
    Lcg rng(99);
    for (int round = 0; round < 500; ++round) {
        std::vector<u8> mutated = good;
        mutated[rng.next() % 44] = static_cast<u8>(rng.next());  // damage the header
        AudioClip clip;
        const bool ok = decode(mutated, clip);
        CHECK(!ok || clip.samples.size() % clip.channels == 0);
    }
}

// ============================================================================ OBJ

TEST(Obj_QuadsAreTriangulatedAndNormalsGenerated) {
    const char* cube =
        "# unit cube\n"
        "v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\nv -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\n"
        "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";
    MeshData mesh;
    std::string err;
    REQUIRE(parseObj(cube, mesh, &err));
    CHECK_EQ(mesh.vertices.size(), 8u);
    CHECK_EQ(mesh.indices.size(), 36u);
    for (const Vertex3D& v : mesh.vertices) {
        CHECK_NEAR(std::sqrt(v.nx * v.nx + v.ny * v.ny + v.nz * v.nz), 1.0, 1e-4);
    }
    const AABB box = mesh.bounds();
    CHECK_NEAR(box.min.x, -1.0, 1e-6);
    CHECK_NEAR(box.max.z, 1.0, 1e-6);
}

TEST(Obj_ParsesTexCoordsAndNormals) {
    MeshData mesh;
    REQUIRE(parseObj("v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nvn 0 0 1\n"
                     "f 1/1/1 2/2/1 3/3/1\n",
                     mesh));
    REQUIRE(mesh.vertices.size() == 3);
    CHECK_NEAR(mesh.vertices[0].u, 0.0, 1e-6);
    CHECK_NEAR(mesh.vertices[0].v, 1.0, 1e-6);  // OBJ's V axis points up, the engine's down
    CHECK_NEAR(mesh.vertices[1].u, 1.0, 1e-6);
    CHECK_NEAR(mesh.vertices[2].v, 0.0, 1e-6);
    for (const Vertex3D& v : mesh.vertices) CHECK_NEAR(v.nz, 1.0, 1e-6);

    REQUIRE(parseObj("v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 -1\nf 1//1 2//1 3//1\n", mesh));  // no texture coordinates
    CHECK_NEAR(mesh.vertices[1].u, 0.0, 1e-6);
    CHECK_NEAR(mesh.vertices[1].nz, -1.0, 1e-6);
}

TEST(Obj_NegativeIndicesAndPolygons) {
    MeshData mesh;
    REQUIRE(parseObj("v 0 0 0\nv 1 0 0\nv 0 1 0\nf -3 -2 -1\n", mesh));
    CHECK(mesh.indices == (std::vector<u32>{0, 1, 2}));

    REQUIRE(parseObj("v 0 0 0\nv 2 0 0\nv 3 1 0\nv 1 2 0\nv -1 1 0\nf 1 2 3 4 5\n", mesh));  // pentagon
    CHECK_EQ(mesh.indices.size(), 9u);
    CHECK_EQ(mesh.vertices.size(), 5u);
}

TEST(Obj_KeepsAuthoredNormalsAndFillsMissingOnes) {
    MeshData mesh;
    REQUIRE(parseObj("v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 -1\n"
                     "f 1//1 2//1 3//1\n"  // authored normal points away from the winding
                     "f 1 2 3\n",           // generated from the winding: +Z
                     mesh));
    REQUIRE(mesh.vertices.size() == 6);
    for (usize i = 0; i < 3; ++i) CHECK_NEAR(mesh.vertices[i].nz, -1.0, 1e-6);
    for (usize i = 3; i < 6; ++i) CHECK_NEAR(mesh.vertices[i].nz, 1.0, 1e-6);
}

TEST(Obj_ToleratesWindowsLineEndingsAndUnknownDirectives) {
    MeshData mesh;
    REQUIRE(parseObj("mtllib x.mtl\r\no thing\r\ng part\r\ns off\r\nusemtl m\r\n\r\n# comment\r\n"
                     "v 0 0 0\r\nv 1 0 0\r\nv 0 1 0\r\nf 1 2 3\r\n",
                     mesh));
    CHECK_EQ(mesh.indices.size(), 3u);
}

TEST(Obj_ReportsErrorsWithLineNumbers) {
    MeshData mesh;
    std::string err;
    CHECK(!parseObj("", mesh, &err));
    CHECK(!parseObj("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 4\n", mesh, &err));  // index out of range
    CHECK(err.rfind("line 4:", 0) == 0);
    CHECK(!parseObj("f 1 2 3\n", mesh, &err));                            // no vertices at all
    CHECK(!parseObj("v 0 0 0\nv 1 0 0\nf 1 2\n", mesh, &err));            // two corners only
    CHECK(!parseObj("v 0 0 0\nf 0 0 0\n", mesh, &err));                   // OBJ indices start at 1
    CHECK(!parseObj("v 0 0 0\nv 1 1\n", mesh, &err));
    CHECK(err.rfind("line 2:", 0) == 0);
    CHECK(!parseObj("v nan 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", mesh, &err));
    CHECK(!parseObj("v inf 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", mesh, &err));
    CHECK(!parseObj("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1/x/2 2 3\n", mesh, &err));
    CHECK(!parseObj("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 99999999999999999999 2 3\n", mesh, &err));
}

TEST(Obj_SurvivesGarbage) {
    const std::string base =
        "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\nvt 0 0\nvt 1 1\nvn 0 0 1\nf 1/1/1 2/2/1 3/1/1\nf 1 3 4\n";
    Lcg rng(1234);
    for (int round = 0; round < 2000; ++round) {
        std::string text = base;
        const int edits = 1 + static_cast<int>(rng.next() % 4);
        for (int e = 0; e < edits; ++e) {
            const usize at = rng.next() % text.size();
            switch (rng.next() % 3) {
                case 0: text[at] = static_cast<char>(rng.next()); break;
                case 1: text.erase(at, 1 + rng.next() % 5); break;
                default: text.insert(at, 1, "/-0123456789 \nvtnf#"[rng.next() % 19]); break;
            }
            if (text.empty()) text = "f";
        }
        MeshData mesh;
        if (parseObj(text, mesh)) {
            for (const u32 index : mesh.indices) {
                if (index >= mesh.vertices.size()) {
                    vtest::fail(__FILE__, __LINE__, "parseObj produced an out-of-range index");
                    return;
                }
            }
            CHECK(mesh.indices.size() % 3 == 0);
        }
    }
}

// ============================================================================ AssetManager

namespace {

/// Forwards to a SoftwareDevice (which is final) and records what recovery code asks for.
class RecordingDevice final : public GraphicsDevice {
public:
    struct BufferRestore {
        BufferHandle handle;
        BufferType type;
        std::vector<u8> bytes;
    };
    struct TextureRestore {
        TextureHandle handle;
        u32 width, height;
        std::vector<u8> bytes;
    };
    std::vector<BufferRestore> bufferRestores;
    std::vector<TextureRestore> textureRestores;
    int texturesCreated = 0;

    RecordingDevice() : inner_(64, 64) {}
    const char* name() const override { return "recording"; }

    BufferHandle createBuffer(const BufferDesc& d) override { return inner_.createBuffer(d); }
    void updateBuffer(BufferHandle b, usize o, const void* d, usize s) override { inner_.updateBuffer(b, o, d, s); }
    void destroyBuffer(BufferHandle b) override { inner_.destroyBuffer(b); }
    TextureHandle createTexture(const TextureDesc& d) override {
        ++texturesCreated;
        return inner_.createTexture(d);
    }
    void destroyTexture(TextureHandle t) override { inner_.destroyTexture(t); }
    ShaderHandle createShader(const ShaderDesc& d) override { return inner_.createShader(d); }
    void destroyShader(ShaderHandle s) override { inner_.destroyShader(s); }
    PipelineHandle createPipeline(const PipelineDesc& d) override { return inner_.createPipeline(d); }
    void destroyPipeline(PipelineHandle p) override { inner_.destroyPipeline(p); }
    void beginFrame(u32 w, u32 h) override { inner_.beginFrame(w, h); }
    void clear(const ClearDesc& d) override { inner_.clear(d); }
    void setViewport(const IRect& r) override { inner_.setViewport(r); }
    void setScissor(bool e, const IRect& r) override { inner_.setScissor(e, r); }
    void bindPipeline(PipelineHandle p) override { inner_.bindPipeline(p); }
    void bindTexture(u32 slot, TextureHandle t) override { inner_.bindTexture(slot, t); }
    void setConstants(const DrawConstants& c) override { inner_.setConstants(c); }
    void drawIndexed(BufferHandle v, BufferHandle i, IndexType t, u32 count, u32 first) override {
        inner_.drawIndexed(v, i, t, count, first);
    }
    void endFrame() override { inner_.endFrame(); }
    DeviceStats stats() const override { return inner_.stats(); }

    bool restoreBuffer(BufferHandle buffer, const BufferDesc& desc) override {
        const u8* p = static_cast<const u8*>(desc.data);
        bufferRestores.push_back({buffer, desc.type, std::vector<u8>(p, p + desc.size)});
        return true;
    }
    bool restoreTexture(TextureHandle texture, const TextureDesc& desc) override {
        const u8* p = static_cast<const u8*>(desc.data);
        textureRestores.push_back({texture, desc.width, desc.height, std::vector<u8>(p, p + static_cast<usize>(desc.width) * desc.height * 4)});
        return true;
    }

private:
    SoftwareDevice inner_;
};

struct AssetFixture {
    RecordingDevice device;
    MemoryFileSystem fs;
    JobSystem jobs;
    AssetManager assets;
    Image image = makeImage(8, 4);

    explicit AssetFixture(unsigned workers = 0) : jobs(workers), assets(device, fs, jobs) {
        fs.addFile("tex/ok.png", pngBytes(image));
        fs.addText("tex/broken.png", "this is not a PNG file");
    }
};

MeshData bigGrid() {  // more vertices than 16-bit indices can address
    MeshData data;
    for (u32 i = 0; i < 70000; ++i) data.vertices.push_back({static_cast<f32>(i), 0, 0, 0, 1, 0, 0, 0});
    data.indices = {0, 1, 2, 69997, 69998, 69999};
    return data;
}

}  // namespace

TEST(AssetManager_CachesTexturesByPathAndOptions) {
    LogCapture log;
    AssetFixture f;
    TexturePtr a = f.assets.loadTexture("tex/ok.png");
    TexturePtr b = f.assets.loadTexture("tex/ok.png");
    REQUIRE(a != nullptr);
    CHECK(a == b);
    CHECK_EQ(a->width(), 8u);
    CHECK_EQ(a->height(), 4u);

    TextureOptions nearest;
    nearest.filter = FilterMode::Nearest;
    TexturePtr c = f.assets.loadTexture("tex/ok.png", nearest);
    CHECK(c != nullptr && c != a);
    CHECK_EQ(f.device.stats().textures, 2u);

    CHECK(f.assets.loadTexture("tex/missing.png") == nullptr);
    CHECK(f.assets.loadTexture("tex/broken.png") == nullptr);
    CHECK_EQ(log.errors.size(), 2u);

    // Releasing every reference frees the GPU texture, and the next load builds a fresh one.
    a.reset();
    b.reset();
    CHECK_EQ(f.device.stats().textures, 1u);
    TexturePtr d = f.assets.loadTexture("tex/ok.png");
    CHECK(d != nullptr);
    CHECK_EQ(f.device.stats().textures, 2u);
}

TEST(AssetManager_AsyncLoadingDeliversOnMainThreadAndDeduplicates) {
    LogCapture log;
    for (unsigned workers : {0u, 3u}) {
        AssetFixture f(workers);
        int loaded = 0;
        int failed = 0;
        std::vector<TexturePtr> got;
        auto callback = [&](TexturePtr t) {
            if (t) {
                ++loaded;
                got.push_back(t);
            } else {
                ++failed;
            }
        };
        for (int i = 0; i < 12; ++i) f.assets.loadTextureAsync("tex/ok.png", callback);
        f.assets.loadTextureAsync("tex/broken.png", callback);
        f.assets.loadTextureAsync("tex/missing.png", callback);
        CHECK_EQ(loaded + failed, 0);  // nothing is delivered before update()

        for (int spin = 0; spin < 5000 && f.assets.pendingAsyncLoads() > 0; ++spin) {
            f.assets.update();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(f.assets.pendingAsyncLoads(), 0u);
        CHECK_EQ(loaded, 12);
        CHECK_EQ(failed, 2);
        for (const TexturePtr& t : got) CHECK(t == got.front());
        CHECK_EQ(f.device.texturesCreated, 1);

        // A request for something that is already loaded is answered from the cache.
        TexturePtr again;
        f.assets.loadTextureAsync("tex/ok.png", [&](TexturePtr t) { again = t; });
        f.assets.update();
        CHECK(again == got.front());
        CHECK_EQ(f.device.texturesCreated, 1);
    }
}

TEST(AssetManager_MeshCreationValidatesInput) {
    AssetFixture f;
    MeshPtr cube = f.assets.createMesh(MeshData::cube(2.0f));
    REQUIRE(cube != nullptr);
    CHECK_EQ(cube->indexCount(), 36u);
    CHECK(cube->indexType() == IndexType::U16);
    CHECK_NEAR(cube->bounds().min.x, -1.0, 1e-6);
    CHECK_NEAR(cube->bounds().max.y, 1.0, 1e-6);

    MeshPtr big = f.assets.createMesh(bigGrid());
    REQUIRE(big != nullptr);
    CHECK(big->indexType() == IndexType::U32);
    CHECK_EQ(big->indexCount(), 6u);

    LogCapture log;
    MeshData bad = MeshData::cube();
    bad.indices[5] = 9999;
    CHECK(f.assets.createMesh(bad) == nullptr);   // index out of range
    bad = MeshData::cube();
    bad.indices.pop_back();
    CHECK(f.assets.createMesh(bad) == nullptr);   // not a multiple of three
    CHECK(f.assets.createMesh(MeshData{}) == nullptr);
    CHECK_EQ(f.device.stats().buffers, 4u);       // failed attempts must not leak buffers
}

TEST(AssetManager_LoadsObjMeshesAndAudio) {
    LogCapture log;
    AssetFixture f;
    f.fs.addText("models/quad.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n");
    f.fs.addText("models/bad.obj", "v 0 0 0\nf 1 2 3\n");
    f.fs.addText("models/mesh.fbx", "nope");

    MeshPtr quad = f.assets.loadMesh("models/quad.obj");
    REQUIRE(quad != nullptr);
    CHECK_EQ(quad->indexCount(), 6u);
    CHECK(f.assets.loadMesh("models/quad.obj") == quad);
    CHECK(f.assets.loadMesh("models/bad.obj") == nullptr);
    CHECK(f.assets.loadMesh("models/mesh.fbx") == nullptr);
    CHECK(f.assets.loadMesh("models/missing.obj") == nullptr);

    AudioClip clip;
    clip.sampleRate = 8000;
    clip.channels = 1;
    clip.samples = {0, 1000, -1000, 32000};
    f.fs.addFile("sfx/beep.wav", encodeWav(clip));
    AudioClipPtr loaded = f.assets.loadAudio("sfx/beep.wav");
    REQUIRE(loaded != nullptr);
    CHECK(loaded->samples == clip.samples);
    CHECK(f.assets.loadAudio("sfx/beep.wav") == loaded);
    CHECK(f.assets.loadAudio("tex/broken.png") == nullptr);
    CHECK(f.assets.loadAudio("sfx/missing.wav") == nullptr);
}

TEST(AssetManager_RestoresGpuDataAfterContextLoss) {
    LogCapture log;
    AssetFixture f;
    f.fs.addText("models/tri.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");

    TexturePtr fromFile = f.assets.loadTexture("tex/ok.png");

    const Image kept = makeImage(3, 2);
    TextureOptions keep;
    keep.keepCpuCopy = true;
    TexturePtr withCopy = f.assets.createTexture(kept, keep);
    TexturePtr withoutCopy = f.assets.createTexture(kept);  // nothing to rebuild it from

    MeshPtr procedural = f.assets.createMesh(MeshData::cube());
    MeshPtr fromObj = f.assets.loadMesh("models/tri.obj");
    MeshPtr huge = f.assets.createMesh(bigGrid());
    REQUIRE(fromFile && withCopy && withoutCopy && procedural && fromObj && huge);

    f.device.onContextLost();
    f.assets.reloadGraphics();

    // Textures: the file-backed and CPU-copy ones come back with their original pixels.
    REQUIRE(f.device.textureRestores.size() == 2);
    for (const auto& r : f.device.textureRestores) {
        if (r.handle == fromFile->handle()) {
            CHECK(r.bytes == f.image.rgba);
            CHECK_EQ(r.width, 8u);
        } else {
            CHECK(r.handle == withCopy->handle());
            CHECK(r.bytes == kept.rgba);
        }
    }
    CHECK(!log.errors.empty());  // the texture that could not be restored was reported

    // Meshes: three restored, two buffers each.
    REQUIRE(f.device.bufferRestores.size() == 6);
    bool sawProceduralIndices = false;
    bool sawHugeIndices = false;
    for (const auto& r : f.device.bufferRestores) {
        if (r.type != BufferType::Index) continue;
        if (r.handle == procedural->indexBuffer()) {
            sawProceduralIndices = true;
            CHECK_EQ(r.bytes.size(), 36 * sizeof(u16));
        } else if (r.handle == huge->indexBuffer()) {
            sawHugeIndices = true;
            CHECK_EQ(r.bytes.size(), 6 * sizeof(u32));
        }
    }
    CHECK(sawProceduralIndices);
    CHECK(sawHugeIndices);
    for (const auto& r : f.device.bufferRestores) {
        if (r.type == BufferType::Vertex && r.handle == fromObj->vertexBuffer()) {
            CHECK_EQ(r.bytes.size(), 3 * sizeof(Vertex3D));  // re-parsed from the .obj file
        }
    }
}

TEST(AssetManager_GarbageCollectionAndReleaseAll) {
    AssetFixture f;
    {
        TexturePtr t = f.assets.loadTexture("tex/ok.png");
        MeshPtr m = f.assets.createMesh(MeshData::cube());
        CHECK_EQ(f.device.stats().textures, 1u);
    }
    f.assets.collectGarbage();
    CHECK_EQ(f.device.stats().textures, 0u);
    CHECK_EQ(f.device.stats().buffers, 0u);

    TexturePtr kept = f.assets.loadTexture("tex/ok.png");
    f.assets.releaseAll();
    CHECK(kept != nullptr);
    CHECK(f.assets.loadTexture("tex/ok.png") != kept);  // the cache forgot it
}
