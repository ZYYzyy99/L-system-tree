#version 330 core
// 环境点缀片元着色：石头（石纹 + 苔藓）、灌木（叶团）、野花（调色板花瓣）
// 光照 / PCF 阴影 / 雾 / ACES + gamma + 饱和度，与 mesh.frag、grass.frag 完全同一条流水线
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec3 vLook;
in vec4 vLightSpacePos;
out vec4 FragColor;

uniform vec3  uLightDir;
uniform vec3  uLightColor;
uniform vec3  uCameraPos;
uniform vec3  uSkyAmbient;
uniform vec3  uGroundAmbient;
// 雾相关 uniform（颜色/密度/体积雾等）统一由下方 fog.glsl 的 include 提供
uniform float uExposure;

uniform sampler2DShadow uShadowMap;
uniform int   uShadowEnabled;
uniform float uShadowBias;
uniform float uShadowTexel;
uniform int   uPCFRadius;

uniform int   uKind;          // 0=石头 1=灌木 2=野花
uniform vec3  uFoliageColor;  // 叶片/苔藓基础色（随季节由 C++ 端传入）
uniform float uDryness;       // 秋季枯萎 0~1：花瓣褪色、叶色转黄
uniform float uSnowAmount;    // 冬季积雪 0~1：朝上的面挂雪
uniform vec3  uSnowColor;
uniform float uWetness;       // 雨天湿润反光 0~1

// 灌木叶片复用树冠的程序化叶片贴图（RGBA，带 alpha），与树冠同一季节混合
uniform sampler2D uTexA;
uniform sampler2D uTexB;
uniform float uBlend;

// ---- 世界坐标噪声：石纹、苔藓斑块 ----
float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float vnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm2(vec2 p) {
    float s = 0.0;
    float a = 0.5;
    for (int i = 0; i < 3; ++i) {
        s += a * vnoise(p);
        p *= 2.03;
        a *= 0.5;
    }
    return s;
}

// ---- ACES 电影级色调映射 ----
vec3 tonemapACES(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// ---- 旋转 Poisson disk 软阴影（与 mesh/leaf/grass 同款，让点缀接收树冠阴影） ----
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
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;               // 叶片/花瓣是单面薄片：背面朝相机时翻转法线
    float ao = clamp(length(vNormal), 0.0, 1.0);  // 顶点烘焙的遮蔽（石头=高度梯度，叶=内外层）

    vec3 wp = vWorldPos;
    vec3  albedo;
    float shininess = 8.0;
    float specStrength = 0.05;
    float transmission = 0.0;                  // 薄花瓣透光
    float ambientBoost = 0.85;                 // 灌木/野花提一点环境光，避免背光面糊成黑块

    if (uKind == 0) {
        // ---------------- 石头：层理 + 颗粒 + 成片苔藓 ----------------
        float strata = vnoise(vec2(wp.y * 2.6, (wp.x + wp.z) * 0.9));
        float grain  = fbm2(wp.xz * 4.5 + wp.y * 1.7);
        float stonePatch = fbm2(wp.xz * 1.3 + 21.7);   // patch 是 GLSL 保留字，不能作变量名
        float speck  = vnoise(wp.xz * 30.0 + wp.y * 12.0);          // 细石粒

        vec3 base = mix(vec3(0.16, 0.155, 0.145), vec3(0.42, 0.40, 0.36), grain);
        base *= 0.58 + 0.62 * strata;                                // 层理沟槽
        base *= 0.78 + 0.34 * stonePatch;                            // 大块深浅
        base *= 0.88 + 0.22 * speck;
        base *= 0.85 + 0.30 * fract(vLook.z * 3.71);                 // 每颗石头底色略不同

        // 苔藓只长在朝上的缓坡上，用低频噪声控制"成片"而不是全包
        float moss = smoothstep(0.36, 0.78, fbm2(wp.xz * 1.1 + 5.1))
                   * smoothstep(0.12, 0.75, N.y) * (1.0 - uSnowAmount);
        vec3 mossColor = vec3(0.20, 0.30, 0.12) * (0.85 + 0.55 * grain);
        albedo = mix(base, mossColor, moss * 0.53);

        albedo *= mix(0.34, 1.0, pow(ao, 1.6));      // 底部/缝隙强压暗，石头才"坐得住"
        float snow = smoothstep(0.30, 0.85, N.y) * uSnowAmount;
        albedo = mix(albedo, uSnowColor, snow * 0.92);
        albedo *= mix(1.0, 0.58, uWetness * (1.0 - snow));
        shininess = mix(24.0, 96.0, uWetness);
        specStrength = mix(0.08, 0.34, uWetness);
    } else if (uKind == 1) {
        float tag = vUV.y;
        if (tag < 1.0) {
            // 只取季节贴图中央的叶色，轮廓由折叶网格和阴影共用。
            vec2 uv = vec2(0.5) + (vUV - 0.5) * vec2(0.18, 0.38);
            vec3 pigment = mix(texture(uTexA, uv), texture(uTexB, uv), uBlend).rgb;
            vec3 leaf = mix(uFoliageColor * vec3(0.38, 0.58, 0.33), pigment, 0.42);
            leaf *= 0.68 + 0.26 * fract(vLook.z * 5.7);
            leaf *= 0.86 + 0.19 * tag + 0.09 * smoothstep(0.47, 0.5, 0.5-abs(vUV.x-0.5));
            albedo = leaf * ao * mix(0.64, 1.0, smoothstep(0.0, 0.5, wp.y));
            transmission = 0.11;
            ambientBoost = 1.15;
        } else {
            albedo = vec3(0.19, 0.125, 0.07) * ao;
            ambientBoost = 1.30;
        }
        float snow = smoothstep(0.40, 0.90, N.y) * uSnowAmount * (tag < 1.0 ? 0.85 : 0.0);
        albedo = mix(albedo, uSnowColor, snow);
        shininess = 6.0;
    } else {
        // ---------------- 野花：茎叶 / 花瓣 / 花心 ----------------
        float part = vUV.y;
        ambientBoost = 1.25;
        if (part < 0.5) {
            albedo = mix(vec3(0.15, 0.28, 0.10), uFoliageColor * 0.85, 0.45)
                   * mix(0.70, 1.0, ao);
        } else if (part < 1.5) {
            // 四色野花调色板：白 / 黄 / 紫 / 粉（按实例色调种子选）
            float t = vLook.z;
            vec3 petal = t < 0.30 ? vec3(0.95, 0.94, 0.90)
                       : t < 0.58 ? vec3(0.97, 0.82, 0.26)
                       : t < 0.80 ? vec3(0.74, 0.55, 0.88)
                                  : vec3(0.95, 0.58, 0.68);
            petal *= 0.90 + 0.18 * vUV.x;
            petal = mix(petal, vec3(0.58, 0.47, 0.23), uDryness * 0.80);   // 秋季褪成干花
            albedo = petal;
            transmission = 0.35;
        } else {
            albedo = vec3(0.93, 0.76, 0.28);                                // 花心
        }
    }

    vec3 L = normalize(uLightDir);
    vec3 V = normalize(uCameraPos - wp);
    vec3 H = normalize(L + V);

    float ndl    = max(dot(N, L), 0.0);
    float shadow = shadowFactor(N);
    float spec   = pow(max(dot(N, H), 0.0), shininess) * specStrength * shadow * ndl;
    float back   = max(dot(-N, L), 0.0);      // 背光：花瓣/叶片透光

    vec3 ambient = mix(uGroundAmbient, uSkyAmbient, N.y * 0.5 + 0.5) * albedo * ambientBoost;
    vec3 color = ambient
               + albedo * uLightColor * ndl * shadow
               + uLightColor * spec
               + albedo * uLightColor * back * transmission * (0.4 + 0.6 * shadow);

    if (uWetness > 0.01 && uKind == 0) {
        float fresnel = pow(1.0 - max(dot(N, V), 0.0), 4.0);
        vec3 wetSkyRefl = mix(uFogColor, uSkyAmbient * 2.2, 0.5);
        color += wetSkyRefl * fresnel * 0.28 * uWetness * (1.0 - uSnowAmount);
    }


    // 色彩分级：曝光 -> ACES -> gamma -> 饱和度恢复
    color *= uExposure;
    color = tonemapACES(color);
    color = pow(color, vec3(1.0 / 2.2));
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luma), color, 1.20);

    FragColor = vec4(atmosphere(color, vWorldPos), 1.0);
}