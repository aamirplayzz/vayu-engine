#pragma once
#include "Showcase.h"

namespace vayu::showcase {

std::unique_ptr<DemoScene> makePhysicsScene();
std::unique_ptr<DemoScene> makeScene3D();
std::unique_ptr<DemoScene> makeStressScene();

/// Camera that always shows 20 world units along the shorter screen side, centred on the origin.
Camera2D fitCamera(const Engine& engine);
/// Size of the visible world rectangle for fitCamera().
Vec2 visibleWorldSize(const Engine& engine);
/// Screen pixel (origin top-left) -> world position seen through fitCamera().
Vec2 screenToWorld(const Engine& engine, Vec2 pixel);

}  // namespace vayu::showcase
