#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;

uniform vec3 uCamPos;
uniform vec3 uAlbedo;
uniform vec3 uParams;   // x=metallic, y=roughness, z=emissive
uniform int  uPattern;
uniform float uTime;
uniform vec3 uLight1Pos;
uniform vec3 uLight1Col;
uniform vec3 uLight2Pos;
uniform vec3 uLight2Col;

out vec4 FragColor;

const float PI = 3.14159265359;

float distGGX(vec3 N, vec3 H, float rough) {
    float a = rough * rough;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0001);
}

float geomSchlick(float NdotV, float rough) {
    float r = rough + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float geomSmith(vec3 N, vec3 V, vec3 L, float rough) {
    return geomSchlick(max(dot(N, V), 0.0), rough) * geomSchlick(max(dot(N, L), 0.0), rough);
}

vec3 fresnelSchlick(float cosT, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosT, 0.0, 1.0), 5.0);
}

vec3 evalLight(vec3 L, vec3 radiance, vec3 N, vec3 V, vec3 albedo, float metallic, float rough, vec3 F0) {
    vec3 H = normalize(V + L);
    float NDF = distGGX(N, H, rough);
    float G = geomSmith(N, V, L, rough);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = (NDF * G * F) / max(4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0), 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    return (kD * albedo / PI + spec) * radiance * NdotL;
}

vec3 envSky(vec3 R, float rough) {
    vec3 zenith  = vec3(0.006, 0.015, 0.048);
    vec3 horizon = vec3(0.075, 0.060, 0.105);
    vec3 warmRim = vec3(0.55, 0.24, 0.08);
    vec3 ground  = vec3(0.010, 0.014, 0.025);
    vec3 col = mix(horizon, zenith, pow(clamp(R.y, 0.0, 1.0), 0.55));
    if (R.y < 0.0) col = mix(horizon * 0.45, ground, clamp(-R.y * 2.5, 0.0, 1.0));
    vec3 sunDir = normalize(vec3(0.58, 0.28, -0.76));
    float sdot = max(dot(R, sunDir), 0.0);
    col += warmRim * pow(sdot, 4.0) * 0.9;
    col += vec3(3.2, 2.0, 0.9) * pow(sdot, mix(160.0, 10.0, rough)) * (1.0 - rough * 0.65);
    return col;
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    // Convert artist sRGB albedo to linear space for physically rich PBR colors
    vec3 albedo = pow(clamp(uAlbedo, 0.0, 1.0), vec3(2.2));
    float metallic = uParams.x;
    float rough = clamp(uParams.y, 0.06, 0.96);
    float emissive = uParams.z;
    float ao = 1.0;

    if (uPattern == 1) {
        // Deep obsidian & basalt reflective plaza with crisp cyan energy rings
        float dist = length(vWorldPos.xz);
        vec2 g = abs(fract(vWorldPos.xz * 0.5 - 0.5) - 0.5) / 0.030;
        float line = 1.0 - min(min(g.x, g.y), 1.0);
        float chk = mod(floor(vWorldPos.x * 0.5) + floor(vWorldPos.z * 0.5), 2.0);
        albedo = mix(vec3(0.008, 0.012, 0.022), vec3(0.022, 0.032, 0.052), chk);
        rough = mix(0.14, 0.28, chk);
        metallic = 0.35;
        float ring1 = smoothstep(0.09, 0.0, abs(dist - 3.65));
        float ring2 = smoothstep(0.07, 0.0, abs(dist - 5.35));
        float ringGlow = (ring1 + ring2 * 0.75) * 0.85;
        albedo += vec3(0.015, 0.055, 0.095) * line * 0.45;
        emissive += ringGlow * 1.35;
        albedo = mix(albedo, vec3(0.08, 0.58, 1.0), ringGlow);
        ao = smoothstep(1.3, 3.6, dist) * 0.70 + 0.30;
    } else if (uPattern == 2) {
        // Ornate fluted golden dome ribs (warm royal 24K gold)
        float ribs = 0.5 + 0.5 * cos(vUv.x * 24.0 * 2.0 * PI);
        albedo *= mix(0.76, 1.18, pow(ribs, 1.8));
        rough = mix(rough * 1.15, rough * 0.65, ribs);
    } else if (uPattern == 3) {
        // Warm Jerusalem limestone & inlaid cobalt-cerulean mosaic band
        float band = smoothstep(0.70, 0.74, vUv.y) * (1.0 - smoothstep(0.86, 0.90, vUv.y));
        float arch = smoothstep(0.14, 0.20, abs(fract(vUv.x * 8.0) - 0.5));
        vec3 tileBlue = pow(vec3(0.06, 0.30, 0.62), vec3(2.2));
        vec3 goldTrim = pow(vec3(0.95, 0.74, 0.20), vec3(2.2));
        float trimLine = smoothstep(0.68, 0.70, vUv.y) * (1.0 - smoothstep(0.71, 0.73, vUv.y))
                       + smoothstep(0.88, 0.90, vUv.y) * (1.0 - smoothstep(0.91, 0.93, vUv.y));
        albedo = mix(albedo, tileBlue, band * 0.92 + (1.0 - arch) * smoothstep(0.28, 0.36, vUv.y) * 0.55);
        albedo = mix(albedo, goldTrim, clamp(trimLine, 0.0, 1.0));
        metallic = mix(metallic, 0.45, band + trimLine * 0.5);
        rough = mix(rough, 0.18, band + trimLine * 0.5);
    }

    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    // Key Directional Sun Light (warm golden hour)
    vec3 sunDir = normalize(vec3(0.55, 0.62, 0.56));
    vec3 Lo = evalLight(sunDir, vec3(3.8, 3.0, 2.0), N, V, albedo, metallic, rough, F0);

    // Cool Twilight Rim Light
    vec3 fillDir = normalize(vec3(-0.72, 0.38, -0.58));
    Lo += evalLight(fillDir, vec3(0.55, 0.95, 1.65), N, V, albedo, metallic, rough, F0);

    // Dynamic Point Light 1 (Warm Amber)
    vec3 d1 = uLight1Pos - vWorldPos;
    float dist1 = length(d1);
    float att1 = 1.0 / (1.0 + 0.12 * dist1 + 0.045 * dist1 * dist1);
    Lo += evalLight(normalize(d1), uLight1Col * att1 * 11.0, N, V, albedo, metallic, rough, F0);

    // Dynamic Point Light 2 (Electric Cyan)
    vec3 d2 = uLight2Pos - vWorldPos;
    float dist2 = length(d2);
    float att2 = 1.0 / (1.0 + 0.12 * dist2 + 0.045 * dist2 * dist2);
    Lo += evalLight(normalize(d2), uLight2Col * att2 * 11.0, N, V, albedo, metallic, rough, F0);

    // Image-Based Environment Reflection + Ambient
    vec3 R = reflect(-V, N);
    vec3 F_env = fresnelSchlick(max(dot(N, V), 0.0), F0);
    vec3 refl = envSky(R, rough) * F_env * (1.0 - rough * 0.55) * 1.45;
    vec3 amb = albedo * (1.0 - metallic) * mix(vec3(0.03, 0.04, 0.07), vec3(0.11, 0.14, 0.22), N.y * 0.5 + 0.5);

    vec3 color = (amb + refl) * ao + Lo + albedo * emissive;

    // Distance atmospheric twilight fog (linear)
    float fogDist = length(uCamPos - vWorldPos);
    float fogFactor = clamp((fogDist - 13.0) / 30.0, 0.0, 1.0);
    vec3 fogCol = vec3(0.025, 0.038, 0.082);
    color = mix(color, fogCol, fogFactor * fogFactor);

    // ACES Filmic Tone Mapping + Gamma 2.2
    color = (color * (2.51 * color + 0.03)) / (color * (2.43 * color + 0.59) + 0.14);
    color = pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2));
    FragColor = vec4(color, 1.0);
}
