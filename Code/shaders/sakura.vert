#version 330 core
layout(location=0) in vec3 local;
layout(location=1) in vec3 turn;
layout(location=2) in vec2 uv;
layout(location=3) in vec3 origin;
layout(location=4) in vec4 params;
layout(location=5) in vec3 anchor;
uniform mat4 uViewProj, uLightSpace;
out vec4 vShadow;
uniform vec3 uWindDir;
uniform float uTime, uWindSpeed, uTreeHeight, uBloom;
uniform int uFlower;
out vec2 vUV;
out float vTint;
out vec3 vNormal;
flat out int vPart;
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


out vec3 vWorldPos;
void main() {
    float yaw = params.y, tilt = params.z;
    vec3 n = vec3(sin(tilt)*cos(yaw), cos(tilt), sin(tilt)*sin(yaw));
    vec3 right = vec3(-sin(yaw), 0, cos(yaw));
    vec3 up = cross(n, right);
    vPart = int(turn.z);
    vTint = params.w;
    vUV = uv;
    float scale = params.x;
    float opening = 1.0;
    vec3 center = origin;
    if (uFlower == 1) {
        center += windDisplacement(anchor);
        float start = 0.38 * fract(params.w*13.7);
        opening = smoothstep(start,start+0.53,uBloom);
        scale *= smoothstep(0.0,0.24,uBloom) * (0.48+0.52*opening);
    } else {
        scale *= smoothstep(0.0,0.22,uBloom);
    }
    float twist = params.w * 47.23;
    vec3 tangent = right*cos(twist) + up*sin(twist);
    mat3 basis = mat3(tangent,cross(n,tangent),n);
    vec3 p = local;
    vec3 normal;
    if (vPart == 1) {
        vec3 stem = anchor + windDisplacement(anchor);
        center = mix(stem,center,p.z);
        center.y -= 0.016 * sin(3.14159265*p.z);
        p.z = 0.0;
        normal = vec3(turn.xy,0);
    } else if (vPart >= 2) {
        p *= opening;
        normal = vec3(turn.xy,0.35);
    } else {
        float variation = sin(dot(turn.xy,vec2(17.1,8.2))+twist);
        float cup = uFlower == 1 ? 0.27+0.12*variation : 0.12;
        float fold = (1.0-opening)*1.17 + (uFlower == 1 ? 0.10*variation : 0.0);
        float x = uv.x, t = uv.y;
        p.z = cup*t*t + 0.11*x*x*t + 0.065*variation*x*t;
        p.y *= 1.0 + 0.08*variation;
        normal = vec3(-0.57*x*t-0.12*variation*t,-2.0*cup*t-0.11*x*x,1.0);
        mat2 bend = mat2(cos(fold),sin(fold),-sin(fold),cos(fold));
        mat2 spin = mat2(turn.x,turn.y,-turn.y,turn.x);
        p.yz = bend*p.yz;
        normal.yz = bend*normal.yz;
        p.xy = spin*p.xy;
        normal.xy = spin*normal.xy;
        if (uFlower == 0) p.y -= 0.45;
    }
    vec3 world = center + scale*(basis*p);
    vWorldPos = world;
    vNormal = normalize(basis*normal);
    vShadow = uLightSpace * vec4(world,1.0);
    gl_Position = uViewProj * vec4(world,1.0);
}
