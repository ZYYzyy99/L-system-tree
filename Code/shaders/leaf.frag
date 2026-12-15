#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vLightSpacePos;
in float vThreshold;
in float vCrownAO;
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
uniform vec3  uSkyAmbient;
uniform vec3  uGroundAmbient;

uniform sampler2DShadow uShadowMap;
uniform int   uShadowEnabled;
uniform float uShadowBias;
uniform float uShadowTexel;
uniform int   uPCFRadius;

uniform float uTransmission;   // 次表面散射强度：阳光从叶片背面透出的程度
uniform vec3  uTransmissionColor; // 透射颜色乘子：按季节偏黄绿/秋橙红
uniform float uTransmissionMax;   // 透射上限，避免整片叶子发光
uniform float uColorJitter;    // 单片叶子的色相抖动幅度（0~1）
uniform float uExposure;       // 曝光参数，色彩分级用
uniform float uWetness;        // 雨天湿润反光 0~1

// ---- ACES 电影级色调映射 ----
vec3 tonemapACES(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// ---- 阴影：旋转 Poisson disk 软阴影（与 mesh/grass/decor 同款） ----
const vec2 kPoissonDisk[16] = vec2[16](
    vec2(-0.94201624, -0.39906216), vec2( 0.94558609, -0.76890725),
    vec2(-0.09418410, -0.92938870), vec2( 0.34495938,  0.29387760),
    vec2(-0.91588581,  0.45771432), vec2(-0.81544232, -0.87912464),
    vec2(-0.38277543,  0.27676845), vec2( 0.97484398,  0.75648379),
    vec2( 0.44323325, -0.97511554), vec2( 0.53742981, -0.47373420),
    vec2(-0.26496911, -0.41893023), vec2( 0.79197514,  0.19090188),
    vec2(-0.24188840,  0.99706507), vec2(-0.81409955,  0.91437590),
    vec2( 0.19984126,  0.78641367), vec2( 0.14383161, -0.14100790));

float shadowFactor(vec3 N) {
    if (uShadowEnabled == 0) return 1.0;
    vec3 proj = vLightSpacePos.xyz / vLightSpacePos.w;
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 ||
        proj.y < 0.0 || proj.y > 1.0) return 1.0;
    float bias = max(uShadowBias * (1.0 - dot(N, uLightDir)), uShadowBias * 0.2);
    float angle = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;
    float s = sin(angle), c = cos(angle);
    mat2 rot = mat2(c, -s, s, c);
    float radius = float(uPCFRadius) * 3.0;
    float sum = 0.0;
    for (int i = 0; i < 12; ++i) {
        vec2 offset = rot * kPoissonDisk[i] * radius;
        sum += texture(uShadowMap, vec3(proj.xy + offset * uShadowTexel, proj.z - bias));
    }
    return sum / 12.0;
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
    vec3 V = normalize(uCameraPos - vWorldPos);

    float shadow  = shadowFactor(N);
    float ndl     = dot(N, L);
    float wrapped = clamp((ndl + 0.30) / 1.30, 0.0, 1.0);

    // 次表面散射近似：光从叶片背后射入时薄叶透光。
    // 只有逆光（相机-叶片-太阳接近共线）时透射明显；侧看/顺光减弱，避免整片树冠发亮。
    float backlit      = clamp(-ndl, 0.0, 1.0);
    float throughView  = clamp(dot(V, -L), 0.0, 1.0);
    float viewWeight   = mix(0.22, 1.0, pow(throughView, 1.5));
    float transmission = min(uTransmission * pow(backlit, 1.6) * viewWeight, uTransmissionMax);

    vec3 ambient = mix(uGroundAmbient, uSkyAmbient, N.y * 0.5 + 0.5) * albedo * vCrownAO;
    vec3 diffuse = albedo * uLightColor * wrapped * shadow * mix(0.66, 1.0, vCrownAO);
    // 透射色 = 叶色 × 季节乘子：保留叶脉/纹理，而不是直接换成纯黄绿
    vec3 transTint = clamp(albedo * uTransmissionColor, 0.0, 1.6);
    vec3 sss = transTint * uLightColor * transmission * shadow * mix(0.55, 1.0, vCrownAO);

    // 蜡质层：雨天水膜增强叶片湿润高光与菲涅尔天光泛白
    vec3 H = normalize(L + V);
    float wetSpec = mix(0.045, 0.18, uWetness);
    float spec = pow(max(dot(N, H), 0.0), mix(64.0, 96.0, uWetness)) * wetSpec
               * shadow * smoothstep(0.0, 0.25, ndl) * vCrownAO;
    float wetFresnel = pow(1.0 - max(dot(N, V), 0.0), 4.0) * uWetness * 0.12 * vCrownAO;

    vec3 color = ambient + diffuse + sss + uLightColor * spec + uSkyAmbient * wetFresnel * 2.0;

    // 色彩分级：曝光 -> ACES -> gamma -> 饱和度恢复
    // 曝光：由 WindowsApp::applyLighting 通过 uExposure 提供（当前 0.62）
    color *= uExposure;
    color = tonemapACES(color);
    color = pow(color, vec3(1.0 / 2.2));
    float luma = dot(color, vec3(0.2126f, 0.7152f, 0.0722f));
    color = mix(vec3(luma), color, 1.20f);

    FragColor = vec4(atmosphere(color, vWorldPos), 1.0);
}
