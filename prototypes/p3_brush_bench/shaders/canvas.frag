#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform CanvasUniforms {
    mat4 mvp;
    vec4 params;
} ubo;

layout(binding = 1) uniform sampler2D u_canvasTex;

void main() {
    fragColor = texture(u_canvasTex, v_uv);
}
