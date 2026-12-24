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
