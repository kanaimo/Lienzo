#version 440

layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec2 v_itemPos;

layout(std140, binding = 0) uniform CanvasUniforms {
    mat4 mvp;
    mat4 cam;
    vec4 params;
} ubo;

void main() {
    v_uv = a_uv;
    v_itemPos = (ubo.cam * vec4(a_pos, 0.0, 1.0)).xy;
    gl_Position = ubo.mvp * vec4(a_pos, 0.0, 1.0);
}
