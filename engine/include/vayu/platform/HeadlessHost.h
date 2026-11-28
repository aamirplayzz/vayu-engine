#pragma once
// Runs a Game without a window or a sound card: the software renderer draws into memory and the
// audio mixer is pumped by hand. Used by the sample self-tests and to produce screenshots in CI.
//
//   HeadlessHost host;
//   host.start(game);
//   host.tap({100, 200});          // simulated finger
//   host.run(60);                  // one second of frames
//   host.saveFrame("frame.png");
#include "vayu/assets/Image.h"
#include "vayu/audio/AudioDevice.h"
#include "vayu/core/FileSystem.h"
#include "vayu/engine/Engine.h"
#include "vayu/gfx/SoftwareDevice.h"

#include <string>

namespace vayu {

struct HeadlessOptions {
    u32 width = 800;
    u32 height = 450;
    f64 frameSeconds = 1.0 / 60.0;
    std::string assetRoot = ".";
    EngineConfig engine;
};

class HeadlessHost {
public:
    explicit HeadlessHost(const HeadlessOptions& options = {});

    bool start(Game& game);
    /// One frame of `frameSeconds` plus the matching amount of audio.
    void step();
    void run(int frames);
    void resize(u32 width, u32 height);

    // ---- simulated input
    void touchDown(i32 id, Vec2 position) { engine_.touch(id, TouchPhase::Began, position); }
    void touchMove(i32 id, Vec2 position) { engine_.touch(id, TouchPhase::Moved, position); }
    void touchUp(i32 id, Vec2 position) { engine_.touch(id, TouchPhase::Ended, position); }
    /// Finger down for one frame, then up: produces a tap gesture.
    void tap(Vec2 position);

    Engine& engine() { return engine_; }
    u32 width() const { return width_; }
    u32 height() const { return height_; }

    // ---- results
    bool captureFrame(Image& out);
    bool saveFrame(const std::string& pngPath);
    /// Loudest audio sample produced since the last reset (0 = silence).
    f32 audioPeak() const { return audioPeak_; }
    void resetAudioPeak() { audioPeak_ = 0.0f; }

private:
    u32 width_;
    u32 height_;
    f64 frameSeconds_;
    gfx::SoftwareDevice device_;
    DiskFileSystem files_;
    NullAudioDevice audio_;
    Engine engine_;
    f32 audioPeak_ = 0.0f;
    f64 audioCarry_ = 0.0;
};

}  // namespace vayu
