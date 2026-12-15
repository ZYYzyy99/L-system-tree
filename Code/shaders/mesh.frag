#version 330 core
uniform float uRootRadius;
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
uniform vec3  uSkyAmbient;     // 半球环境光：法线朝上的天空补光（冷蓝）
uniform vec3  uGroundAmbient;  // 半球环境光：法线朝下的地面反弹（偏暖/雪地冷亮）
uniform float uShininess;

uniform sampler2DShadow uShadowMap;
uniform int   uShadowEnabled;
uniform float uShadowBias;
uniform float uShadowTexel;
uniform int   uPCFRadius;


uniform float uSnowAmount;       // 积雪覆盖度 0~1（地面全铺，树干仅朝上面挂雪）
uniform vec3  uSnowColor;        // 积雪颜色
uniform float uDirtAmount;       // 秋季泥土化程度 0~1（树干绘制时置 0）
uniform vec3  uDirtColor;        // 裸土颜色
uniform float uAutumnAmount;     // 纯秋季权重 0~1（驱动枯草调色与树下落叶地毯）
uniform float uCrownGroundRadius;// 树冠投影半径（米），控制树下落叶地毯范围
uniform float uWetness;          // 雨天表面湿润度 0~1（水洼、涟漪、深湿色、湿润反光）
uniform float uRainTime;         // 驱动水洼雨滴同心波纹的时间戳

uniform sampler2D uNormalMapA; // 树皮法线贴图（季节 A）
uniform sampler2D uNormalMapB; // 树皮法线贴图（季节 B）
uniform int   uUseNormalMap;   // 1 = 启用(树干)，0 = 关闭(地面)
uniform float uExposure;       // 曝光参数，色彩分级用

uniform vec3  uTreePos;        // 树根世界位置（土壤圈圆心）
uniform float uSoilRadius;     // 树根土壤圈半径（米，0 = 关闭）
uniform vec3  uSoilColor;      // 树根附近裸土颜色
uniform float uSoilFeather;    // 土壤圈边缘过渡宽度（0~1，越大过渡越宽）
uniform float uGrassFadeStart; // 远处草地开始变纯绿的距离（米）
uniform float uGrassFadeEnd;   // 远处草地完全纯绿的距离（米）

// ---- 地表斑块噪声：让裸土/积雪成片覆盖，而不是整体调色 ----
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

// 3 个八度：大斑块 + 边缘碎斑，够用且不贵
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

// amount 0->1：阈值从"只有最高点露头"扫到"全覆盖"
// 交界处保留噪声的不规则边缘，于是呈现交织的斑块
float coverMask(float amount, float n) {
    float t = 1.0 - amount;
    float m = smoothstep(t + 0.08, t + 0.38, n);   // 峰值也留一点未覆盖的斑
    return m * smoothstep(0.0, 0.12, amount);
}

// ---- ACES 电影级色调映射：压高光、提暗部，消除死白 ----
vec3 tonemapACES(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// ---- 阴影：旋转 Poisson disk 软阴影 ----
// 16 tap 比原来的 5x5 方阵更软、更省；逐像素旋转打散规则采样造成的条带。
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
    float radius = float(uPCFRadius) * 3.0;   // 2 -> 约 6 texel，树影边缘更软

    float sum = 0.0;
    for (int i = 0; i < 12; ++i) {
        vec2 offset = rot * kPoissonDisk[i] * radius;
        sum += texture(uShadowMap, vec3(proj.xy + offset * uShadowTexel, proj.z - bias));
    }
    return sum / 12.0;
}

// ---- 由屏幕空间导数重建 TBN，把切线空间法线贴图转回世界空间 ----
// 让树皮拥有真实的沟壑凹凸；地面使用解析世界坐标有限差分，避免 dFdx 产生 2x2 块状棱角
vec3 appliedNormal(vec3 N) {
    if (uUseNormalMap != 1) {
        float distXZ = length(uCameraPos.xz - vWorldPos.xz);
        float reliefFade = (1.0 - smoothstep(10.0, 26.0, distXZ)) * (1.0 - 0.65 * uSnowAmount);
        if (reliefFade <= 0.001) return N;
        const float eps = 0.06;
        vec2 p = vWorldPos.xz * 3.6;
        float hC = fbm2(p);
        float hX = fbm2(p + vec2(eps, 0.0));
        float hZ = fbm2(p + vec2(0.0, eps));
        // 在实际地形坡面法线 N 上叠加微扰，保留大尺度山丘明暗
        return normalize(N + vec3(hC - hX, 0.0, hC - hZ) * (1.15 * reliefFade));
    }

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

#include "fog.glsl"
void main() {
    // 世界坐标噪声斑块（树根土壤圈与季节覆盖共用）
    vec2 wp = vWorldPos.xz;
    vec3 albedo;
    if (uUseNormalMap == 1) {
        // 树干/树枝：原样采样（UV 不做扰动，避免扭曲树皮）
        albedo = mix(texture(uTexA, vUV).rgb, texture(uTexB, vUV).rgb, uBlend) * uBaseColor;
    } else {
        // 草地近中景：降低重复感
        //  ① UV 低频扰动（±0.03 格 ≈ ±12cm），打散平铺网格的直线规律
        vec2 gUV = vUV + 0.03 * vec2(vnoise(wp * 3.1 + 1.7) - 0.5,
                                     vnoise(wp * 3.1 + 9.1) - 0.5);
        albedo = mix(texture(uTexA, gUV).rgb, texture(uTexB, gUV).rgb, uBlend) * uBaseColor;
        //  ② 草色斑驳：约 1m 尺度明暗起伏（真实草地深浅不一的草丛团）
        albedo *= 0.94 + 0.12 * (fbm2(wp * 1.05 + 3.7) / 0.875);
        //  ③ 远处草地直接渲染成均匀草绿：取贴图最高 mip 平均色（季节一致），
        //     消除远景平铺重复与摩尔纹；雾照常叠加
        float distXZ = length(uCameraPos.xz - vWorldPos.xz);
        float farFade = smoothstep(uGrassFadeStart, uGrassFadeEnd, distXZ);
        vec3 flatGrass = mix(textureLod(uTexA, gUV, 9.0).rgb,
                             textureLod(uTexB, gUV, 9.0).rgb, uBlend) * uBaseColor;
        albedo = mix(albedo, flatGrass, farFade);
        //  ④ 地形高低与坡度色彩微调：低谷更润深、丘顶略暖亮、陡坡露微土色，拉开地形层次
        float elevTint = clamp(vWorldPos.y * 0.14, -0.18, 0.22);
        albedo *= mix(vec3(0.90, 0.96, 0.92), vec3(1.08, 1.04, 0.94), elevTint * 2.5 + 0.45);
        float slope = clamp(1.0 - normalize(vNormal).y, 0.0, 1.0);
        albedo = mix(albedo, uSoilColor * 0.85, smoothstep(0.03, 0.22, slope) * 0.35);
    }

    float nBig  = fbm2(wp * 0.22);           // 4~5 米尺度的大斑块
    float nFine = fbm2(wp * 0.90 + 11.7);    // 边界处的碎斑

    // ① 树根土壤圈：以树根为圆心的裸土，中心全土、边缘向草地软过渡；
    //    碎斑噪声让土色不单调（细小土粒/枯叶痕）
    float dRoot = length(wp - uTreePos.xz);
    float soilMask = (uSoilRadius > 0.001)
        ? 1.0 - smoothstep(uSoilRadius * (1.0 - uSoilFeather), uSoilRadius, dRoot)
        : 0.0;
    // 真实土壤：均匀棕底 + ~0.3~0.4m 尺度的深浅色块（有深棕有浅棕）。
    // 深块偏暗红棕、浅块偏亮沙色，始终 R>G>B 保持棕色域，不混入绿/灰；
    // ~3cm 细颗粒保留（土质感的微噪点），低频块只做平滑明暗、不成棱角
    float patchN  = fbm2(wp * 2.6 + 5.9) / 0.875;   // 主块（0~1，多八度平滑）
    float patch2  = vnoise(wp * 7.9 + 33.7);        // 次块（更小更密的斑）
    float soilPatch = clamp(mix(patchN, patch2, 0.30), 0.0, 1.0);   // patch 是 GLSL 保留字，不能作变量名
    soilPatch = smoothstep(0.15, 0.85, soilPatch);  // 拉开明暗：深块更明显、浅块更亮
    vec3  soilTint = mix(vec3(0.80, 0.72, 0.60),    // 深棕：更暗、更红
                         vec3(1.15, 1.10, 1.02), soilPatch);  // 浅棕：更亮、偏沙
    vec3 soil = uSoilColor * soilTint * (0.985 + 0.03 * vnoise(wp * 34.0 + 7.1));
    albedo = mix(albedo, soil, soilMask);

    // ② 地表季节覆盖：让裸土/积雪一片片长出来，交界处自然交错

    // ①b 根际泥土/树荫/贴近地面深色树皮（樱花树分支合入）
    // 根际的泥土、树荫和贴近地面的深色树皮，随主干粗细缩放。
    if (uRootRadius > 0.0) {
        float r = length(vWorldPos.xz) / uRootRadius;
        if (uUseNormalMap == 0 && r < 8.0) {
            float speckle = fbm2(vWorldPos.xz*9.0);
            float edge = r + (speckle-0.5)*3.8;
            float soil = 1.0-smoothstep(1.3,5.7,edge);
            albedo = mix(albedo, uDirtColor*(0.48+0.85*speckle),soil);
        } else if (uUseNormalMap != 0) {
            float contact = smoothstep(0.0, 0.85 * uRootRadius, vWorldPos.y - uTreePos.y);
            albedo *= mix(vec3(0.42, 0.36, 0.31), vec3(1.0), contact);
        }
    }

    // 地表季节覆盖 / 树干冬季顶面挂雪
    float barkSnowMask = 0.0;
    if (uUseNormalMap == 0) {
        // 秋季余草转暖枯黄：消除树根周围残留的突兀亮绿斑
        if (uDirtAmount > 0.001) {
            float gLuma = dot(albedo, vec3(0.299, 0.587, 0.114));
            vec3 autumnGrass = mix(vec3(gLuma) * vec3(1.08, 0.86, 0.50),
                                   vec3(0.32, 0.25, 0.12), 0.45);
            albedo = mix(albedo, autumnGrass, smoothstep(0.0, 0.85, uDirtAmount) * 0.88);
        }

        if (uSnowAmount > 0.001 || uDirtAmount > 0.001) {
            float n = nBig * 0.62 + nFine * 0.38;

            // 秋天：草色褪去，露出斑驳裸土（土壤圈之外也逐步变土）
            float dirtMask = coverMask(uDirtAmount, n);
            vec3 drySoil = uDirtColor * (0.72 + 0.55 * nFine);
            albedo = mix(albedo, drySoil, dirtMask);
        }

        // 秋季树下落叶地毯：在树冠投影区及风吹外缘铺一层红橙金落叶碎斑
        if (uAutumnAmount > 0.001 && uCrownGroundRadius > 0.1) {
            float crownR = uCrownGroundRadius;
            float litterNoise = fbm2(wp * 0.72 + 4.3);
            float radial = 1.0 - smoothstep(crownR * 0.45, crownR * 1.85,
                                            dRoot + (litterNoise - 0.5) * crownR * 0.90);
            float leafClump = smoothstep(0.22, 0.70, fbm2(wp * 1.85 + 17.2) + 0.34 * radial);
            // 多尺度叶片碎点：中频叶堆 + 高频单叶斑点，避免大块模糊色斑
            float leafMid   = vnoise(wp * 16.0 + 3.1);
            float leafFine  = vnoise(wp * 38.0 + 11.7);
            float leafSpeck = smoothstep(0.32, 0.78, leafMid * 0.55 + leafFine * 0.45);
            float leafTone  = vnoise(wp * 24.0 + 21.4);
            float litterMask = radial * leafClump * uAutumnAmount * (0.35 + 0.65 * leafSpeck);
            vec3 goldLeaf   = vec3(0.48, 0.28, 0.06);
            vec3 russetLeaf = vec3(0.36, 0.14, 0.05);
            vec3 dryLeaf    = vec3(0.22, 0.13, 0.06);
            vec3 leafCol = mix(russetLeaf, goldLeaf, smoothstep(0.28, 0.76, leafTone));
            leafCol = mix(dryLeaf, leafCol, 0.35 + 0.65 * leafSpeck);
            albedo = mix(albedo, leafCol, clamp(litterMask * 0.90, 0.0, 0.90));
        }

    // 冬天：雪盖在最上层（覆盖土壤圈与秋季落叶，符合现实）
        float snowMask = 0.0;
        if (uSnowAmount > 0.001) {
            float nSnow = nBig * 0.55 + nFine * 0.45 + 0.06;
            snowMask = coverMask(uSnowAmount, nSnow);
            vec3 snowy = uSnowColor * (0.93 + 0.10 * nFine);
            albedo = mix(albedo, snowy, snowMask);
        }
        // 雨天地面吸湿变深（非雪地）
        if (uWetness > 0.001) {
            albedo *= mix(1.0, 0.56, uWetness * (1.0 - snowMask));
        }
    } else if (uSnowAmount > 0.001) {
        // 树干 / 树枝 / 板根冬季顶面挂雪：只落在朝上的枝面与根脊顶部，底面保留深冷树皮
        float upFace = smoothstep(0.32, 0.78, normalize(vNormal).y);
        float snowPatch = fbm2(wp * 2.4 + vec2(vWorldPos.y * 1.35, -vWorldPos.y * 0.95));
        barkSnowMask = upFace * smoothstep(0.22, 0.68, snowPatch + 0.30 * uSnowAmount) * uSnowAmount;
        vec3 barkSnow = uSnowColor * (0.94 + 0.08 * snowPatch);
        albedo = mix(albedo, barkSnow, barkSnowMask * 0.92);
    }
    if (uUseNormalMap == 1 && uWetness > 0.001) {
        // 雨打树皮：多孔树皮吸水后明显变深
        albedo *= mix(1.0, 0.54, uWetness * (1.0 - barkSnowMask));
    }

    vec3 N = normalize(appliedNormal(vNormal));
    vec3 L = normalize(uLightDir);
    vec3 V = normalize(uCameraPos - vWorldPos);

    // 雨天地表水洼 + 动态雨滴波纹法线（低洼平缓区局部积水，保留周围深润湿土与草地）
    float puddle = 0.0;
    float rippleGlint = 0.0;
    if (uUseNormalMap == 0 && uWetness > 0.01 && uSnowAmount < 0.5) {
        float flatSlope = smoothstep(0.962, 0.994, normalize(vNormal).y);
        float rootClear = smoothstep(0.75, 1.95, dRoot);
        float puddleField = fbm2(wp * 0.34 + vec2(2.3, 7.1));
        float lowBias = smoothstep(0.45, -0.55, vWorldPos.y);
        puddle = flatSlope * rootClear
               * smoothstep(0.51, 0.61, puddleField + 0.08 * lowBias)
               * uWetness * (1.0 - uSnowAmount);
        if (puddle > 0.01) {
            // 积水坑底比普通湿土更暗，增强水洼深邃感
            albedo *= mix(1.0, 0.52, puddle);
            // 水洼水面平滑归向世界 +Y，并叠加 2 层动态雨滴扩散同心波纹
            vec2 rip = vec2(0.0);
            for (int rIdx = 0; rIdx < 2; ++rIdx) {
                float sc = (rIdx == 0) ? 1.90 : 3.35;
                vec2 rp = wp * sc + vec2(float(rIdx) * 13.7, float(rIdx) * 5.3);
                vec2 cell = floor(rp);
                vec2 f = fract(rp);
                float h1 = hash21(cell);
                float h2 = hash21(cell + 19.3);
                vec2 center = vec2(0.22 + 0.56 * h1, 0.22 + 0.56 * h2);
                vec2 diff = f - center;
                float dist = length(diff);
                float phase = fract(uRainTime * (1.05 + 0.45 * h1) + h2 * 7.0);
                float ringPos = phase * 0.46;
                float env = exp(-pow((dist - ringPos) * 20.0, 2.0)) * (1.0 - phase) * smoothstep(0.0, 0.08, phase);
                float wave = cos((dist - ringPos) * 58.0) * env;
                rip += (diff / max(dist, 1e-4)) * wave;
                rippleGlint += abs(wave);
            }
            vec3 waterN = normalize(vec3(rip.x * 0.28, 1.0, rip.y * 0.28));
            N = normalize(mix(N, waterN, puddle * 0.94));
        }
    }

    vec3 H = normalize(L + V);
    float ndl    = max(dot(N, L), 0.0);
    float shadow = shadowFactor(N);

    vec3 ambient = mix(uGroundAmbient, uSkyAmbient, N.y * 0.5 + 0.5) * albedo;
    vec3 diffuse = albedo * uLightColor * ndl * shadow;

    float shin = (uUseNormalMap == 1)
               ? mix(uShininess, 82.0, uWetness)
               : mix(mix(uShininess, 48.0, uWetness), 190.0, puddle);
    float specBase = (uUseNormalMap == 1)
                   ? mix(0.065, 0.28, uWetness)
                   : mix(mix(0.08, 0.22, uWetness), 0.95, puddle);
    float spec   = pow(max(dot(N, H), 0.0), shin) * specBase * shadow * ndl;
    spec *= (1.0 - soilMask * (1.0 - uWetness)) * (1.0 - barkSnowMask);

    vec3 color = ambient + diffuse + uLightColor * spec;

    // 湿润水膜菲涅尔天空反射：水洼按物理菲涅尔倒映天光与波纹高光，保留坑底深色湿土层次
    if (uWetness > 0.01) {
        float ndv = max(dot(N, V), 0.0);
        float fresnel = 0.04 + 0.96 * pow(1.0 - ndv, 4.2);
        vec3 skyReflBase = mix(uFogColor * 0.58, uSkyAmbient * 1.40 + uLightColor * 0.14, 0.48);
        vec3 wetSkyRefl = skyReflBase * mix(0.50, 1.0, shadow);
        if (uUseNormalMap == 0) {
            float reflAmt = puddle * (0.14 + 0.72 * fresnel) + (1.0 - puddle) * uWetness * fresnel * 0.16;
            color = mix(color, wetSkyRefl, clamp(reflAmt * (1.0 - uSnowAmount), 0.0, 0.80));
            // 水洼雨滴涟漪的细微天光高光
            color += skyReflBase * (rippleGlint * puddle * 0.28) * (1.0 - uSnowAmount);
        } else {
            color += skyReflBase * fresnel * 0.24 * uWetness * (1.0 - barkSnowMask);
        }
    }


    // 色彩分级：曝光 -> ACES -> gamma -> 饱和度恢复，让直出颜色接近照片
    // 曝光：由 WindowsApp::applyLighting 通过 uExposure 提供（当前 0.62）
    color *= uExposure;
    color = tonemapACES(color);
    color = pow(color, vec3(1.0 / 2.2));
    // ACES 会压缩色彩差异，略微拉回色度，避免画面发灰
    float luma = dot(color, vec3(0.2126f, 0.7152f, 0.0722f));
    color = mix(vec3(luma), color, 1.20f);

    FragColor = vec4(atmosphere(color, vWorldPos), 1.0);
}
