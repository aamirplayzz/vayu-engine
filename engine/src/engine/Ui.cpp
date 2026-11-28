#include "vayu/engine/Ui.h"

#include <algorithm>
#include <cmath>

namespace vayu {

Ui::Ui(Renderer& renderer, const Input& input, f32 densityScale, const UiStyle& style)
    : renderer_(renderer), input_(input), density_(densityScale > 0.0f ? densityScale : 1.0f), style_(style) {}

bool Ui::button(const Rect& rect, const std::string& label, bool selected) {
    covered_.push_back(rect);

    bool pressed = false;
    for (const Touch& t : input_.touches()) {
        const bool down = t.phase == TouchPhase::Began || t.phase == TouchPhase::Moved || t.phase == TouchPhase::Stationary;
        if (down && rect.contains(t.startPosition) && rect.contains(t.position)) pressed = true;
    }
    bool tapped = false;
    for (const Gesture& g : input_.gestures()) {
        if (g.type == GestureType::Tap && rect.contains(g.position)) tapped = true;
    }

    const Color& fill = pressed ? style_.backgroundPressed : (selected ? style_.backgroundSelected : style_.background);
    renderer_.drawScreenQuad(rect.min(), {rect.w, rect.h}, fill);

    // Labels shrink (in whole font pixels) until they fit inside the button.
    f32 scale = textScale();
    Vec2 size = renderer_.measureText(label, scale);
    const f32 maxWidth = rect.w - 8.0f * density_;
    if (size.x > maxWidth && size.x > 0.0f) {
        scale = std::max(1.0f, std::floor(scale * std::max(maxWidth, 0.0f) / size.x));
        size = renderer_.measureText(label, scale);
    }
    renderer_.drawScreenText(label, {rect.x + (rect.w - size.x) * 0.5f, rect.y + (rect.h - size.y) * 0.5f}, scale,
                             style_.text);
    return tapped;
}

Vec2 Ui::label(const std::string& text, Vec2 topLeft, const Color& color) {
    const f32 scale = textScale();
    renderer_.drawScreenText(text, topLeft, scale, color);
    return renderer_.measureText(text, scale);
}

bool Ui::coversPoint(Vec2 point) const {
    for (const Rect& r : covered_) {
        if (r.contains(point)) return true;
    }
    return false;
}

}  // namespace vayu
