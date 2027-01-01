#version 300 es
precision highp float;

in vec2 vScreenUv;

uniform int uMood;
uniform float uTime;

out vec4 FragColor;

void main() {
    float y = clamp(vScreenUv.y, 0.0, 1.0);
    vec3 topCol = vec3(0.08, 0.16, 0.36);
    vec3 midCol = vec3(0.45, 0.30, 0.38);
    vec3 horCol = vec3(0.92, 0.54, 0.26);
    if (uMood == 1) {
        topCol = vec3(0.02, 0.03, 0.09);
        midCol = vec3(0.05, 0.08, 0.18);
        horCol = vec3(0.12, 0.16, 0.28);
    } else if (uMood == 2) {
        topCol = vec3(0.12, 0.42, 0.85);
        midCol = vec3(0.42, 0.68, 0.94);
        horCol = vec3(0.80, 0.90, 0.98);
    }
    vec3 col = mix(horCol, midCol, smoothstep(0.0, 0.45, y));
    col = mix(col, topCol, smoothstep(0.40, 1.0, y));

    // Twinkling stars in night mood
    if (uMood == 1 && y > 0.35) {
        vec2 grid = floor(vScreenUv * vec2(90.0, 160.0));
        float h = fract(sin(dot(grid, vec2(127.1, 311.7))) * 43758.5453);
        if (h > 0.992) {
            float tw = 0.6 + 0.4 * sin(uTime * 3.0 + h * 100.0);
            col += vec3(0.85, 0.92, 1.0) * tw * smoothstep(0.35, 0.65, y);
        }
    }
    FragColor = vec4(col, 1.0);
}
