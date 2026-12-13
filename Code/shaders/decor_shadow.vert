#version 330 core
// 环境点缀"接地阴影"顶点着色器（非实例化：所有贴片已在 CPU 端烘成一张网格）
//   为什么需要它：kSunDir 仰角约 51°，石头只有 0.4 m 高、自己又宽 0.5 m，
//   几何投影长度只有 0.3 m —— 影子整块藏在石头底下，屏幕上看不见。
//   Decor 撒点时就按太阳方位把贴片"拽"出来一点、沿光向拉长，一次 draw 画完。
//   loc0 已烘好的世界坐标；loc1 法线（长度=浓度）；loc2 贴片局部坐标 [-1,1]²
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;

uniform mat4 uViewProj;

out vec2  vLocal;
out float vStrength;

void main() {
    vLocal    = aUV;
    vStrength = length(aNormal);          // 石头 1.0、灌木 0.85（沿用烘焙 AO 的通道技巧）
    gl_Position = uViewProj * vec4(aPos, 1.0);
}