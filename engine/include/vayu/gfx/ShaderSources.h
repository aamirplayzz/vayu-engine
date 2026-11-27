#pragma once
// GLSL ES 3.00 sources for the built-in shaders. The SoftwareDevice implements the same maths.
namespace vayu::gfx::shaders {

inline constexpr const char* kSprite2DVertex = R"GLSL(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
uniform mat4 uMVP;
out vec2 vUV;
out vec4 vColor;
void main() {
    vUV = aUV;
    vColor = aColor;
    gl_Position = uMVP * vec4(aPos, 0.0, 1.0);
}
)GLSL";

inline constexpr const char* kSprite2DFragment = R"GLSL(#version 300 es
precision mediump float;
in vec2 vUV;
in vec4 vColor;
uniform sampler2D uTex;
uniform vec4 uTint;
out vec4 fragColor;
void main() {
    fragColor = texture(uTex, vUV) * vColor * uTint;
}
)GLSL";

inline constexpr const char* kLit3DVertex = R"GLSL(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
uniform mat4 uMVP;
uniform mat4 uModel;
out vec2 vUV;
out vec3 vNormal;
void main() {
    vUV = aUV;
    vNormal = mat3(uModel) * aNormal;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)GLSL";

inline constexpr const char* kLit3DFragment = R"GLSL(#version 300 es
precision mediump float;
in vec2 vUV;
in vec3 vNormal;
uniform sampler2D uTex;
uniform vec4 uTint;
uniform vec4 uLightDir;
uniform vec4 uLightColor;
uniform vec4 uAmbient;
out vec4 fragColor;
void main() {
    vec3 n = normalize(vNormal);
    float ndl = max(dot(n, -normalize(uLightDir.xyz)), 0.0);
    vec4 albedo = texture(uTex, vUV) * uTint;
    vec3 lit = albedo.rgb * (uAmbient.rgb + uLightColor.rgb * ndl);
    fragColor = vec4(lit, albedo.a);
}
)GLSL";

}  // namespace vayu::gfx::shaders
