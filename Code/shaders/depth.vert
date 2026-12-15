#version 330 core
// 阴影 pass：只写深度（含风位移，阴影跟随树干/树枝摆动）
layout(location = 0) in vec3 aPos;

uniform mat4 uModel;
uniform mat4 uLightSpace;

// ===== 风效果（与 mesh.vert 同步）=====
uniform vec3  uWindDir;
uniform float uWindSpeed;
uniform float uTime;
uniform float uTreeHeight;

vec3 windDisplacement(vec3 localPos, vec2 treeOriginXZ) {
    if (uWindSpeed <= 0.001) return vec3(0.0);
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

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    world.xyz += windDisplacement(aPos, uModel[3].xz);
    gl_Position = uLightSpace * world;
}
