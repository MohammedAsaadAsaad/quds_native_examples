#version 300 es
precision highp float;

layout (location = 0) in vec3 aPos;

out vec2 vScreenUv;

void main() {
    vScreenUv = aPos.xy * 0.5 + 0.5;
    gl_Position = vec4(aPos.xy, 0.999, 1.0);
}
