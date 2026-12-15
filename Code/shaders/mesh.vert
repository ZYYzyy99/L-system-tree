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

// 树枝/树干：连续行进风浪 + 慢速阵风包络 + 顺风偏置 + 弧长微下沉（消除原分块跳变，四着色器严格同步）
vec3 windDisplacement(vec3 localPos, vec2 treeOriginXZ) {
    if (uWindSpeed <= 0.001 || uWindEnabled < 0.5) return vec3(0.0);
    float h = clamp(localPos.y / max(uTreeHeight, 1e-3), 0.0, 1.0);
    float bendWeight = pow(h, 1.75);
    vec2  worldXZ = localPos.xz + treeOriginXZ;
    float waveSpeed = 1.05 + 0.22 * uWindSpeed;
    float travel    = dot(worldXZ, uWindDir.xz) * 0.32 - uTime * waveSpeed;
    float gustEnv   = 0.55 + 0.45 * sin(uTime * 0.52 + dot(treeOriginXZ, vec2(0.19, 0.13))
                                        - dot(worldXZ, uWindDir.xz) * 0.10);
    float primary   = 0.42 + 0.58 * (0.68 * sin(travel) + 0.32 * sin(travel * 1.73 + 1.1));
    float lateral   = sin(travel * 0.87 + 1.9 + dot(worldXZ, vec2(0.27, -0.19))) * 0.18;
    vec3  perp      = vec3(-uWindDir.z, 0.0, uWindDir.x);
    float amp       = uWindSpeed * (0.018 + 0.0014 * min(uWindSpeed, 12.0))
                    * bendWeight * (0.55 + 0.65 * gustEnv);
    vec3  disp      = uWindDir * (primary * amp) + perp * (lateral * amp);
    float horiz     = length(disp.xz);
    disp.y         -= min(horiz * horiz * 0.14, 0.12 * uTreeHeight);
    return disp;
}

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vLightSpacePos;

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    world.xyz += windDisplacement(aPos, uModel[3].xz);
    vWorldPos = world.xyz;
    vNormal = mat3(uModel) * aNormal;
    vUV = aUV;
    vLightSpacePos = uLightSpace * world;
    gl_Position = uViewProj * world;
}
