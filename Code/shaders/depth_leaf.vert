#version 330 core
// 阴影 pass：叶子（实例化 + alpha test）——与 leaf.vert 一致的风位移，阴影跟随叶片
layout(location = 0) in vec3 aCorner;
layout(location = 2) in vec2 aUV;

layout(location = 3) in vec3  aInstPos;
layout(location = 4) in vec3  aInstNormal;
layout(location = 5) in vec3  aInstTangent;
layout(location = 6) in float aInstSize;
layout(location = 7) in float aInstRot;
layout(location = 8) in float aInstThreshold;

uniform mat4 uLightSpace;

// ===== 风效果（与 leaf.vert 同步）=====
uniform vec3  uWindDir;
uniform float uWindSpeed;
uniform float uTime;
uniform float uTreeHeight;

vec3 windDisplacement(vec3 pos) {
    if (uWindSpeed <= 0.001) return vec3(0.0);
    float h = clamp(pos.y / max(uTreeHeight, 1e-3), 0.0, 1.0);
    float heightFactor = pow(h, 1.6);
    vec2  cell = floor(pos.xz * 0.35);
    float phase = fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453);
    float bend  = sin(uTime * 1.35 + phase * 6.2831 + dot(pos.xz, vec2(0.13, 0.23)));
    float gust  = 0.8 + 0.2 * sin(uTime * 0.35 + pos.x * 0.5);
    return uWindDir * (bend * uWindSpeed * 0.02 * heightFactor * gust);
}

out vec2 vUV;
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

    // 风：与 leaf.vert 完全一致（附着点随枝 + 自身高频抖动）
    world += windDisplacement(aInstPos);
    float leafPhase = fract(aInstThreshold * 12.9898);
    float flap = sin(uTime * (9.0 + leafPhase * 6.0) + leafPhase * 6.2831);
    world += uWindDir * (flap * uWindSpeed * 0.02) + vec3(0.0, flap * uWindSpeed * 0.003, 0.0);

    vUV = aUV;
    vThreshold = aInstThreshold;
    gl_Position = uLightSpace * vec4(world, 1.0);
}
