#pragma once
// Vayu Showcase: one small game that shows the engine at work. Three scenes, switched with the
// buttons at the bottom of the screen:
//   PHYS  2D rigid bodies (Physics2D + ECS): touch to spawn balls and boxes, a windmill, ramps, sound
//   3D    lit meshes, a spinning-cube component system, orbit camera: drag to look, pinch to zoom
//   MASS  thousands of additive sprites through the batching renderer: + / - change the count
#include "vayu/engine/Engine.h"
#include "vayu/engine/Ui.h"

#include <memory>
#include <string>
#include <vector>

namespace vayu::showcase {

/// One screen of the showcase. Scenes create their entities in enter() and remove them in leave().
class DemoScene {
public:
    virtual ~DemoScene() = default;

    virtual const char* title() const = 0;
    virtual void enter(Engine& engine) = 0;
    virtual void leave(Engine& engine) = 0;
    virtual void update(Engine& engine, f32 dt) = 0;
    virtual void render(Engine& engine) = 0;
    virtual void resize(Engine&, u32, u32) {}
    virtual std::string status(Engine& engine) const = 0;

    // Scene specific buttons (at most three), shown at the right end of the bar.
    virtual int buttonCount() const { return 0; }
    virtual const char* buttonLabel(int) const { return ""; }
    virtual bool buttonSelected(int) const { return false; }
    virtual void buttonPressed(Engine&, int) {}

    /// Screen y (pixels) where the button bar starts. Touches that begin below it belong to the
    /// buttons and must be ignored by the scene; the Showcase sets it before enter() and resize().
    void setUiTop(f32 y) { uiTop_ = y; }

protected:
    f32 uiTop_ = 0.0f;
};

class Showcase final : public Game {
public:
    static constexpr int kSceneCount = 3;

    Showcase();
    ~Showcase() override;

    bool onInit(Engine& engine) override;
    void onUpdate(Engine& engine, f32 dt) override;
    void onRender(Engine& engine, f32 alpha) override;
    void onResize(Engine& engine, u32 width, u32 height) override;
    bool onBackPressed(Engine& engine) override;
    void onShutdown(Engine& engine) override;

    void selectScene(Engine& engine, int index);
    int sceneIndex() const { return current_; }
    DemoScene& scene() { return *scenes_[static_cast<usize>(current_)]; }

    // Layout of the button bar, in screen pixels (origin top-left). Exposed so tests can tap buttons.
    f32 barTop(const Engine& engine) const;
    Rect sceneButtonRect(const Engine& engine, int index) const;
    Rect sceneSpecificButtonRect(const Engine& engine, int index, int count) const;

private:
    f32 buttonWidth(const Engine& engine) const;

    std::vector<std::unique_ptr<DemoScene>> scenes_;
    int current_ = -1;
    int pending_ = -1;
    std::string hud_;
    RenderStats lastStats_;
};

}  // namespace vayu::showcase
