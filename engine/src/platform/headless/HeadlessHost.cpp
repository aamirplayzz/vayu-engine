#include "vayu/platform/HeadlessHost.h"

#include "vayu/core/Log.h"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace vayu {

HeadlessHost::HeadlessHost(const HeadlessOptions& options)
    : width_(std::max(1u, options.width)),
      height_(std::max(1u, options.height)),
      frameSeconds_(options.frameSeconds > 0.0 ? options.frameSeconds : 1.0 / 60.0),
      device_(width_, height_),
      files_(options.assetRoot),
      audio_(48000),
      engine_(options.engine, device_, files_, &audio_) {}

bool HeadlessHost::start(Game& game) { return engine_.init(game, width_, height_); }

void HeadlessHost::step() {
    engine_.tick(frameSeconds_, width_, height_);
    if (engine_.paused()) return;

    // The sound card would ask for this much audio during one frame.
    audioCarry_ += frameSeconds_ * static_cast<f64>(audio_.sampleRate());
    const u32 frames = static_cast<u32>(audioCarry_);
    audioCarry_ -= static_cast<f64>(frames);
    if (frames == 0) return;
    for (const f32 s : audio_.pump(frames)) audioPeak_ = std::max(audioPeak_, std::fabs(s));
}

void HeadlessHost::run(int frames) {
    for (int i = 0; i < frames; ++i) step();
}

void HeadlessHost::resize(u32 width, u32 height) {
    width_ = std::max(1u, width);
    height_ = std::max(1u, height);
}

void HeadlessHost::tap(Vec2 position) {
    touchDown(0, position);
    step();
    touchUp(0, position);
    step();
}

bool HeadlessHost::captureFrame(Image& out) {
    std::vector<u8> pixels;
    u32 w = 0;
    u32 h = 0;
    if (!device_.readPixels(pixels, w, h)) return false;
    out.width = w;
    out.height = h;
    out.rgba = std::move(pixels);
    return true;
}

bool HeadlessHost::saveFrame(const std::string& pngPath) {
    Image image;
    if (!captureFrame(image)) return false;
    std::vector<u8> bytes;
    if (!encodePNG(image, bytes)) return false;
    std::ofstream file(pngPath, std::ios::binary);
    if (!file) {
        VAYU_LOGE("headless", "cannot write '%s'", pngPath.c_str());
        return false;
    }
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(file);
}

}  // namespace vayu
