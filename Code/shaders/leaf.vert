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
uniform vec3 uCameraPos;

// ===== 风效果（与 mesh.vert 同步：枝干位移函数一致）=====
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

// ===== 落叶：1 = CPU 物理飘落的叶子（坐标已是世界坐标，billboard 朝向相机）=====
uniform float uFalling;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vLightSpacePos;
out float vThreshold;

void main() {
    if (uFalling > 0.5) {
        // 落叶：位置/翻滚角由 CPU 每帧算好（aInstPos=世界坐标）。
        // billboard：以视线为法线建屏面基，aInstRot 做绕视线轴的翻滚。
        vec3 center = aInstPos;
        vec3 toCam  = normalize(uCameraPos - center);
        vec3 right0 = cross(toCam, vec3(0.0, 1.0, 0.0));
        vec3 right  = (length(right0) > 1e-4) ? normalize(right0) : vec3(1.0, 0.0, 0.0);
        vec3 up     = cross(right, toCam);
        float c = cos(aInstRot), s = sin(aInstRot);
        vec3 r2 = c * right + s * up;
        vec3 u2 = -s * right + c * up;
        vec3 world = center + (r2 * aCorner.x + u2 * aCorner.y + toCam * aCorner.z) * aInstSize;

        vWorldPos = world;
        vNormal   = toCam;
        vUV       = aUV;
        vThreshold = aInstThreshold;
        vLightSpacePos = uLightSpace * vec4(world, 1.0);
        gl_Position = uViewProj * vec4(world, 1.0);
        return;
    }

    vec3 N = normalize(aInstNormal);
    vec3 T = normalize(aInstTangent - N * dot(aInstTangent, N));
    vec3 B = normalize(cross(N, T));

    float c = cos(aInstRot), s = sin(aInstRot);
    vec3 right =  c * T + s * B;
    vec3 up    = -s * T + c * B;

    vec3 world = aInstPos + (right * aCorner.x + up * aCorner.y) * aInstSize
                           + N * aCorner.z * aInstSize;

    // 风：先随附着点做枝干摇摆（保持连枝），再加叶片自身高频抖动
    world += windDisplacement(aInstPos);
    float leafPhase = fract(aInstThreshold * 12.9898);
    float flap = sin(uTime * (9.0 + leafPhase * 6.0) + leafPhase * 6.2831);
    world += uWindDir * (flap * uWindSpeed * 0.02) + vec3(0.0, flap * uWindSpeed * 0.003, 0.0);

    vWorldPos = world;
    vNormal   = normalize(right*aNormal.x+up*aNormal.y+N*aNormal.z);
    vUV       = aUV;
    vThreshold = aInstThreshold;
    vLightSpacePos = uLightSpace * vec4(world, 1.0);
    gl_Position = uViewProj * vec4(world, 1.0);
}
