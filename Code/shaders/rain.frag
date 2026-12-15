#version 330 core
in vec2  vUV;
in float vAlpha;
out vec4 FragColor;

uniform vec3 uColor;

void main() {
    // 细长水滴轮廓：横向高斯收窄、纵向两头尖细（底端略亮模拟雨滴聚光）
    float across = abs(vUV.x - 0.5) * 2.0;
    float core = exp(-across * across * 6.0);
    float along = sin(vUV.y * 3.14159265);
    float tipBright = 0.72 + 0.45 * (1.0 - vUV.y);
    float a = core * along * vAlpha;
    if (a < 0.01) discard;
    FragColor = vec4(uColor * tipBright, a);
}
