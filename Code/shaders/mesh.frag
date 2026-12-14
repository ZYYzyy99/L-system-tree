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
uniform vec3  uAmbient;
uniform float uShininess;

uniform sampler2D uShadowMap;
uniform int   uShadowEnabled;
uniform float uShadowBias;
uniform float uShadowTexel;
uniform int   uPCFRadius;

uniform vec3  uFogColor;
uniform float uFogDensity;

uniform float uSnowAmount;     // 地面积雪覆盖度 0~1（树干绘制时置 0）
uniform vec3  uSnowColor;      // 积雪颜色
uniform float uDirtAmount;     // 秋季泥土化程度 0~1（树干绘制时置 0）
uniform vec3  uDirtColor;      // 裸土颜色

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
    if (uUseNormalMap != 1) return N;   // 地面不做屏幕空间浮雕：低频率高度场经 dFdx 会形成棱角分明的明暗斑块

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
            float contact = smoothstep(0.0,0.85*uRootRadius,vWorldPos.y);
            albedo *= mix(vec3(0.42,0.36,0.31),vec3(1.0),contact);
        }
    }

    // 地表季节覆盖：世界坐标噪声做"斑块遮罩"，
    // 让裸土/积雪一片片长出来，交界处自然交错

    if (uSnowAmount > 0.001 || uDirtAmount > 0.001) {
        float n = nBig * 0.62 + nFine * 0.38;

        // 秋天：草色褪去，露出斑驳裸土（土壤圈之外也逐步变土）
        float dirtMask = coverMask(uDirtAmount, n);
        vec3 drySoil = uDirtColor * (0.72 + 0.55 * nFine);
        albedo = mix(albedo, drySoil, dirtMask);

        // 冬天：雪盖在最上层（树根土壤圈也被雪盖住，符合现实）
        float nSnow = nBig * 0.55 + nFine * 0.45 + 0.06;
        float snowMask = coverMask(uSnowAmount, nSnow);
        vec3 snowy = uSnowColor * (0.93 + 0.10 * nFine);
        albedo = mix(albedo, snowy, snowMask);
    }

    vec3 N = normalize(appliedNormal(vNormal));
    vec3 L = normalize(uLightDir);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 H = normalize(L + V);

    float ndl    = max(dot(N, L), 0.0);
    float shadow = shadowFactor(N);

    // 方案C：消去树影豁免
    /*
    // 树影豁免：2m 圈内完全无影（纯棕不受干扰）；圈外 0.05m 极窄过渡，肉眼几乎不可见
    float shadeExempt = 1.0 - smoothstep(uSoilRadius, uSoilRadius + 0.05, dRoot);
    shadow = mix(shadow, 1.0, shadeExempt);
    */

    vec3 ambient = uAmbient * albedo;
    vec3 diffuse = albedo * uLightColor * ndl * shadow;
    float spec   = pow(max(dot(N, H), 0.0), uShininess) * 0.12 * shadow * ndl;
    spec *= (1.0 - soilMask);          // 土壤不反光：圈内去掉高光，避免土面出现浅灰亮斑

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
