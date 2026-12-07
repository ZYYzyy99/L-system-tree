#version 330 core
layout(location = 0) in vec3 aCorner;
layout(location = 2) in vec2 aUV;
layout(location = 1) in vec3 aNormal;

layout(location = 3) in vec3  aInstPos;
layout(location = 4) in vec3  aInstNormal;
layout(location = 5) in vec3  aInstTangent;
layout(location = 6) in float aInstSize;
layout(location = 7) in float aInstRot;
layout(location = 8) in float aInstThreshold;

uniform mat4 uViewProj;
uniform mat4 uLightSpace;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vLightSpacePos;
out float vThreshold;

void main() {
    vec3 N = normalize(aInstNormal);
    vec3 T = normalize(aInstTangent - N * dot(aInstTangent, N));
    vec3 B = normalize(cross(N, T));

    float c = cos(aInstRot), s = sin(aInstRot);
    vec3 right =  c * T + s * B;
    vec3 up    = -s * T + c * B;

    vec3 world = aInstPos + (right * aCorner.x + up * aCorner.y) * aInstSize
                           + N * aCorner.z * aInstSize;

    vWorldPos = world;
    vNormal   = normalize(right*aNormal.x+up*aNormal.y+N*aNormal.z);
    vUV       = aUV;
    vThreshold = aInstThreshold;
    vLightSpacePos = uLightSpace * vec4(world, 1.0);
    gl_Position = uViewProj * vec4(world, 1.0);
}

