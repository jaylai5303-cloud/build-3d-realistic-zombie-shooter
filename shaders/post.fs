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
