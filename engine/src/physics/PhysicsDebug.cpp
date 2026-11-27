#include "vayu/physics/PhysicsSystem.h"

namespace vayu {
namespace {

Color colorFor(const Physics2D& physics, BodyId id) {
    switch (physics.type(id)) {
        case BodyType::Static: return Color::fromHex(0x8DA0A8);
        case BodyType::Kinematic: return Color::fromHex(0xF2C14E);
        case BodyType::Dynamic: break;
    }
    return physics.isAwake(id) ? Color::fromHex(0x5BD67B) : Color::fromHex(0x4C7FD6);
}

}  // namespace

void drawPhysicsDebug(const Physics2D& physics, Renderer& renderer, const PhysicsDebugOptions& options) {
    const f32 w = options.lineWidth;
    physics.forEachBody([&](BodyId id) {
        const Vec2 p = physics.position(id);
        const f32 angle = physics.angle(id);
        const Shape& shape = physics.shape(id);
        const Color color = colorFor(physics, id);
        const phys::Pose2D pose(p, angle);

        if (shape.type == ShapeType::Circle) {
            constexpr int kSegments = 20;
            Vec2 previous = pose.apply({shape.radius, 0.0f});
            for (int i = 1; i <= kSegments; ++i) {
                const f32 a = kTwoPi * static_cast<f32>(i) / static_cast<f32>(kSegments);
                const Vec2 next = pose.apply({std::cos(a) * shape.radius, std::sin(a) * shape.radius});
                renderer.drawLine(previous, next, w, color, options.layer);
                previous = next;
            }
            renderer.drawLine(p, pose.apply({shape.radius, 0.0f}), w, color, options.layer);  // shows the rotation
        } else {
            const Vec2 h = shape.halfExtents;
            const Vec2 corners[4] = {pose.apply({-h.x, -h.y}), pose.apply({h.x, -h.y}), pose.apply({h.x, h.y}),
                                     pose.apply({-h.x, h.y})};
            for (int i = 0; i < 4; ++i) renderer.drawLine(corners[i], corners[(i + 1) & 3], w, color, options.layer);
        }

        if (options.drawBounds) {
            const Rect b = physics.bounds(id);
            const Color faint{color.r, color.g, color.b, 0.35f};
            const Vec2 c[4] = {{b.x, b.y}, {b.x + b.w, b.y}, {b.x + b.w, b.y + b.h}, {b.x, b.y + b.h}};
            for (int i = 0; i < 4; ++i) renderer.drawLine(c[i], c[(i + 1) & 3], w * 0.5f, faint, options.layer);
        }
    });

    if (options.drawContacts) {
        const Color contact = Color::fromHex(0xFF5C5C);
        physics.forEachContact([&](BodyId, BodyId, Vec2 point, Vec2 normal, f32) {
            const Vec2 half{w * 2.0f, w * 2.0f};
            renderer.drawQuad(point, half * 2.0f, 0.0f, contact, options.layer + 1);
            renderer.drawLine(point, point + normal * (w * 12.0f), w, contact, options.layer + 1);
        });
    }
}

}  // namespace vayu
