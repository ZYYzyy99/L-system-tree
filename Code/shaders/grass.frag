#version 330 core
in vec2  vUV;
in float vSeed;
out vec4 FragColor;

uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbient;
uniform vec3 uGrassColor;
uniform float uExposure;

// ---- ACES 电影级色调映射（与其他材质一致） ----
vec3 tonemapACES(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    // 逐叶颜色：基础草绿 + 明暗差（同种草不同株）
    vec3 albedo = uGrassColor * (0.86 + 0.28 * vSeed);
    // 一部分植株偏黄绿（自然的草色差异）
    albedo = mix(albedo, albedo * vec3(1.08, 0.96, 0.78),
                 smoothstep(0.55, 1.0, vSeed) * 0.45);
    // 叶尖略黄（草尖晒黄）
    float tip = smoothstep(0.55, 1.0, vUV.y);
    albedo = mix(albedo, albedo * vec3(1.14, 1.02, 0.82), tip * 0.55);

    // 照明：叶面近似用世界 +Y 法线；abs 让正反两面都亮（单面薄片）
    vec3 N = vec3(0.0, 1.0, 0.0);
    vec3 L = normalize(uLightDir);
    float ndl = abs(dot(N, L));
    vec3 color = uAmbient * albedo + albedo * uLightColor * (0.35 + 0.75 * ndl);

    // 色彩分级：曝光 -> ACES -> gamma -> 饱和度恢复（与 leaf.frag 相同）
    color *= uExposure;
    color = tonemapACES(color);
    color = pow(color, vec3(1.0 / 2.2));
    float luma = dot(color, vec3(0.2126f, 0.7152f, 0.0722f));
    color = mix(vec3(luma), color, 1.20f);

    FragColor = vec4(color, 1.0);
}
