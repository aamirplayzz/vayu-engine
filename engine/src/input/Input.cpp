#include "vayu/input/Input.h"

namespace vayu {
namespace {
bool isActive(const Touch& t) { return t.phase != TouchPhase::Ended && t.phase != TouchPhase::Cancelled; }
}  // namespace

int Input::indexOfTouch(i32 id) const {
    for (usize i = 0; i < touches_.size(); ++i) {
        if (touches_[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

const Touch* Input::findTouch(i32 id) const {
    const int i = indexOfTouch(id);
    return i >= 0 ? &touches_[static_cast<usize>(i)] : nullptr;
}

bool Input::touchBegan() const {
    for (const Touch& t : touches_) {
        if (t.phase == TouchPhase::Began) return true;
    }
    return false;
}

bool Input::touchEnded() const {
    for (const Touch& t : touches_) {
        if (t.phase == TouchPhase::Ended || t.phase == TouchPhase::Cancelled) return true;
    }
    return false;
}

const Gesture* Input::findGesture(GestureType type) const {
    for (const Gesture& g : gestures_) {
        if (g.type == type) return &g;
    }
    return nullptr;
}

void Input::touchEvent(i32 id, TouchPhase phase, Vec2 position, f64 timeSeconds) {
    int slot = indexOfTouch(id);

    if (phase == TouchPhase::Began) {
        if (slot >= 0) {  // a stale touch with the same id: replace it
            touches_.erase(touches_.begin() + slot);
            extras_.erase(extras_.begin() + slot);
        }
        Touch t;
        t.id = id;
        t.position = position;
        t.startPosition = position;
        t.phase = TouchPhase::Began;
        t.startTime = timeSeconds;
        touches_.push_back(t);
        extras_.push_back(Extra{});
        return;
    }

    if (slot < 0) return;  // event for a touch we never saw begin
    const usize s = static_cast<usize>(slot);
    Touch& t = touches_[s];
    t.delta += position - t.position;
    t.position = position;

    switch (phase) {
        case TouchPhase::Moved:
        case TouchPhase::Stationary:
            if (t.phase != TouchPhase::Began) t.phase = TouchPhase::Moved;
            break;
        case TouchPhase::Ended:
            t.phase = TouchPhase::Ended;
            if (!extras_[s].longPressFired && !extras_[s].pinching) recognizeTapOrSwipe(t, timeSeconds);
            break;
        case TouchPhase::Cancelled:
            t.phase = TouchPhase::Cancelled;
            break;
        case TouchPhase::Began:
            break;
    }
}

void Input::recognizeTapOrSwipe(const Touch& touch, f64 now) {
    const f32 dist = distance(touch.position, touch.startPosition);
    const f64 duration = now - touch.startTime;

    if (dist <= config_.tapSlop * density_ && duration <= config_.tapMaxSeconds) {
        Gesture g;
        g.type = GestureType::Tap;
        g.position = touch.position;
        gestures_.push_back(g);
    } else if (dist >= config_.swipeMinDistance * density_ && duration <= config_.swipeMaxSeconds) {
        Gesture g;
        g.type = GestureType::Swipe;
        g.position = touch.startPosition;
        g.direction = (touch.position - touch.startPosition).normalized();
        g.distance = dist;
        gestures_.push_back(g);
    }
}

void Input::keyEvent(KeyCode key, bool down) {
    const usize k = index(key);
    if (k >= kKeyCount) return;
    if (down && !down_[k]) pressed_[k] = true;
    if (!down && down_[k]) released_[k] = true;
    down_[k] = down;
}

void Input::beginFrame(f64 nowSeconds) {
    // Long press: finger down, hardly moved, held long enough.
    for (usize i = 0; i < touches_.size(); ++i) {
        const Touch& t = touches_[i];
        Extra& extra = extras_[i];
        if (!isActive(t) || extra.longPressFired || extra.pinching) continue;
        const bool held = (nowSeconds - t.startTime) >= config_.longPressSeconds;
        const bool still = distance(t.position, t.startPosition) <= config_.tapSlop * density_;
        if (held && still) {
            extra.longPressFired = true;
            Gesture g;
            g.type = GestureType::LongPress;
            g.position = t.position;
            gestures_.push_back(g);
        }
    }

    // Pinch: use the first two active touches.
    int first = -1;
    int second = -1;
    for (usize i = 0; i < touches_.size(); ++i) {
        if (!isActive(touches_[i])) continue;
        if (first < 0) {
            first = static_cast<int>(i);
        } else {
            second = static_cast<int>(i);
            break;
        }
    }
    if (second < 0) {
        pinchActive_ = false;
        return;
    }
    const Touch& a = touches_[static_cast<usize>(first)];
    const Touch& b = touches_[static_cast<usize>(second)];
    extras_[static_cast<usize>(first)].pinching = true;
    extras_[static_cast<usize>(second)].pinching = true;
    const f32 dist = distance(a.position, b.position);
    if (pinchActive_ && pinchPrevDistance_ > 1.0f && dist > 1.0f) {
        const f32 scale = dist / pinchPrevDistance_;
        if (std::fabs(scale - 1.0f) > 0.001f) {
            Gesture g;
            g.type = GestureType::Pinch;
            g.position = (a.position + b.position) * 0.5f;
            g.scale = scale;
            gestures_.push_back(g);
        }
    }
    pinchActive_ = true;
    pinchPrevDistance_ = dist;
}

void Input::endFrame() {
    for (usize i = touches_.size(); i-- > 0;) {
        if (!isActive(touches_[i])) {
            touches_.erase(touches_.begin() + static_cast<std::ptrdiff_t>(i));
            extras_.erase(extras_.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    for (Touch& t : touches_) {
        t.delta = Vec2{};
        t.phase = TouchPhase::Stationary;
    }
    for (usize k = 0; k < kKeyCount; ++k) {
        pressed_[k] = false;
        released_[k] = false;
    }
    gestures_.clear();
}

}  // namespace vayu
