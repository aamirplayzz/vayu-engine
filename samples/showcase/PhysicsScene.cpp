// Scene 1: 2D rigid bodies. Touch to spawn balls and boxes; they bounce off ramps and a windmill.
#include "ProceduralAssets.h"
#include "Scenes.h"
#include "vayu/engine/RenderComponents.h"

#include <algorithm>
#include <deque>

namespace vayu::showcase {

namespace {

constexpr usize kMaxBodies = 220;
constexpr f32 kSpawnInterval = 0.05f;

class PhysicsScene final : public DemoScene {
public:
    const char* title() const override { return "PHYSICS"; }

    void enter(Engine& e) override {
        e.physics().config().gravity = {0.0f, -18.0f};
        if (!disc_) {
            disc_ = makeDiscTexture(e);
            box_ = makeBoxTexture(e);
            blips_.push_back(makeBlip(520.0f, 0.09f));
            blips_.push_back(makeBlip(700.0f, 0.08f));
            blips_.push_back(makeBlip(930.0f, 0.07f));
        }
        buildStatics(e);
        listener_ = e.events().subscribe<ContactBegan>([this, &e](const ContactBegan& c) { onContact(e, c); });
        listening_ = true;
    }

    void leave(Engine& e) override {
        if (listening_) e.events().unsubscribe<ContactBegan>(listener_);
        listening_ = false;
        for (const Entity ent : statics_) e.world().destroy(ent);
        for (const Entity ent : bodies_) e.world().destroy(ent);
        statics_.clear();
        bodies_.clear();
    }

    void resize(Engine& e, u32, u32) override {
        for (const Entity ent : statics_) e.world().destroy(ent);
        statics_.clear();
        buildStatics(e);
    }

    void update(Engine& e, f32 dt) override {
        soundsThisFrame_ = 0;
        cooldown_ -= dt;
        for (const Touch& t : e.input().touches()) {
            if (t.startPosition.y >= uiTop_) continue;  // the finger went down on the button bar
            const bool down = t.phase == TouchPhase::Began || t.phase == TouchPhase::Moved ||
                              t.phase == TouchPhase::Stationary;
            if (!down) continue;
            if (t.phase == TouchPhase::Began || cooldown_ <= 0.0f) {
                spawn(e, screenToWorld(e, t.position));
                cooldown_ = kSpawnInterval;
            }
        }
        cull(e);
    }

    void render(Engine& e) override {
        e.renderer().setCamera(fitCamera(e));
        renderScene(e.world(), e.renderer());
        if (debug_) drawPhysicsDebug(e.physics(), e.renderer());
    }

    std::string status(Engine&) const override { return "BODIES " + std::to_string(bodies_.size()); }

    int buttonCount() const override { return 3; }
    const char* buttonLabel(int i) const override {
        static const char* kLabels[] = {"CLR", "DBG", "SND"};
        return kLabels[i];
    }
    bool buttonSelected(int i) const override { return i == 1 ? debug_ : (i == 2 ? sound_ : false); }
    void buttonPressed(Engine& e, int i) override {
        if (i == 0) {
            for (const Entity ent : bodies_) e.world().destroy(ent);
            bodies_.clear();
        } else if (i == 1) {
            debug_ = !debug_;
        } else {
            sound_ = !sound_;
        }
    }

private:
    Entity addFixedBox(Engine& e, Vec2 center, Vec2 half, f32 angle, const Color& color,
                       BodyType type = BodyType::Static, f32 spin = 0.0f) {
        World& w = e.world();
        const Entity ent = w.create();
        Transform t;
        t.position = {center.x, center.y, 0.0f};
        t.setRotationZ(angle);
        w.add<Transform>(ent, t);
        SpriteRenderer s;
        s.texture = box_;
        s.size = {half.x * 2.0f, half.y * 2.0f};
        s.color = color;
        s.layer = 0;
        w.add<SpriteRenderer>(ent, s);
        BodyDesc d;
        d.type = type;
        d.shape = Shape::box(half.x, half.y);
        d.position = center;
        d.angle = angle;
        d.angularVelocity = spin;
        d.friction = 0.6f;
        d.restitution = 0.2f;
        e.physicsSystem().attach(ent, d);
        statics_.push_back(ent);
        return ent;
    }

    void buildStatics(Engine& e) {
        const Vec2 ws = visibleWorldSize(e);
        const Vec2 screen = e.screenSize();
        const f32 hw = ws.x * 0.5f;
        const f32 hh = ws.y * 0.5f;
        const f32 uiFraction = screen.y > 0.0f ? (screen.y - uiTop_) / screen.y : 0.0f;
        floorTop_ = -hh + uiFraction * ws.y;
        halfWidth_ = hw;
        const f32 playHeight = hh - floorTop_;

        const Color wall = Color::fromHex(0x3A4358);
        addFixedBox(e, {0.0f, floorTop_ - 0.5f}, {hw + 3.0f, 0.5f}, 0.0f, wall);
        addFixedBox(e, {-hw - 0.5f, 0.0f}, {0.5f, hh + 6.0f}, 0.0f, wall);
        addFixedBox(e, {hw + 0.5f, 0.0f}, {0.5f, hh + 6.0f}, 0.0f, wall);

        const Color ramp = Color::fromHex(0x5C6B8A);
        {  // left ramp, sloping down to the right
            const f32 x0 = -hw * 0.95f;
            const f32 x1 = -hw * 0.10f;
            addFixedBox(e, {(x0 + x1) * 0.5f, floorTop_ + playHeight * 0.62f}, {(x1 - x0) * 0.5f, 0.25f}, -0.30f, ramp);
        }
        {  // right ramp, sloping down to the left
            const f32 x0 = hw * 0.10f;
            const f32 x1 = hw * 0.95f;
            addFixedBox(e, {(x0 + x1) * 0.5f, floorTop_ + playHeight * 0.38f}, {(x1 - x0) * 0.5f, 0.25f}, 0.30f, ramp);
        }
        {  // the windmill: a kinematic bar that turns by itself and carries what lands on it
            const f32 arm = std::min(3.4f, hw * 0.5f);
            const Entity mill = addFixedBox(e, {0.0f, floorTop_ + 3.4f}, {arm, 0.22f}, 0.0f, Color::fromHex(0xFF8A5B),
                                            BodyType::Kinematic, 1.5f);
            e.world().get<SpriteRenderer>(mill).layer = 2;
        }
    }

    void spawn(Engine& e, Vec2 position) {
        Random& rng = e.random();
        World& w = e.world();
        const bool ball = rng.chance(0.55f);
        const Entity ent = w.create();
        Transform t;
        t.position = {position.x, position.y, 0.0f};
        w.add<Transform>(ent, t);

        SpriteRenderer s;
        s.color = paletteColor(rng);
        s.layer = 1;
        BodyDesc d;
        d.position = position;
        d.restitution = 0.35f;
        d.friction = 0.4f;
        d.velocity = {rng.range(-2.0f, 2.0f), rng.range(-1.0f, 1.0f)};
        d.angularVelocity = rng.range(-3.0f, 3.0f);
        if (ball) {
            const f32 r = rng.range(0.35f, 0.65f);
            s.texture = disc_;
            s.size = {r * 2.0f, r * 2.0f};
            d.shape = Shape::circle(r);
        } else {
            const f32 hx = rng.range(0.3f, 0.6f);
            const f32 hy = rng.range(0.3f, 0.6f);
            s.texture = box_;
            s.size = {hx * 2.0f, hy * 2.0f};
            d.shape = Shape::box(hx, hy);
        }
        w.add<SpriteRenderer>(ent, s);
        e.physicsSystem().attach(ent, d);
        bodies_.push_back(ent);
    }

    void cull(Engine& e) {
        World& w = e.world();
        while (!bodies_.empty() && (bodies_.size() > kMaxBodies || !w.alive(bodies_.front()))) {
            w.destroy(bodies_.front());  // the oldest goes first
            bodies_.pop_front();
        }
        for (usize i = 0; i < bodies_.size();) {  // bodies that ended up outside the world after a resize
            const Entity ent = bodies_[i];
            const Transform* t = w.tryGet<Transform>(ent);
            const bool lost = !t || t->position.y < floorTop_ - 8.0f || std::fabs(t->position.x) > halfWidth_ + 4.0f;
            if (lost) {
                w.destroy(ent);
                bodies_.erase(bodies_.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
    }

    void onContact(Engine& e, const ContactBegan& c) {
        if (!sound_ || c.contact.sensor || c.contact.impulse < 1.0f || soundsThisFrame_ >= 4) return;
        ++soundsThisFrame_;
        PlayParams p;
        p.volume = clamp(c.contact.impulse * 0.06f, 0.05f, 0.5f);
        p.pitch = e.random().range(0.85f, 1.25f);
        p.pan = clamp(c.contact.point.x / std::max(halfWidth_, 1.0f), -1.0f, 1.0f) * 0.6f;
        e.audio().play(blips_[static_cast<usize>(e.random().rangeInt(0, static_cast<i32>(blips_.size()) - 1))], p);
    }

    TexturePtr disc_;
    TexturePtr box_;
    std::vector<AudioClipPtr> blips_;
    std::vector<Entity> statics_;
    std::deque<Entity> bodies_;
    EventBus::ListenerId listener_ = 0;
    bool listening_ = false;
    bool debug_ = false;
    bool sound_ = true;
    f32 cooldown_ = 0.0f;
    f32 floorTop_ = -10.0f;
    f32 halfWidth_ = 10.0f;
    int soundsThisFrame_ = 0;
};

}  // namespace

std::unique_ptr<DemoScene> makePhysicsScene() { return std::make_unique<PhysicsScene>(); }

Vec2 visibleWorldSize(const Engine& engine) {
    const Vec2 s = engine.screenSize();
    const f32 aspect = (s.x > 0.0f && s.y > 0.0f) ? s.x / s.y : 1.0f;
    return aspect >= 1.0f ? Vec2{20.0f * aspect, 20.0f} : Vec2{20.0f, 20.0f / aspect};
}

Camera2D fitCamera(const Engine& engine) {
    const Vec2 ws = visibleWorldSize(engine);
    Camera2D cam;
    cam.position = {0.0f, 0.0f};
    cam.viewHeight = ws.y;
    cam.aspect = ws.x / ws.y;
    return cam;
}

Vec2 screenToWorld(const Engine& engine, Vec2 pixel) {
    const Vec2 s = engine.screenSize();
    const Vec2 ws = visibleWorldSize(engine);
    if (s.x <= 0.0f || s.y <= 0.0f) return {0.0f, 0.0f};
    return {(pixel.x / s.x - 0.5f) * ws.x, (0.5f - pixel.y / s.y) * ws.y};
}

}  // namespace vayu::showcase
