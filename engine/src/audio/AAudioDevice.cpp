#include "vayu/audio/AAudioDevice.h"

#include "vayu/core/Log.h"

#include <utility>

namespace vayu {

namespace {
constexpr int kRetryDelayFrames = 120;  // wait about two seconds before trying to reopen a failed stream
}

AAudioDevice::~AAudioDevice() { stop(); }

bool AAudioDevice::start(RenderFunction render) {
    stop();
    render_ = std::move(render);
    needsRestart_.store(false);
    framesUntilRetry_ = 0;
    if (!openStream(0)) {  // 0 = the device's native rate: the lowest latency path
        render_ = nullptr;
        return false;
    }
    return true;
}

void AAudioDevice::stop() {
    if (stream_) {
        AAudioStream_requestStop(stream_);
        AAudioStream_close(stream_);  // returns after the audio callback has finished
        stream_ = nullptr;
    }
    render_ = nullptr;
    needsRestart_.store(false);
}

bool AAudioDevice::openStream(u32 requestedRate) {
    AAudioStreamBuilder* builder = nullptr;
    aaudio_result_t result = AAudio_createStreamBuilder(&builder);
    if (result != AAUDIO_OK) {
        VAYU_LOGE("aaudio", "cannot create a stream builder: %s", AAudio_convertResultToText(result));
        return false;
    }
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    if (requestedRate > 0) AAudioStreamBuilder_setSampleRate(builder, static_cast<int32_t>(requestedRate));
    AAudioStreamBuilder_setDataCallback(builder, &AAudioDevice::onData, this);
    AAudioStreamBuilder_setErrorCallback(builder, &AAudioDevice::onError, this);

    AAudioStream* stream = nullptr;
    result = AAudioStreamBuilder_openStream(builder, &stream);
    AAudioStreamBuilder_delete(builder);
    if (result != AAUDIO_OK) {
        VAYU_LOGE("aaudio", "cannot open the output stream: %s", AAudio_convertResultToText(result));
        return false;
    }

    // Two bursts of buffering: low latency, and still safe against crackling on most phones.
    const int32_t burst = AAudioStream_getFramesPerBurst(stream);
    if (burst > 0) AAudioStream_setBufferSizeInFrames(stream, burst * 2);

    result = AAudioStream_requestStart(stream);
    if (result != AAUDIO_OK) {
        VAYU_LOGE("aaudio", "cannot start the output stream: %s", AAudio_convertResultToText(result));
        AAudioStream_close(stream);
        return false;
    }
    stream_ = stream;
    sampleRate_ = static_cast<u32>(AAudioStream_getSampleRate(stream));
    VAYU_LOGI("aaudio", "output stream open: %u Hz, %d frames per burst", sampleRate_, static_cast<int>(burst));
    return true;
}

void AAudioDevice::update() {
    if (!needsRestart_.load() || !render_) return;
    if (framesUntilRetry_ > 0) {
        --framesUntilRetry_;
        return;
    }
    VAYU_LOGW("aaudio", "the output stream was lost: reopening it");
    if (stream_) {
        AAudioStream_close(stream_);
        stream_ = nullptr;
    }
    // Ask for the old rate first so that the mixer keeps playing at the right pitch.
    if (openStream(sampleRate_) || openStream(0)) {
        needsRestart_.store(false);
    } else {
        framesUntilRetry_ = kRetryDelayFrames;
        VAYU_LOGE("aaudio", "could not reopen the output stream; will try again");
    }
}

aaudio_data_callback_result_t AAudioDevice::onData(AAudioStream*, void* userData, void* audioData, int32_t numFrames) {
    auto* self = static_cast<AAudioDevice*>(userData);
    if (numFrames > 0 && self->render_) self->render_(static_cast<f32*>(audioData), static_cast<u32>(numFrames));
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void AAudioDevice::onError(AAudioStream*, void* userData, aaudio_result_t) {
    // Runs on a helper thread and must not close the stream itself: update() does that on the game thread.
    static_cast<AAudioDevice*>(userData)->needsRestart_.store(true);
}

}  // namespace vayu
