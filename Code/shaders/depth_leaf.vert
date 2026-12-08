#version 330 core
// 阴影 pass：叶子（实例化 + alpha test）——与 leaf.vert 一致的风位移与独立摇晃，阴影跟随叶片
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
uniform float uCrownRadius;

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

    // ===== 每片叶子独立摇晃（与 leaf.vert 完全一致）=====
    vec2 P = aInstPos.xz + vec2(aInstThreshold) * 7.31;
    float h1 = fract(sin(dot(P,          vec2(12.9898, 78.233))) * 43758.5453);
    float h2 = fract(sin(dot(P + 3.7,    vec2(39.3467, 11.135))) * 57483.1123);
    float h3 = fract(sin(dot(P + 8.1,    vec2(63.2311, 41.713))) * 28913.0581);

    float flutter = 0.0, turb = 0.0, flapAmp = 0.0, turbAmp = 0.0;
    vec3  perp = vec3(1.0, 0.0, 0.0);
    if (uWindSpeed > 0.001) {
        float env = 0.55 + 0.45 * sin(uTime * (1.1 + h3 * 1.6) + h2 * 6.2831);
        float f1 = sin(uTime * (7.0 + h1 * 5.0) + h2 * 6.2831);
        float f2 = sin(uTime * (11.0 + h3 * 4.0) + h1 * 6.2831 + 1.3);
        flutter = f1 * (0.6 + 0.4 * f2) * env;
        turb = sin(uTime * (23.0 + h2 * 9.0) + h3 * 6.2831)
             * sin(uTime * (31.0 + h1 * 7.0) + h2 * 6.2831 + 2.2);
        float windWell = smoothstep(0.0, 2.0, uWindSpeed);
        // 树冠径向暴露度：离树干轴越远（树冠外层）越被风吹得明显，内部受荫蔽
        // 树冠暴露度：径向离轴越远或越高（冠面/树冠外层）风越明显，内部荫蔽 —— 两个通道取最大
        float rExp = mix(0.25, 1.0, smoothstep(0.0, uCrownRadius, length(aInstPos.xz)));
        float hExp = mix(0.25, 1.0, smoothstep(0.55, 1.0, clamp(aInstPos.y / max(uTreeHeight, 1e-3), 0.0, 1.0)));
        float exposure = max(rExp, hExp);
        flapAmp = (0.012 * uWindSpeed + 0.0006 * uWindSpeed * uWindSpeed) * windWell * exposure;
        turbAmp = uWindSpeed * 0.007 * windWell * exposure;
        perp = normalize(cross(uWindDir, vec3(0.0, 1.0, 0.0)));
        if (dot(perp, perp) < 1e-6) perp = T;
        float twist = (f1 + f2) * 0.5 * min(uWindSpeed * 0.07, 0.85) * windWell * exposure;
        float tc = cos(twist), ts = sin(twist);
        vec3 rightT = tc * right + ts * up;
        vec3 upT    = -ts * right + tc * up;
        right = rightT;
        up    = upT;
    }

    vec3 world = aInstPos + (right * aCorner.x + up * aCorner.y) * aInstSize
                           + N * aCorner.z * aInstSize;

    world += windDisplacement(aInstPos);
    if (uWindSpeed > 0.001) {
        world += uWindDir * (flutter * flapAmp)
               + perp      * (turb * turbAmp)
               + vec3(0.0, flutter * uWindSpeed * 0.0025, 0.0);
    }

    vUV = aUV;
    vThreshold = aInstThreshold;
    gl_Position = uLightSpace * vec4(world, 1.0);
}
