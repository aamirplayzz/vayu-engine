#pragma once
// Clocks, fixed-timestep accumulator and frame statistics.
#include "vayu/core/Types.h"

#include <chrono>
#include <cmath>

namespace vayu {

/// Monotonic time in seconds.
inline double nowSeconds() {
    using Clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

class Stopwatch {
public:
    Stopwatch() : start_(nowSeconds()) {}
    void reset() { start_ = nowSeconds(); }
    double elapsed() const { return nowSeconds() - start_; }

private:
    double start_;
};

/// Turns variable frame times into a whole number of fixed simulation steps.
/// If the app falls behind by more than `maxStepsPerFrame` the backlog is dropped
/// (avoids the "spiral of death" on slow devices).
class FixedTimestep {
public:
    explicit FixedTimestep(double hz = 60.0, int maxStepsPerFrame = 5)
        : step_(1.0 / hz), maxSteps_(maxStepsPerFrame) {}

    int advance(double frameDt) {
        accumulator_ += frameDt;
        int steps = 0;
        while (accumulator_ >= step_ && steps < maxSteps_) {
            accumulator_ -= step_;
            ++steps;
        }
        if (accumulator_ >= step_) accumulator_ = std::fmod(accumulator_, step_);
        return steps;
    }

    double step() const { return step_; }
    /// Fraction [0,1) of the next step already accumulated; use for render interpolation.
    double alpha() const { return accumulator_ / step_; }
    void reset() { accumulator_ = 0.0; }

private:
    double step_;
    int maxSteps_;
    double accumulator_ = 0.0;
};

/// Tracks last frame time and a smoothed FPS value.
class FrameTimer {
public:
    void tick(double dt) {
        delta_ = dt;
        ++frames_;
        if (dt > 0.0) {
            const double instant = 1.0 / dt;
            fps_ = (frames_ == 1) ? instant : fps_ + (instant - fps_) * 0.1;
        }
    }
    double delta() const { return delta_; }
    double fps() const { return fps_; }
    u64 frameCount() const { return frames_; }

private:
    double delta_ = 0.0;
    double fps_ = 0.0;
    u64 frames_ = 0;
};

}  // namespace vayu
