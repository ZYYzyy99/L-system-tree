#version 330 core
in vec2  vUV;
in float vSeed;
in vec3  vWorld;
in vec4  vLightSpacePos;
out vec4 FragColor;

uniform vec3  uLightDir;
uniform vec3  uLightColor;
uniform vec3  uAmbient;
uniform vec3  uGrassColor;
uniform float uExposure;

uniform sampler2D uShadowMap;
uniform int   uShadowEnabled;
uniform float uShadowBias;
uniform float uShadowTexel;
uniform int   uPCFRadius;

// ---- ACES 电影级色调映射（与其他材质一致） ----
vec3 tonemapACES(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// ---- 阴影：PCF 软阴影（与 leaf.frag 同款，让草接收树冠阴影，明暗层次更真实） ----
float shadowFactor(vec3 N) {
    if (uShadowEnabled == 0) return 1.0;
    vec3 proj = vLightSpacePos.xyz / vLightSpacePos.w;
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 ||
        proj.y < 0.0 || proj.y > 1.0) return 1.0;
    float bias = max(uShadowBias * (1.0 - dot(N, uLightDir)), uShadowBias * 0.2);
    float sum = 0.0;
    int count = 0;
    for (int x = -uPCFRadius; x <= uPCFRadius; ++x) {
        for (int y = -uPCFRadius; y <= uPCFRadius; ++y) {
            float d = texture(uShadowMap, proj.xy + vec2(x, y) * uShadowTexel).r;
            sum += (proj.z - bias > d) ? 0.0 : 1.0;
            count++;
        }
    }
    return sum / float(count);
}

uniform vec3 uCameraPos;
#include "fog.glsl"
void main() {
    // 逐叶颜色：基础草绿（整体调深）+ 较大明暗差（同种草不同株，深浅不一）
    vec3 albedo = uGrassColor * (0.60 + 0.30 * vSeed);
    // 一部分叶片偏黄绿（自然的草色差异）
    albedo = mix(albedo, albedo * vec3(1.10, 0.94, 0.72),
                 smoothstep(0.42, 0.85, vSeed) * 0.55);
    // 少量叶片枯黄（x>0.86 的种子），打破整齐划一的塑料感
    float dry = smoothstep(0.86, 1.0, vSeed);
    albedo = mix(albedo, albedo * vec3(1.05, 0.88, 0.55), dry * 0.35);
    // 叶尖略黄（草尖晒黄），叶根略暗
    float tip = smoothstep(0.55, 1.0, vUV.y);
    albedo = mix(albedo, albedo * vec3(1.06, 1.00, 0.86), tip * 0.45);
    albedo = mix(albedo, albedo * vec3(0.82, 0.90, 0.72), (1.0 - vUV.y) * 0.25);

    // 照明：叶面近似用世界 +Y 法线；abs 让正反两面都亮（单面薄片）
    vec3 N = vec3(0.0, 1.0, 0.0);
    vec3 L = normalize(uLightDir);
    float ndl    = abs(dot(N, L));
    float shadow = shadowFactor(N);
    vec3 color = uAmbient * albedo + albedo * uLightColor * (0.35 + 0.75 * ndl) * shadow;
    color *= 0.88; // 整体调深（避免 ACES 压缩抵消基色降深）

    // 色彩分级：曝光 -> ACES -> gamma -> 饱和度恢复（与 leaf.frag 相同）
    color *= uExposure;
    color = tonemapACES(color);
    color = pow(color, vec3(1.0 / 2.2));
    float luma = dot(color, vec3(0.2126f, 0.7152f, 0.0722f));
    color = mix(vec3(luma), color, 1.20f);

    FragColor = vec4(atmosphere(color, vWorld), 1.0);
}
