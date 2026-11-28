#pragma once
// Components that draw themselves, and the system that submits them to the Renderer.
//
//   Entity e = world.create();
//   world.add<Transform>(e, Transform{...});
//   SpriteRenderer sprite; sprite.texture = tex; sprite.size = {1, 1};
//   world.add<SpriteRenderer>(e, sprite);
//   ...
//   renderer.setCamera(camera);
//   renderScene(world, renderer);       // inside Game::onRender
//
// Position, rotation about Z and scale come from the entity's WorldTransform, so parents move their
// children. The engine refreshes WorldTransforms every frame before Game::onRender.
#include "vayu/ecs/World.h"
#include "vayu/gfx/Renderer.h"
#include "vayu/scene/Components.h"

namespace vayu {

struct SpriteRenderer {
    TexturePtr texture;              // nullptr = solid colour
    Vec2 size{1.0f, 1.0f};           // world units, multiplied by the transform's x/y scale
    Vec2 pivot{0.5f, 0.5f};
    Rect uv{0.0f, 0.0f, 1.0f, 1.0f};
    Color color;
    i32 layer = 0;
    SpriteBlend blend = SpriteBlend::Alpha;
    bool flipX = false;
    bool flipY = false;
    bool visible = true;
};

struct MeshRenderer {
    MeshPtr mesh;
    TexturePtr texture;  // nullptr = white
    Color tint;
    bool visible = true;
};

struct SceneDrawStats {
    u32 sprites = 0;
    u32 meshes = 0;
};

/// Submits every visible SpriteRenderer and MeshRenderer. Call after Renderer::setCamera.
SceneDrawStats renderScene(World& world, Renderer& renderer);

/// Rotation about Z (radians) and x/y scale of a world matrix, for planar objects.
f32 planarRotation(const Mat4& m);
Vec2 planarScale(const Mat4& m);

}  // namespace vayu
