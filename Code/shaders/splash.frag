#version 330 core
in vec2  vLocal;
in float vProgress;
in float vAlpha;
out vec4 FragColor;

uniform vec3 uColor;

void main() {
    float r = length(vLocal);
    if (r > 1.0) discard;

    // 细腻双圈向外扩散的水波环 + 初落瞬间微弱水花亮点
    float ring1 = exp(-pow((r - (0.30 + 0.64 * vProgress)) * 20.0, 2.0));
    float ring2 = exp(-pow((r - (0.10 + 0.46 * vProgress)) * 22.0, 2.0)) * 0.55;
    float crown = exp(-r * r * 24.0) * (1.0 - smoothstep(0.0, 0.35, vProgress)) * 0.65;

    float fade = (1.0 - vProgress) * smoothstep(0.0, 0.12, vProgress + 0.05);
    float a = clamp((ring1 + ring2 + crown) * fade * vAlpha, 0.0, 0.72);
    if (a < 0.01) discard;
    FragColor = vec4(uColor, a);
}
