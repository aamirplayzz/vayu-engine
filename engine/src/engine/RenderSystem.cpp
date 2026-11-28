#include "vayu/engine/RenderComponents.h"

#include <cmath>

namespace vayu {

f32 planarRotation(const Mat4& m) { return std::atan2(m.at(1, 0), m.at(0, 0)); }

Vec2 planarScale(const Mat4& m) {
    return {std::sqrt(m.at(0, 0) * m.at(0, 0) + m.at(1, 0) * m.at(1, 0)),
            std::sqrt(m.at(0, 1) * m.at(0, 1) + m.at(1, 1) * m.at(1, 1))};
}

SceneDrawStats renderScene(World& world, Renderer& renderer) {
    SceneDrawStats stats;

    world.each<WorldTransform, SpriteRenderer>([&](Entity, WorldTransform& wt, SpriteRenderer& s) {
        if (!s.visible) return;
        const Vec2 scale = planarScale(wt.matrix);
        SpriteDraw d;
        d.texture = s.texture.get();
        d.position = {wt.matrix.at(0, 3), wt.matrix.at(1, 3)};
        d.size = {s.size.x * scale.x, s.size.y * scale.y};
        d.pivot = s.pivot;
        d.rotation = planarRotation(wt.matrix);
        d.uv = s.uv;
        d.color = s.color;
        d.layer = s.layer;
        d.blend = s.blend;
        d.flipX = s.flipX;
        d.flipY = s.flipY;
        renderer.drawSprite(d);
        ++stats.sprites;
    });

    world.each<WorldTransform, MeshRenderer>([&](Entity, WorldTransform& wt, MeshRenderer& m) {
        if (!m.visible || !m.mesh) return;
        MeshDraw d;
        d.mesh = m.mesh.get();
        d.texture = m.texture.get();
        d.model = wt.matrix;
        d.tint = m.tint;
        renderer.drawMesh(d);
        ++stats.meshes;
    });

    return stats;
}

}  // namespace vayu
