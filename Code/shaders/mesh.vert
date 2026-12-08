#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;

uniform mat4 uModel;
uniform mat4 uViewProj;
uniform mat4 uLightSpace;

// ===== 风效果（mesh/leaf/depth/depth_leaf 四个顶点着色器同步，无 GLSL include，改动需一致）=====
uniform vec3  uWindDir;      // 风向（水平，归一化）
uniform float uWindSpeed;    // 风速 (m/s)，0 = 无风
uniform float uTime;         // 动画时间 (s)
uniform float uTreeHeight;   // 树高：摆幅随高度抬升
uniform float uWindEnabled;  // 1=风位移生效（树干）；0=关闭（地面）

// 树枝/树干：以位置哈希为相位的整体弯曲，顶部摆幅大、根部锚定
vec3 windDisplacement(vec3 pos) {
    if (uWindSpeed <= 0.001 || uWindEnabled < 0.5) return vec3(0.0);
    float h = clamp(pos.y / max(uTreeHeight, 1e-3), 0.0, 1.0);
    float heightFactor = pow(h, 1.6);
    vec2  cell = floor(pos.xz * 0.35);
    float phase = fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453);
    float bend  = sin(uTime * 1.35 + phase * 6.2831 + dot(pos.xz, vec2(0.13, 0.23)));
    float gust  = 0.8 + 0.2 * sin(uTime * 0.35 + pos.x * 0.5);
    return uWindDir * (bend * uWindSpeed * 0.02 * heightFactor * gust);
}

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vLightSpacePos;

void main() {
    vec3 pos = aPos + windDisplacement(aPos);
    vec4 world = uModel * vec4(pos, 1.0);
    vWorldPos = world.xyz;
    vNormal = mat3(uModel) * aNormal;
    vUV = aUV;
    vLightSpacePos = uLightSpace * world;
    gl_Position = uViewProj * world;
}
