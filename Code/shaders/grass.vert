#version 330 core
// 草：丛生多叶片（每片叶一个实例、朝向各异），尖端收窄 + 沿叶面弯垂 + 双频风摆 + 阴影投影
layout(location = 0) in vec3 aCorner;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec3 aInstPos;    // 世界位置（y≈0.002 抬离地面防闪面）
layout(location = 4) in vec4 aInstParams; // x=高度 h  y=底宽 w  z=随机种子  w=叶面朝向角(弧度)

uniform mat4  uViewProj;
uniform mat4  uLightSpace;
uniform vec3  uWindDir;
uniform float uWindSpeed;
uniform float uTime;

out vec2  vUV;
out float vSeed;
out vec3  vWorld;
out vec4  vLightSpacePos;

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main() {
    float h = aInstParams.x;
    float w = aInstParams.y;
    float s = aInstParams.z;
    float a = aInstParams.w;
    float t = clamp(aCorner.y, 0.0, 1.0);            // 0=叶根 1=叶尖

    // 叶面朝向：dir=叶面中线方向（弯垂/主风摆沿此），side=水平宽度方向（⊥dir）
    vec3 dir  = vec3(cos(a), 0.0, sin(a));
    vec3 side = normalize(cross(vec3(0.0, 1.0, 0.0), dir));
    if (dot(side, side) < 1e-6) side = vec3(1.0, 0.0, 0.0);

    // 尖端收窄成叶形（上窄下宽，叶尖只留 10% 宽 → 点状收口）
    float widthF = w * mix(1.0, 0.10, t);

    // 每叶独立下垂量（由随机种子导出）：沿叶面方向二次方弯垂（根竖直、尖弯得最多）
    float droop = 0.18f + 0.38f * fract(s * 3.77f);
    float bend  = t * t * (droop * h);

    // 风：双频（主导横摆 + 次级颤振），幅度随叶高放大、随风速线性（<=8 m/s 封顶）
    float windS   = min(uWindSpeed, 8.0);
    float ph      = hash12(floor(aInstPos.xz * 40.0) + s * 13.7) * 6.2831;
    float sway    = sin(uTime * 2.0 + ph) * 0.045 * windS;
    float flutter = sin(uTime * 3.3 + a * 5.0 + ph * 1.7) * 0.020 * windS;
    // 风场把整根草往风向压弯（累积弯折，叶尖最大）
    float windBend = sin(uTime * 1.4 + ph * 0.7) * 0.012 * windS;

    vec3 world = aInstPos
               + vec3(0.0, t * h, 0.0)
               + dir * (bend + sway * t * h)
               + side * (aCorner.x * widthF + flutter * t * h)
               + uWindDir * (windBend * t * t * h);

    vUV   = aUV;
    vSeed = s;
    vWorld          = world;
    vLightSpacePos  = uLightSpace * vec4(world, 1.0);
    gl_Position     = uViewProj * vec4(world, 1.0);
}
