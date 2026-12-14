#version 330 core
in vec3 vDir;
out vec4 FragColor;

uniform samplerCube uSky;
uniform vec3 uTint;
uniform vec3 uCameraPos;
uniform vec3 uLightDir;
uniform sampler2D uShadowMap;
uniform int uShadowEnabled;
#include "fog.glsl"
uniform float uExposure;

// ---- ACES 电影级色调映射 ----
vec3 tonemapACES(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 color = texture(uSky, normalize(vDir)).rgb * uTint;
    // 天空单独用 曝光 + gamma（不叠加 ACES，避免蓝天发灰），日轮自然压成白色；
    // 末尾轻微抬蓝，让蓝天更通透
    color = pow(clamp(color * 0.85f, 0.0, 1.0), vec3(1.0 / 2.2));
    color = clamp(color * vec3(1.0, 1.0, 1.06), 0.0, 1.0);
    vec3 ray = normalize(vDir);
    color = atmosphere(color, uCameraPos + ray * 180.0);
    FragColor = vec4(color, 1.0);
}
