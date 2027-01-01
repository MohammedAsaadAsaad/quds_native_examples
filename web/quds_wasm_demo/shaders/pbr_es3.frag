#version 300 es
precision highp float;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;

uniform vec3 uCamPos;
uniform vec3 uAlbedo;
uniform float uMetallic;
uniform float uRoughness;
uniform float uTime;
uniform int uMatMode;    // 0 = solid PBR, 1 = marble courtyard, 2 = ornate stone mosaic, 3 = emissive lantern
uniform int uMood;       // 0 = golden sunset, 1 = night lanterns, 2 = sunlit noon
uniform vec3 uLightPos0;
uniform vec3 uLightCol0;
uniform vec3 uLightPos1;
uniform vec3 uLightCol1;

out vec4 FragColor;

const float PI = 3.14159265359;

float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0001);
}

float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return geometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           geometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 evalLight(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic, float roughness, vec3 F0) {
    vec3 H = normalize(V + L);
    float NDF = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = (NDF * G * F) / max(4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0), 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    return (kD * albedo / PI + spec) * radiance * NdotL;
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);

    vec3 albedo = uAlbedo;
    float metallic = uMetallic;
    float roughness = clamp(uRoughness, 0.05, 0.98);

    if (uMatMode == 1) {
        // Jerusalem stone / marble courtyard tiles with subtle octagonal radial rings
        vec2 tile = fract(vWorldPos.xz * 0.75);
        float grout = step(0.04, tile.x) * step(0.04, tile.y);
        float r = length(vWorldPos.xz);
        float ring = smoothstep(0.06, 0.0, abs(fract(r * 0.25) - 0.5));
        vec3 baseStone = mix(vec3(0.74, 0.68, 0.58), vec3(0.86, 0.81, 0.71), grout);
        albedo = mix(baseStone, vec3(0.82, 0.64, 0.26), ring * 0.35);
        roughness = mix(0.65, 0.24, grout);
        metallic = ring * 0.25;
    } else if (uMatMode == 2) {
        // Ornate Jerusalem turquoise-blue & gold geometric architectural tile band
        float band = smoothstep(0.46, 0.50, vUv.y);
        float border = smoothstep(0.03, 0.0, abs(vUv.y - 0.50)) + smoothstep(0.03, 0.0, abs(vUv.y - 0.96));
        vec2 g = fract(vec2(vUv.x * 24.0, vUv.y * 6.0)) - 0.5;
        float diamond = abs(g.x) + abs(g.y);
        float motif = smoothstep(0.36, 0.30, diamond) - smoothstep(0.18, 0.12, diamond);
        vec3 limestone = vec3(0.84, 0.77, 0.64);
        vec3 deepBlue = vec3(0.04, 0.22, 0.42);
        vec3 turq = vec3(0.08, 0.44, 0.58);
        vec3 goldTrim = vec3(0.95, 0.76, 0.24);
        vec3 mosaic = mix(deepBlue, turq, smoothstep(0.42, 0.22, diamond));
        mosaic = mix(mosaic, goldTrim, clamp(motif * 0.85, 0.0, 1.0));
        albedo = mix(limestone, mosaic, band);
        albedo = mix(albedo, goldTrim, clamp(border, 0.0, 1.0));
        roughness = mix(0.56, 0.26, band);
        metallic = clamp(band * 0.22 + border * 0.70, 0.0, 0.92);
    } else if (uMatMode == 3) {
        // Glowing golden lantern orb
        float pulse = 0.85 + 0.15 * sin(uTime * 3.5);
        FragColor = vec4(uAlbedo * (1.4 * pulse), 1.0);
        return;
    }

    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    // Sun / directional key light adapted to lighting mood
    vec3 sunDir = normalize(vec3(0.55, 0.68, 0.48));
    vec3 sunCol = vec3(3.4, 2.45, 1.50);
    vec3 skyTop = vec3(0.18, 0.26, 0.48);
    vec3 skyHor = vec3(0.94, 0.58, 0.28);
    if (uMood == 1) {
        sunDir = normalize(vec3(-0.35, 0.75, 0.55));
        sunCol = vec3(0.75, 0.90, 1.45);
        skyTop = vec3(0.04, 0.06, 0.16);
        skyHor = vec3(0.16, 0.18, 0.30);
    } else if (uMood == 2) {
        sunDir = normalize(vec3(0.35, 0.92, 0.25));
        sunCol = vec3(3.6, 3.4, 3.0);
        skyTop = vec3(0.24, 0.52, 0.86);
        skyHor = vec3(0.86, 0.90, 0.96);
    }

    vec3 Lo = evalLight(N, V, sunDir, sunCol, albedo, metallic, roughness, F0);

    // Two orbiting dynamic point lights
    vec3 L0 = uLightPos0 - vWorldPos;
    float d0 = length(L0);
    Lo += evalLight(N, V, L0 / max(d0, 0.001), uLightCol0 / (1.0 + 0.12 * d0 * d0), albedo, metallic, roughness, F0);

    vec3 L1 = uLightPos1 - vWorldPos;
    float d1 = length(L1);
    Lo += evalLight(N, V, L1 / max(d1, 0.001), uLightCol1 / (1.0 + 0.12 * d1 * d1), albedo, metallic, roughness, F0);

    // Hemisphere IBL + warm metallic radiance reflection for the golden dome
    vec3 R = reflect(-V, N);
    vec3 envDiff = mix(vec3(0.22, 0.18, 0.14), mix(skyHor, skyTop, clamp(N.y * 0.5 + 0.5, 0.0, 1.0)), 0.75);
    vec3 envSpec = mix(vec3(0.72, 0.56, 0.38), mix(skyHor, skyTop, clamp(R.y * 0.5 + 0.5, 0.0, 1.0)), 0.55);
    vec3 F_env = fresnelSchlick(max(dot(N, V), 0.0), F0);
    vec3 ambient = (1.0 - metallic) * albedo * envDiff * 0.38 + F_env * envSpec * (1.0 - roughness * 0.55) * 0.95;

    vec3 color = ambient + Lo;

    // Soft atmospheric distance fog
    float dist = length(uCamPos - vWorldPos);
    float fog = clamp((dist - 10.0) / 28.0, 0.0, 0.85);
    color = mix(color, skyHor * 0.65, fog);

    // ACES Filmic Tone Mapping + sRGB Gamma
    color = (color * (2.51 * color + 0.03)) / (color * (2.43 * color + 0.59) + 0.14);
    color = pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2));
    FragColor = vec4(color, 1.0);
}
