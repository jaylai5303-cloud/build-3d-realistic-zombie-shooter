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
