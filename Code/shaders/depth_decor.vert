#version 330 core
// 阴影 pass：环境点缀（石头 / 灌木）——实例化摆放 + 与 decor.vert 同步的风摆
// 只写深度，主渲染时由 decor.frag 的 shadowFactor 采样，于是石头/灌木能投下影子
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec3 aInstPos;
layout(location = 4) in vec4 aInstXform;
layout(location = 5) in vec3 aInstLook;

uniform mat4  uLightSpace;
uniform vec3  uWindDir;
uniform float uWindSpeed;
uniform float uTime;
uniform int   uKind;          // 0=石头（静止） 1=灌木（随摆）

out vec2 vUV;

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main() {
    float c = cos(aInstXform.w);
    float s = sin(aInstXform.w);
    mat3 rot = mat3(c, 0.0, -s,
                    0.0, 1.0, 0.0,
                    s, 0.0, c);

    vec3 world = aInstPos + rot * (aPos * aInstXform.xyz);

    // 与 decor.vert 完全一致的风摆，否则影子会和本体错位
    if (uKind > 0) {
        float h = clamp(aPos.y, 0.0, 1.0);
        float phase = hash12(aInstPos.xz * 1.7 + aInstLook.x * 41.0) * 6.2831;
        float gust = 0.72 + 0.28 * sin(uTime * 0.65 + phase * 0.5);
        float amp = aInstLook.y * uWindSpeed * (0.012 + 0.030 * h) * h * h;
        world += uWindDir * (amp * gust * (0.55 + 0.45 * sin(uTime * 1.7 + phase)));
        world.xz += vec2(sin(uTime * 2.3 + phase * 1.7),
                         cos(uTime * 2.1 + phase * 1.3))
                  * (0.006 * aInstLook.y * uWindSpeed * h * h);
    }

    vUV = aUV;
    gl_Position = uLightSpace * vec4(world, 1.0);
}