// Scene 3: thousands of additive sprites through the batching renderer. Touch pulls them in.
#include "ProceduralAssets.h"
#include "Scenes.h"

#include <algorithm>

namespace vayu::showcase {

namespace {

constexpr usize kStep = 500;
constexpr usize kMaxParticles = 12000;

struct Particle {
    Vec2 position;
    Vec2 velocity;
    f32 size = 0.5f;
    Color color;
};

class StressScene final : public DemoScene {
public:
    const char* title() const override { return "MASS"; }

    void enter(Engine& e) override {
        if (!glow_) glow_ = makeGlowTexture(e);
        particles_.clear();
        addParticles(e, 1500);
    }

    void leave(Engine&) override { particles_.clear(); }

    void update(Engine& e, f32 dt) override {
        const Vec2 half = visibleWorldSize(e) * 0.5f;
        const f32 floorY = -half.y + (e.screenSize().y > 0.0f ? (e.screenSize().y - uiTop_) / e.screenSize().y : 0.0f) * half.y * 2.0f;

        std::vector<Vec2> pulls;
        for (const Touch& t : e.input().touches()) {
            const bool down = t.phase == TouchPhase::Began || t.phase == TouchPhase::Moved ||
                              t.phase == TouchPhase::Stationary;
            if (down && t.startPosition.y < uiTop_) pulls.push_back(screenToWorld(e, t.position));
        }

        for (Particle& p : particles_) {
            for (const Vec2& pull : pulls) {
                const Vec2 d = pull - p.position;
                const f32 dist = std::max(d.length(), 0.5f);
                p.velocity += d * (60.0f / (dist * dist + 4.0f)) * dt;
            }
            const f32 speed = p.velocity.length();
            if (speed > 14.0f) p.velocity = p.velocity * (14.0f / speed);
            p.position += p.velocity * dt;
            if (p.position.x < -half.x) { p.position.x = -half.x; p.velocity.x = std::fabs(p.velocity.x); }
            if (p.position.x > half.x) { p.position.x = half.x; p.velocity.x = -std::fabs(p.velocity.x); }
            if (p.position.y < floorY) { p.position.y = floorY; p.velocity.y = std::fabs(p.velocity.y); }
            if (p.position.y > half.y) { p.position.y = half.y; p.velocity.y = -std::fabs(p.velocity.y); }
        }
    }

    void render(Engine& e) override {
        Renderer& r = e.renderer();
        r.setCamera(fitCamera(e));
        SpriteDraw d;
        d.texture = glow_.get();
        d.blend = SpriteBlend::Additive;
        for (const Particle& p : particles_) {
            d.position = p.position;
            d.size = {p.size, p.size};
            d.color = p.color;
            r.drawSprite(d);
        }
    }

    std::string status(Engine&) const override { return "SPRITES " + std::to_string(particles_.size()); }

    int buttonCount() const override { return 2; }
    const char* buttonLabel(int i) const override { return i == 0 ? "+" : "-"; }
    void buttonPressed(Engine& e, int i) override {
        if (i == 0) {
            addParticles(e, std::min(kStep, kMaxParticles - particles_.size()));
        } else {
            particles_.resize(particles_.size() > kStep ? particles_.size() - kStep : 0);
        }
    }

private:
    void addParticles(Engine& e, usize count) {
        Random& rng = e.random();
        const Vec2 half = visibleWorldSize(e) * 0.5f;
        for (usize i = 0; i < count; ++i) {
            Particle p;
            p.position = {rng.range(-half.x, half.x), rng.range(-half.y, half.y)};
            const f32 angle = rng.range(0.0f, kTwoPi);
            const f32 speed = rng.range(1.0f, 6.0f);
            p.velocity = {std::cos(angle) * speed, std::sin(angle) * speed};
            p.size = rng.range(0.5f, 1.4f);
            p.color = paletteColor(rng).withAlpha(0.55f);
            particles_.push_back(p);
        }
    }

    TexturePtr glow_;
    std::vector<Particle> particles_;
};

}  // namespace

std::unique_ptr<DemoScene> makeStressScene() { return std::make_unique<StressScene>(); }

}  // namespace vayu::showcase
