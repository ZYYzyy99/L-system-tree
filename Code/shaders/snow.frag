#version 330 core
// 雪花片元：圆形软边 + 与场景一致的 ACES 色调映射
in vec2  vUV;
in float vAlpha;
out vec4 FragColor;

uniform vec3  uColor;
uniform float uExposure;

vec3 tonemapACES(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    float r = length(vUV);
    if (r > 1.0) discard;

    // 中心实、边缘虚：雪花不是硬边圆片
    float a = smoothstep(1.0, 0.15, r) * vAlpha;
    if (a < 0.01) discard;

    vec3 c = uColor * uExposure;
    c = tonemapACES(c);
    c = pow(c, vec3(1.0 / 2.2));

    FragColor = vec4(c, a);
}
