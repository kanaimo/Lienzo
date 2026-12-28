#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform TileUniforms {
    mat4 mvp;
    vec4 params;
} ubo;

layout(binding = 1) uniform sampler2D u_atlasTex;

void main() {
    vec4 c = texture(u_atlasTex, v_uv);
    fragColor = c;
}
