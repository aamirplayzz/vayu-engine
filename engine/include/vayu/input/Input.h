#pragma once
// Multi-touch, keys, accelerometer and gesture recognition.
//
// Frame protocol (driven by Engine::tick):
//   platform events -> touchEvent()/keyEvent()  (any time between frames)
//   beginFrame(now)    runs time-based recognisers (long press, pinch)
//   ... game code reads touches(), gestures(), keyPressed() ...
//   endFrame()         clears one-frame state
//
// Touch positions are in pixels with the origin at the top-left corner of the screen.
#include "vayu/core/Types.h"
#include "vayu/math/Vec3.h"

#include <vector>

namespace vayu {

enum class TouchPhase : u8 { Began, Moved, Stationary, Ended, Cancelled };

struct Touch {
    i32 id = -1;
    Vec2 position;
    Vec2 startPosition;
    Vec2 delta;  // movement accumulated since the previous frame
    TouchPhase phase = TouchPhase::Ended;
    f64 startTime = 0.0;
};

enum class KeyCode : u8 { Unknown, Back, Menu, Space, Enter, Escape, Left, Right, Up, Down, VolumeUp, VolumeDown, Count };

enum class GestureType : u8 { Tap, LongPress, Swipe, Pinch };

struct Gesture {
    GestureType type = GestureType::Tap;
    Vec2 position;       // tap / long-press point, swipe start, pinch centre
    Vec2 direction;      // swipe: unit vector (screen space, y points down)
    f32 distance = 0.0f; // swipe length in pixels
    f32 scale = 1.0f;    // pinch: distance ratio versus the previous frame (>1 = fingers spreading)
};

/// Thresholds in density-independent pixels (multiplied by the screen density scale).
struct InputConfig {
    f32 tapSlop = 12.0f;
    f32 tapMaxSeconds = 0.30f;
    f32 longPressSeconds = 0.50f;
    f32 swipeMinDistance = 48.0f;
    f32 swipeMaxSeconds = 0.60f;
};

class Input {
public:
    void setConfig(const InputConfig& config) { config_ = config; }
    /// Screen density relative to 160 dpi (Android: dpi / 160).
    void setDensityScale(f32 scale) { density_ = scale > 0.0f ? scale : 1.0f; }

    // ---- fed by the platform layer
    void touchEvent(i32 id, TouchPhase phase, Vec2 position, f64 timeSeconds);
    void keyEvent(KeyCode key, bool down);
    void accelerometerEvent(Vec3 gravity) { accelerometer_ = gravity; }

    // ---- frame protocol
    void beginFrame(f64 nowSeconds);
    void endFrame();

    // ---- queries
    const std::vector<Touch>& touches() const { return touches_; }
    const Touch* primaryTouch() const { return touches_.empty() ? nullptr : &touches_.front(); }
    const Touch* findTouch(i32 id) const;
    bool touchBegan() const;
    bool touchEnded() const;

    bool keyDown(KeyCode key) const { return down_[index(key)]; }
    bool keyPressed(KeyCode key) const { return pressed_[index(key)]; }
    bool keyReleased(KeyCode key) const { return released_[index(key)]; }

    const std::vector<Gesture>& gestures() const { return gestures_; }
    const Gesture* findGesture(GestureType type) const;

    Vec3 accelerometer() const { return accelerometer_; }

private:
    struct Extra {
        bool longPressFired = false;
        bool pinching = false;
    };

    static constexpr usize kKeyCount = static_cast<usize>(KeyCode::Count);
    static usize index(KeyCode key) { return static_cast<usize>(key); }

    int indexOfTouch(i32 id) const;
    void recognizeTapOrSwipe(const Touch& touch, f64 now);

    InputConfig config_;
    f32 density_ = 1.0f;

    std::vector<Touch> touches_;
    std::vector<Extra> extras_;  // parallel to touches_
    std::vector<Gesture> gestures_;
    bool down_[kKeyCount] = {};
    bool pressed_[kKeyCount] = {};
    bool released_[kKeyCount] = {};
    Vec3 accelerometer_;

    bool pinchActive_ = false;
    f32 pinchPrevDistance_ = 0.0f;
};

}  // namespace vayu
