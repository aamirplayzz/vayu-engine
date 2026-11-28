#pragma once
// Tiny immediate-mode UI for touch screens: labels and buttons drawn in screen pixels.
//
//   Ui ui(renderer, input, engine.config().densityScale);   // once per frame, inside Game::onRender
//   if (ui.button({x, y, w, h}, "Reset")) reset();
//   if (ui.button(rect, "3D", currentScene == 1)) switchTo(1);
//   ui.label("FPS 60", {8, 8});
//   ...
//   if (!ui.coversPoint(touch.position)) spawnBallAt(touch.position);
//
// A button reports a tap when a Tap gesture of this frame lands inside it, and shows its pressed
// state while a finger is down on it. Rectangles are in screen pixels, origin top-left.
#include "vayu/gfx/Renderer.h"
#include "vayu/input/Input.h"

#include <string>
#include <vector>

namespace vayu {

struct UiStyle {
    Color background{0.14f, 0.16f, 0.22f, 0.88f};
    Color backgroundSelected{0.20f, 0.46f, 0.86f, 0.95f};
    Color backgroundPressed{0.32f, 0.36f, 0.48f, 0.95f};
    Color text{1.0f, 1.0f, 1.0f, 1.0f};
    f32 textScale = 3.0f;  // screen pixels per font pixel, before density scaling
};

class Ui {
public:
    Ui(Renderer& renderer, const Input& input, f32 densityScale = 1.0f, const UiStyle& style = {});

    /// Draws a button and returns true when it was tapped this frame.
    bool button(const Rect& rect, const std::string& label, bool selected = false);
    /// Draws text with its top-left corner at `topLeft`. Returns the size of the text in pixels.
    Vec2 label(const std::string& text, Vec2 topLeft, const Color& color);
    Vec2 label(const std::string& text, Vec2 topLeft) { return label(text, topLeft, style_.text); }

    /// True if `point` is inside any button drawn so far this frame (or the registered blocker area).
    bool coversPoint(Vec2 point) const;
    /// Marks an area as UI even though no button was drawn there (a panel behind buttons).
    void block(const Rect& rect) { covered_.push_back(rect); }

    f32 textScale() const { return style_.textScale * density_; }
    const UiStyle& style() const { return style_; }

private:
    Renderer& renderer_;
    const Input& input_;
    f32 density_;
    UiStyle style_;
    std::vector<Rect> covered_;
};

}  // namespace vayu
