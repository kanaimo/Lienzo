#version 440

layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;

layout(location = 0) out vec2 v_uv;

layout(std140, binding = 0) uniform TileUniforms {
    mat4 mvp;
    vec4 params; // x = isRgba16F (0 o 1), y = gammaHint, z = tileIndex, w = dirtyFlash
} ubo;

void main() {
    v_uv = a_uv;
    gl_Position = ubo.mvp * vec4(a_pos, 0.0, 1.0);
}
