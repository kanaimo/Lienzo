#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_itemPos;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform CanvasUniforms {
    mat4 mvp;
    mat4 cam;
    vec4 params;
} ubo;

layout(binding = 1) uniform sampler2D u_canvasTex;

void main() {
    if (v_itemPos.x < 0.0 || v_itemPos.y < 0.0 ||
        v_itemPos.x > ubo.params.x || v_itemPos.y > ubo.params.y) {
        discard;
    }
    fragColor = texture(u_canvasTex, v_uv);
}
