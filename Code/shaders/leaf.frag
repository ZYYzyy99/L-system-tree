#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vLightSpacePos;
in float vThreshold;
out vec4 FragColor;

uniform sampler2D uTexA;
uniform sampler2D uTexB;
uniform float uBlend;
uniform float uAlphaCutoff;
uniform float uLeafDensity;    // 四季：1=满树，0=光秃
uniform vec3  uBaseColor;

uniform vec3  uLightDir;
uniform vec3  uLightColor;
uniform vec3  uCameraPos;
uniform vec3  uAmbient;

uniform sampler2D uShadowMap;
uniform int   uShadowEnabled;
uniform float uShadowBias;
uniform float uShadowTexel;
uniform int   uPCFRadius;

uniform float uTransmission;   // 次表面散射强度：阳光从叶片背面透出的程度
uniform float uColorJitter;    // 单片叶子的色相抖动幅度（0~1）
uniform float uExposure;       // 曝光参数，色彩分级用

// ---- ACES 电影级色调映射 ----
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

#include "fog.glsl"
void main() {
    // 落叶：每片叶子有随机阈值，密度低于它就消失
    if (vThreshold > uLeafDensity) discard;

    vec4 texA = texture(uTexA, vUV);
    vec4 texB = texture(uTexB, vUV);
    vec4 texel = mix(texA, texB, uBlend);
    if (texel.a < uAlphaCutoff) discard;

    vec3 albedo = texel.rgb * uBaseColor;

    // 叶色抖动：用每片叶子的随机阈值做种子，产生深浅不一的叶片，
    // 打破"所有叶子同色"的塑料感
    float j = fract(vThreshold * 127.1 + 0.5) * 2.0 - 1.0;   // [-1, 1]
    vec3 jitterTint = vec3(1.0 + 0.25 * j, 1.0 - 0.12 * j, 1.0 - 0.18 * j);
    albedo *= mix(vec3(1.0), jitterTint, uColorJitter);

    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    vec3 L = normalize(uLightDir);

    float shadow  = shadowFactor(N);
    float ndl     = dot(N, L);
    float wrapped = clamp((ndl + 0.30) / 1.30, 0.0, 1.0);

    // 次表面散射近似：光从叶片背后射入时，薄叶整体透光发亮
    float backlit      = clamp(-ndl, 0.0, 1.0);
    float transmission = uTransmission * pow(backlit, 1.6);

    vec3 ambient = uAmbient * albedo;
    vec3 diffuse = albedo * uLightColor * wrapped * shadow;
    vec3 sss     = albedo * uLightColor * transmission * shadow;

    vec3 color = ambient + diffuse + sss;

    // 色彩分级：曝光 -> ACES -> gamma -> 饱和度恢复
    // 曝光：由 WindowsApp::applyLighting 通过 uExposure 提供（当前 0.62）
    color *= uExposure;
    color = tonemapACES(color);
    color = pow(color, vec3(1.0 / 2.2));
    float luma = dot(color, vec3(0.2126f, 0.7152f, 0.0722f));
    color = mix(vec3(luma), color, 1.20f);

    FragColor = vec4(atmosphere(color, vWorldPos), 1.0);
}
