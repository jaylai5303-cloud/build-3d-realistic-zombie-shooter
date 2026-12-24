// Generated from shaders/ by CMake. Do not edit.
#pragma once
inline constexpr const char* kShader_PBR_VS = R"GLSL(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;

uniform mat4 matModel;
uniform mat4 matNormal;
uniform mat4 matView;
uniform mat4 matProjection;
uniform mat4 lightVP;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vColor;
out vec4 vShadowCoord;

void main() {
    vec4 world = matModel * vec4(vertexPosition, 1.0);
    vWorldPos = world.xyz;
    vNormal = normalize(mat3(matNormal) * vertexNormal);
    vUV = vertexTexCoord;
    vColor = vertexColor;
    vShadowCoord = lightVP * vec4(world.xyz + vNormal * 0.03, 1.0);
    gl_Position = matProjection * matView * world;
}
)GLSL";
inline constexpr const char* kShader_PBR_FS = R"GLSL(#version 330
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vColor;
in vec4 vShadowCoord;

out vec4 finalColor;

uniform sampler2D texture0;
uniform sampler2D texture2;
uniform sampler2D texture3;
uniform sampler2D texture4;
uniform sampler2D texture5;

uniform vec4 colDiffuse;
uniform vec3 viewPos;
uniform vec3 keyDir;
uniform vec3 keyColor;
uniform vec3 ambientColor;
uniform vec3 fogColor;
uniform float fogDensity;
uniform vec4 lightPos[8];
uniform vec4 lightCol[8];
uniform int lightCount;
uniform int flashLightIndex;
uniform vec3 flashDir;
uniform float flashConeInner;
uniform float flashConeOuter;
uniform float flashIntensity;
uniform float materialRough;
uniform float materialMetal;
uniform vec3 emissiveColor;
uniform float emissiveStrength;
uniform float useMaps;
uniform float uvScale;
uniform float shadowEnabled;
uniform float hitFlash;
uniform float unlit;

const float PI = 3.14159265;

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float distributionGGX(float NdotH, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denom * denom, 0.0001);
}

float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float geometrySmith(float NdotV, float NdotL, float roughness) {
    return geometrySchlickGGX(NdotV, roughness) * geometrySchlickGGX(NdotL, roughness);
}

vec3 perturbNormal(vec3 N, vec3 worldPos, vec2 uv, vec3 mapSample) {
    vec3 tangentNormal = mapSample * 2.0 - 1.0;
    tangentNormal.xy *= 0.85;
    vec3 dp1 = dFdx(worldPos);
    vec3 dp2 = dFdy(worldPos);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 0.000001);
    return normalize(mat3(T * invmax, B * invmax, N) * tangentNormal);
}

float shadowFactor(vec4 shadowCoord, vec3 N, vec3 L) {
    if (shadowEnabled < 0.5) return 1.0;
    vec3 proj = shadowCoord.xyz / max(shadowCoord.w, 0.0001);
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0) return 1.0;
    float bias = max(0.0035 * (1.0 - dot(N, L)), 0.0012);
    vec2 texel = vec2(1.0 / 1024.0);
    float sum = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float d = texture(texture5, proj.xy + vec2(float(x), float(y)) * texel).r;
            sum += (proj.z - bias > d) ? 0.0 : 1.0;
        }
    }
    return sum / 9.0;
}

vec3 evaluateLight(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, vec3 F0, float roughness, float metallic) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    vec3 H = normalize(V + L);
    float NdotV = max(dot(N, V), 0.001);
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);
    float D = distributionGGX(NdotH, roughness);
    float G = geometrySmith(NdotV, NdotL, roughness);
    vec3 F = fresnelSchlick(HdotV, F0);
    vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 0.0001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    return (kD * albedo / PI + specular) * radiance * NdotL;
}

void main() {
    vec2 uv = vUV * uvScale;
    vec3 albedo = colDiffuse.rgb * vColor.rgb;
    float roughness = materialRough;
    float metallic = materialMetal;
    float ao = 1.0;
    if (useMaps > 0.5) {
        albedo *= texture(texture0, uv).rgb;
        roughness = clamp(materialRough * texture(texture3, uv).r * 1.6, 0.06, 1.0);
        metallic = clamp(materialMetal, 0.0, 1.0);
        ao = mix(1.0, texture(texture4, uv).r, 0.75);
    }
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    if (useMaps > 0.5) {
        N = perturbNormal(N, vWorldPos, uv, texture(texture2, uv).rgb);
    }
    vec3 V = normalize(viewPos - vWorldPos);
    vec3 diffuse = albedo;

    if (unlit > 0.5) {
        vec3 outColor = albedo * 1.6 + emissiveColor * emissiveStrength;
        float dist = length(viewPos - vWorldPos);
        float fog = 1.0 - exp(-fogDensity * fogDensity * dist * dist);
        finalColor = vec4(mix(outColor, fogColor, clamp(fog, 0.0, 1.0)), 1.0);
        return;
    }

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 Lo = vec3(0.0);

    // Directional key light (cold moon / yard floodlights).
    float keyNdotL = max(dot(N, keyDir), 0.0);
    Lo += evaluateLight(N, V, keyDir, keyColor, diffuse, F0, roughness, metallic);

    for (int i = 0; i < 8; ++i) {
        if (i >= lightCount) break;
        vec3 toLight = lightPos[i].xyz - vWorldPos;
        float dist = length(toLight);
        float range = max(lightPos[i].w, 0.001);
        if (dist > range) continue;
        vec3 L = toLight / max(dist, 0.0001);
        float window = clamp(1.0 - pow(dist / range, 4.0), 0.0, 1.0);
        float att = (window * window) / (1.0 + 0.09 * dist * dist);
        float spot = 1.0;
        if (i == flashLightIndex) {
            float cd = dot(-L, normalize(flashDir));
            spot = smoothstep(flashConeOuter, flashConeInner, cd) * flashIntensity;
            spot *= shadowFactor(vShadowCoord, N, L);
        }
        vec3 radiance = lightCol[i].rgb * lightCol[i].a * att * spot;
        Lo += evaluateLight(N, V, L, radiance, diffuse, F0, roughness, metallic);
    }

    vec3 ambient = ambientColor * diffuse * ao * (0.65 + 0.35 * max(N.y, 0.0));
    ambient += ambientColor * 0.35 * ao * F0 * (0.2 + 0.8 * pow(1.0 - max(dot(N, V), 0.0), 3.0));
    vec3 color = Lo + ambient + emissiveColor * emissiveStrength;

    // Muzzle flash bounce.
    vec3 flashTint = vec3(1.0, 0.62, 0.25);
    color += flashTint * flashIntensity * 0.0;

    // Hit flash on enemies.
    color = mix(color, vec3(0.85, 0.08, 0.05) + albedo * 0.4, clamp(hitFlash, 0.0, 1.0) * 0.65);

    float dist = length(viewPos - vWorldPos);
    float fog = 1.0 - exp(-fogDensity * fogDensity * dist * dist);
    color = mix(color, fogColor, clamp(fog, 0.0, 0.85));

    finalColor = vec4(color, 1.0);
}
)GLSL";
inline constexpr const char* kShader_SHADOW_VS = R"GLSL(#version 330
in vec3 vertexPosition;

uniform mat4 matModel;
uniform mat4 lightVP;

void main() {
    gl_Position = lightVP * matModel * vec4(vertexPosition, 1.0);
}
)GLSL";
inline constexpr const char* kShader_SHADOW_FS = R"GLSL(#version 330
out vec4 finalColor;

void main() {
    finalColor = vec4(1.0, 1.0, 1.0, 1.0);
}
)GLSL";
inline constexpr const char* kShader_RAIN_VS = R"GLSL(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;

uniform mat4 matView;
uniform mat4 matProjection;
uniform vec3 camPos;
uniform vec3 camRight;
uniform float time;
uniform float rainAmount;

out vec2 vUV;
out float vFade;

const vec3 VOLUME = vec3(34.0, 16.0, 34.0);

void main() {
    vec3 p = vertexPosition;
    vec3 rel;
    rel.x = camPos.x + mod(p.x - camPos.x + VOLUME.x * 0.5, VOLUME.x) - VOLUME.x * 0.5;
    rel.z = camPos.z + mod(p.z - camPos.z + VOLUME.z * 0.5, VOLUME.z) - VOLUME.z * 0.5;
    rel.y = camPos.y + mod(p.y - time * (9.0 + rainAmount * 5.0) - camPos.y + VOLUME.y * 0.5, VOLUME.y) - VOLUME.y * 0.5;

    vec3 streakUp = vec3(0.10, 1.0, 0.05);
    vec3 world = rel
        + camRight * ((vertexTexCoord.x * 2.0 - 1.0) * 0.011)
        + streakUp * ((0.5 - vertexTexCoord.y) * 0.62);

    float d = length(rel - camPos);
    vFade = (1.0 - smoothstep(VOLUME.x * 0.32, VOLUME.x * 0.5, d)) * smoothstep(0.35, 1.4, d);
    vUV = vertexTexCoord;
    gl_Position = matProjection * matView * vec4(world, 1.0);
}
)GLSL";
inline constexpr const char* kShader_RAIN_FS = R"GLSL(#version 330
in vec2 vUV;
in float vFade;

out vec4 finalColor;

uniform float rainAmount;

void main() {
    float across = 1.0 - abs(vUV.x * 2.0 - 1.0);
    float along = smoothstep(0.0, 0.18, vUV.y) * smoothstep(1.0, 0.72, vUV.y);
    float alpha = across * along * vFade * (0.20 + 0.25 * rainAmount);
    finalColor = vec4(vec3(0.62, 0.72, 0.84), alpha);
}
)GLSL";
inline constexpr const char* kShader_POST_VS = R"GLSL(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;

uniform mat4 matProjection;

out vec2 fragTexCoord;
out vec4 fragColor;

void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = matProjection * vec4(vertexPosition, 1.0);
}
)GLSL";
inline constexpr const char* kShader_POST_FS = R"GLSL(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;

out vec4 finalColor;

uniform sampler2D texture0;
uniform vec2 resolution;
uniform float time;
uniform float exposure;
uniform float bloomStrength;
uniform float grainAmount;
uniform float vignetteStrength;
uniform float damageFlash;
uniform float lowHealth;
uniform float fadeToBlack;
uniform float warmTint;

vec3 acesFilm(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main() {
    vec2 uv = vec2(fragTexCoord.x, 1.0 - fragTexCoord.y);
    vec2 texel = 1.0 / resolution;
    vec3 color = texture(texture0, uv).rgb;

    if (bloomStrength > 0.001) {
        vec3 bloom = vec3(0.0);
        float total = 0.0;
        for (int x = -2; x <= 2; ++x) {
            for (int y = -2; y <= 2; ++y) {
                vec2 offset = vec2(float(x), float(y)) * texel * 3.5;
                vec3 s = texture(texture0, uv + offset).rgb;
                float bright = max(max(s.r, s.g), s.b);
                float w = max(bright - 0.85, 0.0);
                bloom += s * w;
                total += 1.0;
            }
        }
        bloom /= total;
        color += bloom * bloomStrength;
    }

    color *= exposure;
    color = acesFilm(color);

    // Cold shadows, slightly warm highlights (sodium lamps).
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(color, color * vec3(0.92, 0.98, 1.08), (1.0 - luma) * 0.25);
    color = mix(color, color * vec3(1.06, 0.99, 0.90), luma * warmTint * 0.35);

    // Vignette.
    vec2 centered = uv * 2.0 - 1.0;
    float vig = 1.0 - dot(centered, centered) * 0.22 * vignetteStrength;
    color *= clamp(vig, 0.0, 1.0);

    // Film grain.
    float grain = hash12(uv * resolution + fract(time) * 193.0) - 0.5;
    color += grain * grainAmount;

    // Low health edge pulse.
    float edge = smoothstep(0.45, 1.15, length(centered));
    float pulse = 0.65 + 0.35 * sin(time * 5.2);
    color = mix(color, vec3(0.42, 0.02, 0.02), edge * lowHealth * pulse * 0.55);

    // Damage flash.
    color = mix(color, vec3(0.62, 0.05, 0.04), clamp(damageFlash, 0.0, 1.0) * (0.28 + edge * 0.45));

    color *= 1.0 - clamp(fadeToBlack, 0.0, 1.0);

    color = pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2));
    finalColor = vec4(color, 1.0);
}
)GLSL";
