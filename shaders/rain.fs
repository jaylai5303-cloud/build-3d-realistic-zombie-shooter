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
