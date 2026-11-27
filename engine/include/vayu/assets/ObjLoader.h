#pragma once
#include "vayu/gfx/Resources.h"

#include <string>

namespace vayu {

/// Parses Wavefront OBJ text: v / vt / vn / f (any polygon, triangulated as a fan, negative
/// indices supported). Texture V is flipped to match the engine's top-left UV origin. Normals are
/// generated for faces that do not provide them. Other directives are ignored.
bool parseObj(const std::string& text, MeshData& out, std::string* error = nullptr);

}  // namespace vayu
