#version 330 core
// 草叶：相机水平面向的单叶（只绕 Y 转，叶片保持直立），随机高度/弯垂/风摆
layout(location = 0) in vec3 aCorner;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec3 aInstPos;    // 世界位置（y≈0.002 抬离地面防闪面）
layout(location = 4) in vec4 aInstParams; // x=高度 h  y=底宽 w  z=随机种子  w=下垂量

uniform mat4  uViewProj;
uniform vec3  uCameraPos;
uniform vec3  uWindDir;
uniform float uWindSpeed;
uniform float uTime;

out vec2  vUV;
out float vSeed;

void main() {
    float h     = aInstParams.x;
    float w     = aInstParams.y;
    float s     = aInstParams.z;
    float droop = aInstParams.w;

    float t = clamp(aCorner.y, 0.0, 1.0);            // 0=根部 1=叶尖

    // 相机水平朝向：绕 Y 转的 billboard，草叶保持直立
    vec3 toCam = uCameraPos - aInstPos;
    vec3 right = normalize(cross(toCam, vec3(0.0, 1.0, 0.0)));
    if (dot(right, right) < 1e-6) right = vec3(1.0, 0.0, 0.0);

    // 尖端收窄成叶形（上窄下宽），叶尖只留 10% 宽 → 点状收口
    float widthF = w * mix(1.0, 0.10, t);

    // 随机方向的自然弯垂（二次方：根部竖直、越靠叶尖弯得越多）
    float ang     = s * 6.2831853;
    vec3  bendDir = vec3(cos(ang), 0.0, sin(ang));
    float bend    = t * t * (droop * h);

    // 风摆：低频小幅，叶尖最大；幅度随风速（<=8 m/s 封顶）
    float sway = sin(uTime * 2.0 + s * 41.7) * 0.035 * min(uWindSpeed, 8.0);

    vec3 world = aInstPos
               + vec3(0.0, t * h, 0.0)
               + bendDir * bend
               + uWindDir * (sway * t * h)
               + right * (aCorner.x * widthF);

    vUV   = aUV;
    vSeed = s;
    gl_Position = uViewProj * vec4(world, 1.0);
}
