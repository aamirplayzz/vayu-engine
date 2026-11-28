// Scene 2: lit 3D meshes, a component driven spin system, a parent/child hierarchy, orbit camera.
#include "ProceduralAssets.h"
#include "Scenes.h"
#include "vayu/engine/RenderComponents.h"
#include "vayu/scene/SceneGraph.h"

#include <algorithm>

namespace vayu::showcase {

namespace {

/// Turns an entity around an axis. Updated by the system in Scene3D::update.
struct Spin {
    Vec3 axis{0.0f, 1.0f, 0.0f};
    f32 speed = 1.0f;  // radians per second
    f32 angle = 0.0f;
};

class Scene3D final : public DemoScene {
public:
    const char* title() const override { return "3D"; }

    void enter(Engine& e) override {
        World& w = e.world();
        if (!cube_) {
            cube_ = e.assets().createMesh(MeshData::cube(1.0f));
            sphere_ = e.assets().createMesh(MeshData::sphere(0.9f, 32, 16));
            ground_ = e.assets().createMesh(MeshData::plane(40.0f, 40.0f));
            checker_ = makeCheckerTexture(e, 256, 16, Color::fromHex(0x6F7C99), Color::fromHex(0x4A5570));
        }

        addMesh(w, ground_, checker_, {0.0f, 0.0f, 0.0f}, 1.0f, colors::white);

        Random& rng = e.random();
        for (int gz = -1; gz <= 1; ++gz) {
            for (int gx = -1; gx <= 1; ++gx) {
                if (gx == 0 && gz == 0) continue;  // the middle belongs to the sphere
                const Entity cube = addMesh(w, cube_, nullptr, {gx * 4.0f, 1.2f, gz * 4.0f}, 1.6f, paletteColor(rng));
                Spin spin;
                spin.axis = Vec3{rng.range(-1.0f, 1.0f), rng.range(0.4f, 1.0f), rng.range(-1.0f, 1.0f)}.normalized();
                spin.speed = rng.range(0.5f, 1.6f) * (rng.chance(0.5f) ? 1.0f : -1.0f);
                w.add<Spin>(cube, spin);
            }
        }

        // A sphere with three small cubes that orbit it as its children.
        centre_ = addMesh(w, sphere_, nullptr, {0.0f, 2.2f, 0.0f}, 1.6f, Color::fromHex(0xF4F4F8));
        Spin around;
        around.axis = {0.0f, 1.0f, 0.0f};
        around.speed = 1.1f;
        w.add<Spin>(centre_, around);
        for (int i = 0; i < 3; ++i) {
            const f32 a = static_cast<f32>(i) * kTwoPi / 3.0f;
            const Entity moon = addMesh(w, cube_, nullptr, {std::cos(a) * 1.7f, 0.0f, std::sin(a) * 1.7f}, 0.35f,
                                        paletteColor(rng));
            // The moon's local scale is relative to its parent (scale 1.6), so compensate.
            w.get<Transform>(moon).scale = Vec3{0.22f, 0.22f, 0.22f};
            scene::setParent(w, moon, centre_);
        }
    }

    void leave(Engine& e) override {
        for (const Entity ent : entities_) e.world().destroyLater(ent);
        e.world().flushDestroyed();
        entities_.clear();
        centre_ = kNullEntity;
    }

    void update(Engine& e, f32 dt) override {
        World& w = e.world();
        w.each<Transform, Spin>([dt](Entity, Transform& t, Spin& s) {
            s.angle += s.speed * dt;
            t.rotation = Quat::fromAxisAngle(s.axis, s.angle);
        });
        time_ += dt;
        if (Transform* t = w.tryGet<Transform>(centre_)) t->position.y = 2.2f + std::sin(time_ * 1.7f) * 0.45f;

        // Orbit camera: one finger turns it, two fingers zoom, and it drifts when left alone.
        const Input& in = e.input();
        usize fingers = 0;
        Vec2 drag;
        for (const Touch& t : in.touches()) {
            const bool down = t.phase == TouchPhase::Began || t.phase == TouchPhase::Moved ||
                              t.phase == TouchPhase::Stationary;
            if (!down || t.startPosition.y >= uiTop_) continue;
            ++fingers;
            drag = t.delta;
        }
        if (fingers == 1) {
            yaw_ -= drag.x * 0.007f;
            pitch_ = clamp(pitch_ + drag.y * 0.006f, 0.12f, 1.45f);
        } else if (fingers == 0) {
            yaw_ += dt * 0.22f;
        }
        for (const Gesture& g : in.gestures()) {
            if (g.type == GestureType::Pinch && g.scale > 0.0f) distance_ = clamp(distance_ / g.scale, 6.0f, 32.0f);
        }
    }

    void render(Engine& e) override {
        Camera3D cam;
        const Vec3 target{0.0f, 1.6f, 0.0f};
        cam.target = target;
        // A tall (portrait) screen sees less to the sides, so step back a little to keep the scene in view.
        const Vec2 screen = e.screenSize();
        const f32 aspect = screen.y > 0.0f ? screen.x / screen.y : 1.0f;
        const f32 back = aspect < 1.0f ? 1.0f + (1.0f / aspect - 1.0f) * 0.55f : 1.0f;
        cam.position = target + Vec3{std::cos(pitch_) * std::sin(yaw_), std::sin(pitch_), std::cos(pitch_) * std::cos(yaw_)} *
                                    (distance_ * back);
        cam.fovY = radians(55.0f);
        cam.farPlane = 150.0f;
        e.renderer().setCamera(cam);

        Light light;
        light.direction = Vec3{-0.5f, -1.0f, -0.35f}.normalized();
        light.ambient = Color(0.30f, 0.32f, 0.40f, 1.0f);
        e.renderer().setLight(light);

        renderScene(e.world(), e.renderer());
    }

    std::string status(Engine& e) const override {
        u32 meshes = 0;
        e.world().each<MeshRenderer>([&](Entity, MeshRenderer&) { ++meshes; });
        return "MESHES " + std::to_string(meshes);
    }

private:
    Entity addMesh(World& w, const MeshPtr& mesh, const TexturePtr& texture, Vec3 position, f32 scale, const Color& tint) {
        const Entity ent = w.create();
        Transform t;
        t.position = position;
        t.scale = {scale, scale, scale};
        w.add<Transform>(ent, t);
        MeshRenderer m;
        m.mesh = mesh;
        m.texture = texture;
        m.tint = tint;
        w.add<MeshRenderer>(ent, m);
        entities_.push_back(ent);
        return ent;
    }

    MeshPtr cube_;
    MeshPtr sphere_;
    MeshPtr ground_;
    TexturePtr checker_;
    std::vector<Entity> entities_;
    Entity centre_ = kNullEntity;
    f32 yaw_ = 0.7f;
    f32 pitch_ = 0.5f;
    f32 distance_ = 16.0f;
    f32 time_ = 0.0f;
};

}  // namespace

std::unique_ptr<DemoScene> makeScene3D() { return std::make_unique<Scene3D>(); }

}  // namespace vayu::showcase
