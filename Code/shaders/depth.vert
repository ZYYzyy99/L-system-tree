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

void main() {
    vec3 pos = aPos + windDisplacement(aPos);
    gl_Position = uLightSpace * uModel * vec4(pos, 1.0);
}
