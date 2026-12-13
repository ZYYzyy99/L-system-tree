#version 330 core
// 环境点缀"接地阴影"片元着色器：输出乘性暗化系数（blend = ZERO / SRC_COLOR），
// 地面颜色直接乘以它 —— 不做透明混合，阴影才不会把草地纹理"糊掉"。
in vec2  vLocal;
in float vStrength;

uniform float uStrength;   // 整体浓淡（雪地上会被 uSnow 削弱）
uniform float uSnow;

out vec4 fragColor;

void main() {
    // 软衰减：中间一片实（这部分本来就被物体自己挡住）、到边缘才化开
    float d = length(vLocal);
    float a = 1.0f - smoothstep(0.42f, 1.0f, d);
    a *= a;

    float f = 1.0f - uStrength * vStrength * a * (1.0f - 0.35f * uSnow);
    f = clamp(f, 0.30f, 1.0f);

    // 乘性暗化：留一点偏冷，阴影呈蓝灰而不是纯灰
    fragColor = vec4(f * 0.98f, f * 1.00f, min(f * 1.04f, 1.0f), 1.0f);
}