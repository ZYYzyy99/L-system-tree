#version 330 core
// 环境点缀（石头 / 灌木 / 野花）共用顶点着色器：实例化摆放 + 风摆
//   loc0..2 网格；loc3 实例位置；loc4 实例缩放/朝向；loc5 实例种子/摇摆/色调
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;    // 长度携带烘焙 AO（片元用 length 还原）
layout(location = 2) in vec2 aUV;        // x=叶片随机/花瓣明暗  y=部件编号
layout(location = 3) in vec3 aInstPos;   // 世界位置
layout(location = 4) in vec4 aInstXform; // xyz=缩放  w=绕 Y 朝向（弧度）
layout(location = 5) in vec3 aInstLook;  // x=随机种子 y=摇摆权重 z=色调种子

uniform mat4  uViewProj;
uniform mat4  uLightSpace;
uniform vec3  uWindDir;
uniform float uWindSpeed;
uniform float uTime;
uniform int   uKind;                     // 0=石头（不摇摆） 1=灌木 2=野花

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec3 vLook;
out vec4 vLightSpacePos;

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

    vec3 local = aPos * aInstXform.xyz;
    vec3 world = aInstPos + rot * local;
    vec3 normal = rot * aNormal;         // 只旋转，长度保持（AO 不被破坏）

    if (uKind > 0) {
        // 风摆：根部锚定、越靠上摆幅越大；灌木（sway 0.35）比野花（sway 1）更"硬"
        float h = clamp(aPos.y, 0.0, 1.0);
        float phase = hash12(aInstPos.xz * 1.7 + aInstLook.x * 41.0) * 6.2831;
        float gust = 0.72 + 0.28 * sin(uTime * 0.65 + phase * 0.5);          // 阵风包络
        float amp = aInstLook.y * uWindSpeed * (0.012 + 0.030 * h) * h * h;  // 世界单位摆幅
        world += uWindDir * (amp * gust * (0.55 + 0.45 * sin(uTime * 1.7 + phase)));
        world.xz += vec2(sin(uTime * 2.3 + phase * 1.7),
                         cos(uTime * 2.1 + phase * 1.3))
                  * (0.006 * aInstLook.y * uWindSpeed * h * h);                    // 横向乱流
    }

    vWorldPos = world;
    vNormal = normal;
    vUV = aUV;
    vLook = aInstLook;
    vLightSpacePos = uLightSpace * vec4(world, 1.0);
    gl_Position = uViewProj * vec4(world, 1.0);
}