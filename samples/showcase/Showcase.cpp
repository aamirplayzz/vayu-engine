#include "Showcase.h"

#include "Scenes.h"
#include "vayu/core/Log.h"

#include <algorithm>

namespace vayu::showcase {

namespace {

constexpr const char* kSceneLabels[Showcase::kSceneCount] = {"PHYS", "3D", "MASS"};

constexpr f32 kRowDp = 52.0f;       // button height
constexpr f32 kMarginDp = 6.0f;
constexpr f32 kBottomInsetDp = 14.0f;  // keeps the buttons clear of the system gesture area
constexpr f32 kMaxButtonDp = 96.0f;

}  // namespace

Showcase::Showcase() = default;
Showcase::~Showcase() = default;

// ------------------------------------------------------------------ bar layout

f32 Showcase::barTop(const Engine& e) const {
    return e.screenSize().y - e.dp(kRowDp + 2.0f * kMarginDp + kBottomInsetDp);
}

f32 Showcase::buttonWidth(const Engine& e) const {
    const f32 slots = static_cast<f32>(kSceneCount + 3);  // room for three scene specific buttons
    const f32 margin = e.dp(kMarginDp);
    return std::min(e.dp(kMaxButtonDp), (e.screenSize().x - margin * (slots + 1.0f)) / slots);
}

Rect Showcase::sceneButtonRect(const Engine& e, int index) const {
    const f32 margin = e.dp(kMarginDp);
    const f32 w = buttonWidth(e);
    return {margin + static_cast<f32>(index) * (w + margin), barTop(e) + margin, w, e.dp(kRowDp)};
}

Rect Showcase::sceneSpecificButtonRect(const Engine& e, int index, int count) const {
    const f32 margin = e.dp(kMarginDp);
    const f32 w = buttonWidth(e);
    const f32 x = e.screenSize().x - margin - w - static_cast<f32>(count - 1 - index) * (w + margin);
    return {x, barTop(e) + margin, w, e.dp(kRowDp)};
}

// ------------------------------------------------------------------ game callbacks

bool Showcase::onInit(Engine& e) {
    scenes_.push_back(makePhysicsScene());
    scenes_.push_back(makeScene3D());
    scenes_.push_back(makeStressScene());
    selectScene(e, 0);
    return true;
}

void Showcase::onShutdown(Engine& e) {
    if (current_ >= 0) scene().leave(e);
    current_ = -1;
    scenes_.clear();
}

void Showcase::selectScene(Engine& e, int index) {
    if (index < 0 || index >= kSceneCount) return;
    if (current_ == index) return;
    if (current_ >= 0) scene().leave(e);
    current_ = index;
    scene().setUiTop(barTop(e));
    scene().enter(e);
    VAYU_LOGI("showcase", "scene '%s'", scene().title());
}

void Showcase::onResize(Engine& e, u32 width, u32 height) {
    if (current_ < 0) return;
    scene().setUiTop(barTop(e));
    scene().resize(e, width, height);
}

bool Showcase::onBackPressed(Engine& e) {
    if (current_ == 0) return false;  // on the first scene Back leaves the app
    pending_ = 0;
    (void)e;
    return true;
}

void Showcase::onUpdate(Engine& e, f32 dt) {
    lastStats_ = e.renderer().stats();  // still holds the previous frame's numbers: beginFrame resets them
    if (pending_ >= 0) {
        selectScene(e, pending_);
        pending_ = -1;
    }
    scene().setUiTop(barTop(e));
    scene().update(e, dt);
}

void Showcase::onRender(Engine& e, f32) {
    scene().render(e);

    Renderer& r = e.renderer();
    const Vec2 screen = e.screenSize();
    UiStyle style;
    style.textScale = 3.0f;
    Ui ui(r, e.input(), e.config().densityScale, style);

    // Button bar.
    const f32 top = barTop(e);
    r.drawScreenQuad({0.0f, top}, {screen.x, screen.y - top}, Color(0.04f, 0.05f, 0.08f, 0.80f));
    ui.block({0.0f, top, screen.x, screen.y - top});
    for (int i = 0; i < kSceneCount; ++i) {
        if (ui.button(sceneButtonRect(e, i), kSceneLabels[i], i == current_)) pending_ = i;
    }
    const int count = std::min(scene().buttonCount(), 3);
    int pressed = -1;
    for (int i = 0; i < count; ++i) {
        if (ui.button(sceneSpecificButtonRect(e, i, count), scene().buttonLabel(i), scene().buttonSelected(i))) pressed = i;
    }
    if (pressed >= 0) scene().buttonPressed(e, pressed);

    // Heads-up display: short lines so that it also fits a narrow phone screen.
    const f32 pad = e.dp(8.0f);
    const std::string lines[3] = {
        std::string(scene().title()) + "  FPS " + std::to_string(static_cast<int>(e.fps() + 0.5)),
        scene().status(e),
        "DRAWS " + std::to_string(lastStats_.drawCalls) + "  TRIS " + std::to_string(lastStats_.triangles)};
    const f32 scale = ui.textScale();
    const f32 lineGap = e.dp(4.0f);
    f32 width = 0.0f;
    f32 height = pad;
    for (const std::string& line : lines) {
        const Vec2 size = r.measureText(line, scale);
        width = std::max(width, size.x);
        height += size.y + lineGap;
    }
    r.drawScreenQuad({pad * 0.5f, pad * 0.5f}, {width + pad, height}, Color(0.0f, 0.0f, 0.0f, 0.45f));
    f32 y = pad;
    for (int i = 0; i < 3; ++i) {
        const Color color = i == 0 ? colors::white : Color(0.75f, 0.85f, 1.0f, 1.0f);
        y += ui.label(lines[i], {pad, y}, color).y + lineGap;
    }
}

}  // namespace vayu::showcase
