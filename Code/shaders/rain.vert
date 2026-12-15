#version 330 core
// 速度对齐雨丝：绕雨滴下落轴朝向相机，形成随风倾斜的细长雨线
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec3 aInstPos;
layout(location = 3) in vec4 aInstParams;  // x=长度 y=宽度 z=透明度 w=随机种子

uniform mat4 uViewProj;
uniform vec3 uCamPos;
uniform vec3 uVelDir;

out vec2  vUV;
out float vAlpha;

void main() {
    vec3 toCam = normalize(uCamPos - aInstPos);
    vec3 axis  = normalize(uVelDir);
    vec3 side  = cross(toCam, axis);
    side = (dot(side, side) > 1e-6) ? normalize(side) : vec3(1.0, 0.0, 0.0);

    float dist = length(uCamPos - aInstPos);
    // 远景雨丝略微加粗避免亚像素闪烁消失，同时按距离柔淡
    float widthBoost = mix(1.0, 1.85, smoothstep(5.0, 18.0, dist));
    vec3 world = aInstPos
               + side * (aCorner.x * aInstParams.y * widthBoost)
               + axis * (aCorner.y * aInstParams.x);

    vUV    = aUV;
    vAlpha = aInstParams.z * (1.0 - smoothstep(11.0, 21.0, dist)) * smoothstep(0.7, 2.2, dist);
    gl_Position = uViewProj * vec4(world, 1.0);
}
