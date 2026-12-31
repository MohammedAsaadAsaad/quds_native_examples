#version 330 core
in vec3 vDir;
uniform float uTime;
out vec4 FragColor;

float hash(vec3 p) {
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

void main() {
    vec3 d = normalize(vDir);
    float h = clamp(d.y, -0.2, 1.0);
    // Deep linear midnight-indigo sky with warm golden-hour twilight horizon
    vec3 zenith  = vec3(0.004, 0.010, 0.038);
    vec3 midSky  = vec3(0.015, 0.042, 0.115);
    vec3 horizon = vec3(0.065, 0.075, 0.145);
    vec3 warmH   = vec3(0.62, 0.24, 0.07);

    vec3 col = mix(horizon, midSky, smoothstep(0.0, 0.28, h));
    col = mix(col, zenith, smoothstep(0.22, 0.78, h));

    // Dramatic warm sunset glow on the horizon
    vec3 sunDir = normalize(vec3(0.45, 0.14, -0.88));
    float sdot = max(dot(d, sunDir), 0.0);
    col += warmH * pow(sdot, 4.0) * 0.95;
    col += vec3(3.2, 1.8, 0.65) * pow(sdot, 96.0);

    // Subtle crisp twinkling starfield in upper sky
    if (d.y > 0.08) {
        vec3 cell = floor(d * 210.0);
        float st = hash(cell);
        if (st > 0.9968) {
            float tw = 0.6 + 0.4 * sin(uTime * 3.0 + st * 900.0);
            col += vec3(0.9, 0.95, 1.0) * smoothstep(0.08, 0.42, d.y) * tw * 1.4;
        }
    }

    col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
    col = pow(clamp(col, 0.0, 1.0), vec3(1.0 / 2.2));
    FragColor = vec4(col, 1.0);
}
