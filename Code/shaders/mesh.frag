#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vLightSpacePos;
out vec4 FragColor;

uniform sampler2D uTexA;
uniform sampler2D uTexB;
uniform float uBlend;          // 0 -> A, 1 -> B（四季过渡）
uniform vec3  uBaseColor;

uniform vec3  uLightDir;
uniform vec3  uLightColor;
uniform vec3  uCameraPos;
uniform vec3  uAmbient;
uniform float uShininess;

uniform sampler2D uShadowMap;
uniform int   uShadowEnabled;
uniform float uShadowBias;
uniform float uShadowTexel;
uniform int   uPCFRadius;

uniform vec3  uFogColor;
uniform float uFogDensity;

uniform sampler2D uNormalMapA; // 树皮法线贴图（季节 A）
uniform sampler2D uNormalMapB; // 树皮法线贴图（季节 B）
uniform int   uUseNormalMap;   // 1 = 启用(树干)，0 = 关闭(地面)
uniform float uExposure;       // 曝光参数，色彩分级用

// ---- ACES 电影级色调映射：压高光、提暗部，消除死白 ----
vec3 tonemapACES(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// ---- 阴影：PCF 软阴影 ----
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

// ---- 由屏幕空间导数重建 TBN，把切线空间法线贴图转回世界空间 ----
// 让树皮拥有真实的沟壑凹凸，而无需增加网格面数
vec3 appliedNormal(vec3 N) {
    if (uUseNormalMap == 0) return N;

    vec3 dp1 = dFdx(vWorldPos);
    vec3 dp2 = dFdy(vWorldPos);
    vec2 duv1 = dFdx(vUV);
    vec2 duv2 = dFdy(vUV);

    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invMax = inversesqrt(max(dot(T, T), dot(B, B)));
    mat3 tbn = mat3(T * invMax, B * invMax, N);

    vec3 nA = texture(uNormalMapA, vUV).xyz * 2.0 - 1.0;
    vec3 nB = texture(uNormalMapB, vUV).xyz * 2.0 - 1.0;
    vec3 n = normalize(mix(nA, nB, uBlend));
    n = normalize(tbn * n);
    return dot(n, N) < 0.0 ? N : n;   // 防翻转保护
}

void main() {
    vec3 albedo = mix(texture(uTexA, vUV).rgb, texture(uTexB, vUV).rgb, uBlend) * uBaseColor;

    vec3 N = normalize(appliedNormal(vNormal));
    vec3 L = normalize(uLightDir);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 H = normalize(L + V);

    float ndl    = max(dot(N, L), 0.0);
    float shadow = shadowFactor(N);

    vec3 ambient = uAmbient * albedo;
    vec3 diffuse = albedo * uLightColor * ndl * shadow;
    float spec   = pow(max(dot(N, H), 0.0), uShininess) * 0.12 * shadow * ndl;

    vec3 color = ambient + diffuse + uLightColor * spec;

    // 雾：远处的枝条沉入大气
    float dist = length(uCameraPos - vWorldPos);
    float fog  = 1.0 - exp(-uFogDensity * dist);
    color = mix(color, uFogColor, clamp(fog, 0.0, 0.85));

    // 色彩分级：曝光 -> ACES -> gamma -> 饱和度恢复，让直出颜色接近照片
    // 曝光：由 WindowsApp::applyLighting 通过 uExposure 提供（当前 0.62）
    color *= uExposure;
    color = tonemapACES(color);
    color = pow(color, vec3(1.0 / 2.2));
    // ACES 会压缩色彩差异，略微拉回色度，避免画面发灰
    float luma = dot(color, vec3(0.2126f, 0.7152f, 0.0722f));
    color = mix(vec3(luma), color, 1.20f);

    FragColor = vec4(color, 1.0);
}
