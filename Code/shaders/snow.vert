#version 330 core
// 雪花：顶点只给 2D 角点，在顶点着色器里按相机 right/up 展开成 billboard
layout(location = 0) in vec2 aCorner;

layout(location = 3) in vec3  aPos;
layout(location = 4) in float aSize;
layout(location = 5) in float aAlpha;

uniform mat4  uViewProj;
uniform vec3  uCamRight;
uniform vec3  uCamUp;
uniform vec3  uCamPos;
uniform float uFadeNear;
uniform float uFadeFar;

out vec2  vUV;
out float vAlpha;

void main() {
    vec3 world = aPos + (uCamRight * aCorner.x + uCamUp * aCorner.y) * aSize;

    vUV = aCorner * 2.0;                       // -1..1，片元里算圆形

    // 太近（贴脸的大白点）和太远（闪烁）都淡出
    float dist = length(world - uCamPos);
    float fade = smoothstep(uFadeNear * 0.5, uFadeNear * 2.0, dist)
               * (1.0 - smoothstep(uFadeFar * 0.75, uFadeFar, dist));

    vAlpha = aAlpha * fade;
    gl_Position = uViewProj * vec4(world, 1.0);
}
