#version 330 core
// 天空盒：只取视图矩阵的旋转部分；xyww 把深度钉在远平面
layout(location = 0) in vec3 aPos;

uniform mat4 uViewProj;

out vec3 vDir;

void main() {
    vDir = aPos;
    vec4 clip = uViewProj * vec4(aPos, 1.0);
    gl_Position = clip.xyww;
}
