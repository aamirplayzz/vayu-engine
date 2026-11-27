// Mixer and AudioEngine.
#include "TestFramework.h"

#include "vayu/audio/AudioEngine.h"

#include <atomic>
#include <thread>
#include <vector>

using namespace vayu;

namespace {

AudioClipPtr makeClip(std::vector<i16> samples, u32 channels = 1, u32 rate = 48000) {
    auto clip = std::make_shared<AudioClip>();
    clip->sampleRate = rate;
    clip->channels = channels;
    clip->samples = std::move(samples);
    return clip;
}

AudioClipPtr constantClip(i16 value, u32 frames, u32 rate = 48000) {
    return makeClip(std::vector<i16>(frames, value), 1, rate);
}

std::vector<f32> render(Mixer& mixer, u32 frames) {
    std::vector<f32> out(static_cast<usize>(frames) * 2, -9.0f);  // proves the buffer is overwritten
    mixer.render(out.data(), frames);
    return out;
}

constexpr f32 kHalf = 0.5f;  // 16384 / 32768

}  // namespace

TEST(Mixer_PlaysMonoCentredAtFullLevel) {
    Mixer mixer;
    REQUIRE(mixer.play(constantClip(16384, 100)).valid());
    const std::vector<f32> out = render(mixer, 50);
    for (usize i = 0; i < out.size(); ++i) CHECK_NEAR(out[i], kHalf, 1e-6);
    CHECK_EQ(mixer.activeVoices(), 1u);
}

TEST(Mixer_PanActsAsBalance) {
    Mixer mixer;
    PlayParams left;
    left.pan = -1.0f;
    mixer.play(constantClip(16384, 100), left);
    std::vector<f32> out = render(mixer, 4);
    CHECK_NEAR(out[0], kHalf, 1e-6);
    CHECK_NEAR(out[1], 0.0, 1e-6);
    mixer.stopAll();

    PlayParams right;
    right.pan = 1.0f;
    mixer.play(constantClip(16384, 100), right);
    out = render(mixer, 4);
    CHECK_NEAR(out[0], 0.0, 1e-6);
    CHECK_NEAR(out[1], kHalf, 1e-6);
    mixer.stopAll();

    PlayParams partial;
    partial.pan = 0.5f;
    mixer.play(constantClip(16384, 100), partial);
    out = render(mixer, 4);
    CHECK_NEAR(out[0], 0.25, 1e-6);
    CHECK_NEAR(out[1], kHalf, 1e-6);
}

TEST(Mixer_StereoClipsKeepTheirChannels) {
    Mixer mixer;
    mixer.play(makeClip({16384, -8192, 16384, -8192}, 2));
    const std::vector<f32> out = render(mixer, 2);
    CHECK_NEAR(out[0], 0.5, 1e-6);
    CHECK_NEAR(out[1], -0.25, 1e-6);
    CHECK_NEAR(out[2], 0.5, 1e-6);
    CHECK_NEAR(out[3], -0.25, 1e-6);
}

TEST(Mixer_VolumeBusAndMasterMultiply) {
    Mixer mixer;
    PlayParams p;
    p.volume = 0.5f;
    p.bus = AudioBus::Music;
    mixer.setBusVolume(AudioBus::Music, 0.5f);
    mixer.setMasterVolume(0.5f);
    mixer.play(constantClip(16384, 100), p);
    const std::vector<f32> out = render(mixer, 4);
    CHECK_NEAR(out[0], 0.5 * 0.5 * 0.5 * 0.5, 1e-6);
    CHECK_NEAR(mixer.busVolume(AudioBus::Music), 0.5, 1e-9);
    CHECK_NEAR(mixer.busVolume(AudioBus::Sfx), 1.0, 1e-9);
}

TEST(Mixer_OneShotEndsAndFreesItsVoice) {
    Mixer mixer;
    const VoiceId id = mixer.play(constantClip(16384, 10));
    const std::vector<f32> out = render(mixer, 20);
    for (usize f = 0; f < 10; ++f) CHECK_NEAR(out[2 * f], kHalf, 1e-6);
    for (usize f = 10; f < 20; ++f) CHECK_NEAR(out[2 * f], 0.0, 1e-9);
    CHECK(!mixer.isPlaying(id));
    CHECK_EQ(mixer.activeVoices(), 0u);
}

TEST(Mixer_LoopsSeamlessly) {
    Mixer mixer;
    PlayParams p;
    p.loop = true;
    const VoiceId id = mixer.play(makeClip({0, 8192, 16384, 24576}), p);
    const std::vector<f32> out = render(mixer, 10);
    const i16 expected[4] = {0, 8192, 16384, 24576};
    for (usize f = 0; f < 10; ++f) CHECK_NEAR(out[2 * f], expected[f % 4] / 32768.0, 1e-6);
    CHECK(mixer.isPlaying(id));
}

TEST(Mixer_PitchAndSampleRateConversion) {
    std::vector<i16> ramp;
    for (int k = 0; k < 8; ++k) ramp.push_back(static_cast<i16>(k * 4096));

    Mixer mixer(48000);
    PlayParams octave;
    octave.pitch = 2.0f;
    mixer.play(makeClip(ramp), octave);
    std::vector<f32> out = render(mixer, 4);
    for (usize f = 0; f < 4; ++f) CHECK_NEAR(out[2 * f], static_cast<f64>(f * 2 * 4096) / 32768.0, 1e-6);
    mixer.stopAll();

    mixer.play(makeClip(ramp, 1, 24000));  // half the mixer's rate: every source frame lasts two output frames
    out = render(mixer, 4);
    CHECK_NEAR(out[0], 0.0, 1e-6);
    CHECK_NEAR(out[2], 2048.0 / 32768.0, 1e-6);
    CHECK_NEAR(out[4], 4096.0 / 32768.0, 1e-6);
    CHECK_NEAR(out[6], 6144.0 / 32768.0, 1e-6);
}

TEST(Mixer_SumIsClamped) {
    Mixer mixer;
    PlayParams loud;
    loud.volume = 1.0f;
    for (int i = 0; i < 3; ++i) mixer.play(constantClip(26000, 50), loud);  // 3 * 0.79 = 2.4 before clamping
    std::vector<f32> out = render(mixer, 4);
    CHECK_NEAR(out[0], 1.0, 1e-6);
    CHECK_NEAR(out[1], 1.0, 1e-6);
    mixer.stopAll();

    for (int i = 0; i < 3; ++i) mixer.play(constantClip(-26000, 50), loud);
    out = render(mixer, 4);
    CHECK_NEAR(out[0], -1.0, 1e-6);

    // Voices that cancel each other are summed, not clamped one by one.
    mixer.stopAll();
    mixer.play(constantClip(26000, 50), loud);
    mixer.play(constantClip(-26000, 50), loud);
    out = render(mixer, 4);
    CHECK_NEAR(out[0], 0.0, 1e-6);
}

TEST(Mixer_GainChangesRampOverTheBuffer) {
    Mixer mixer;
    PlayParams p;
    p.loop = true;
    const VoiceId id = mixer.play(constantClip(16384, 100), p);
    render(mixer, 4);
    mixer.setVolume(id, 0.0f);
    const std::vector<f32> out = render(mixer, 4);
    CHECK_NEAR(out[0], 0.5, 1e-6);
    CHECK_NEAR(out[2], 0.375, 1e-6);
    CHECK_NEAR(out[4], 0.25, 1e-6);
    CHECK_NEAR(out[6], 0.125, 1e-6);
    const std::vector<f32> after = render(mixer, 4);
    CHECK_NEAR(after[0], 0.0, 1e-9);
}

TEST(Mixer_VoiceStealingFollowsPriority) {
    Mixer mixer;
    const AudioClipPtr clip = constantClip(100, 1000);
    PlayParams normal;
    normal.loop = true;
    std::vector<VoiceId> ids;
    for (u32 i = 0; i < Mixer::kMaxVoices; ++i) ids.push_back(mixer.play(clip, normal));
    for (const VoiceId id : ids) REQUIRE(id.valid());
    CHECK_EQ(mixer.activeVoices(), Mixer::kMaxVoices);

    // Same priority: the oldest sound makes room.
    const VoiceId fresh = mixer.play(clip, normal);
    CHECK(fresh.valid());
    CHECK(!mixer.isPlaying(ids[0]));
    CHECK(mixer.isPlaying(ids[1]));
    CHECK_EQ(mixer.activeVoices(), Mixer::kMaxVoices);

    // Lower priority than everything playing: the new sound is dropped.
    PlayParams unimportant = normal;
    unimportant.priority = -5;
    CHECK(!mixer.play(clip, unimportant).valid());

    // Higher priority wins and replaces the oldest of the lowest.
    PlayParams important = normal;
    important.priority = 5;
    const VoiceId vip = mixer.play(clip, important);
    CHECK(vip.valid());
    CHECK(!mixer.isPlaying(ids[1]));
    CHECK(mixer.isPlaying(vip));
}

TEST(Mixer_StaleHandlesAreHarmless) {
    Mixer mixer;
    const AudioClipPtr clip = constantClip(16384, 1000);
    PlayParams p;
    p.loop = true;
    const VoiceId first = mixer.play(clip, p);
    mixer.stop(first);
    const VoiceId second = mixer.play(clip, p);  // reuses the slot
    CHECK(first != second);
    mixer.stop(first);  // must not stop the new sound
    CHECK(mixer.isPlaying(second));
    mixer.setVolume(first, 0.0f);
    mixer.setPan(first, 1.0f);
    mixer.setPitch(first, 3.0f);
    mixer.setVolume(VoiceId{}, 0.0f);
    const std::vector<f32> out = render(mixer, 4);
    CHECK_NEAR(out[0], kHalf, 1e-6);
    CHECK(!mixer.play(nullptr).valid());
    CHECK(!mixer.play(makeClip({})).valid());
}

TEST(Mixer_PauseKeepsPositions) {
    Mixer mixer;
    mixer.play(makeClip({0, 4096, 8192, 12288, 16384, 20480}));
    render(mixer, 2);
    mixer.setPaused(true);
    CHECK(mixer.paused());
    std::vector<f32> silent = render(mixer, 4);
    for (const f32 s : silent) CHECK_EQ(s, 0.0f);
    mixer.setPaused(false);
    const std::vector<f32> out = render(mixer, 2);
    CHECK_NEAR(out[0], 8192.0 / 32768.0, 1e-6);  // continues with the third frame
}

TEST(Mixer_SurvivesConcurrentUse) {
    Mixer mixer;
    const AudioClipPtr clip = constantClip(1000, 500);
    std::atomic<bool> stop{false};
    std::thread audioThread([&] {
        std::vector<f32> buffer(256 * 2);
        while (!stop) mixer.render(buffer.data(), 256);
    });
    for (int i = 0; i < 3000; ++i) {
        PlayParams p;
        p.loop = (i % 3) == 0;
        const VoiceId id = mixer.play(clip, p);
        mixer.setVolume(id, 0.5f);
        if (i % 2 == 0) mixer.stop(id);
        if (i % 500 == 0) mixer.stopAll();
    }
    stop = true;
    audioThread.join();
    CHECK(mixer.activeVoices() <= Mixer::kMaxVoices);
}

// ============================================================================ AudioEngine

namespace {

/// Last frame's left sample of a buffer rendered after the ramps have settled.
f32 settledLevel(NullAudioDevice& device) {
    device.pump(512);
    return device.pump(512)[2 * 511];
}

}  // namespace

TEST(AudioEngine_DrivesTheDeviceAndSupportsPause) {
    NullAudioDevice device(44100);
    AudioEngine audio;
    REQUIRE(audio.init(&device));
    CHECK(device.running());
    CHECK_EQ(audio.mixer().sampleRate(), 44100u);

    PlayParams p;
    p.loop = true;
    audio.play(constantClip(16384, 1000, 44100), p);
    CHECK_NEAR(device.pump(64)[0], kHalf, 1e-6);

    audio.pause();
    CHECK(!device.running());
    CHECK_NEAR(device.pump(64)[0], 0.0, 1e-9);
    audio.resume();
    CHECK(device.running());
    CHECK_NEAR(device.pump(64)[0], kHalf, 1e-6);

    audio.shutdown();
    CHECK(!device.running());
}

namespace {

class BrokenDevice final : public AudioDevice {
public:
    const char* name() const override { return "broken"; }
    bool start(RenderFunction) override { return false; }
    void stop() override {}
    u32 sampleRate() const override { return 0; }
};

}  // namespace

TEST(AudioEngine_StaysUsableWhenTheDeviceFails) {
    BrokenDevice device;
    AudioEngine audio;
    CHECK(!audio.init(&device));
    CHECK(!audio.deviceRunning());
    CHECK(audio.play(constantClip(1000, 100)).valid());  // still mixes, just nobody listens
    audio.update(0.016f);
    audio.pause();
    audio.resume();
}

TEST(AudioEngine_MusicFadesInAndCrossfades) {
    NullAudioDevice device;
    AudioEngine audio;
    REQUIRE(audio.init(&device));
    const AudioClipPtr songA = constantClip(16384, 4000);
    const AudioClipPtr songB = constantClip(8192, 4000);

    audio.playMusic(songA, 1.0f, 1.0f);
    const VoiceId a = audio.currentMusic();
    REQUIRE(a.valid());
    CHECK_NEAR(settledLevel(device), 0.0, 0.01);  // starts silent
    audio.update(0.5f);
    CHECK_NEAR(settledLevel(device), 0.25, 0.01);
    audio.update(0.5f);
    CHECK_NEAR(settledLevel(device), 0.5, 0.01);

    audio.playMusic(songB, 1.0f, 1.0f);  // cross-fade
    const VoiceId b = audio.currentMusic();
    CHECK(b != a);
    audio.update(0.5f);
    CHECK_NEAR(settledLevel(device), 0.25 + 0.125, 0.02);  // A at half level plus B at half level
    audio.update(0.6f);
    CHECK(!audio.mixer().isPlaying(a));
    CHECK_NEAR(settledLevel(device), 0.25, 0.01);

    audio.stopMusic(0.5f);
    CHECK(!audio.currentMusic().valid());
    audio.update(0.6f);
    CHECK(!audio.mixer().isPlaying(b));
    CHECK_NEAR(settledLevel(device), 0.0, 1e-6);

    audio.playMusic(songA, 0.8f, 0.0f);  // no fade: immediate
    CHECK_NEAR(settledLevel(device), 0.5 * 0.8, 0.01);
    audio.stopMusic(0.0f);
    CHECK(!audio.mixer().isPlaying(audio.currentMusic()));
}
