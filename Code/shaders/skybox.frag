#version 330 core
in vec3 vDir;
out vec4 FragColor;

uniform samplerCube uSky;      // 保留兼容绑定；天空、云层、日月、星空全在片元实时计算
uniform vec3  uTint;
uniform float uExposure;       // 天空单独曝光（不叠加 ACES，避免蓝天发灰）
uniform vec3  uSunDir;         // 真实太阳方向（可落至地平线以下）
uniform vec3  uSunColor;       // 太阳颜色（白天暖白 / 日出日落金橙）
uniform float uSunSize;        // 日轮角半径（度）
uniform float uSunIntensity;
uniform vec3  uMoonDir;        // 真实月亮方向
uniform vec3  uMoonColor;      // 月盘与月晕冷银蓝
uniform float uDayWeight;      // 白昼权重 0~1
uniform float uTwilightWeight; // 日出/日落黄金时刻权重 0~1
uniform float uNightWeight;    // 夜晚权重 0~1
uniform float uTime;           // 实时云层缓动 & 星空闪烁时钟
uniform vec3  uWindDir;        // 风向驱动云层漂移
uniform float uRainAmount;     // 降雨阴云覆盖度 0~1

// ---- 可选层：大气/体积雾 ----
uniform vec3 uCameraPos;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform sampler2DShadow uShadowMap;
uniform int uShadowEnabled;
#include "fog.glsl"

// ---- 实时程序化平面云穹：无 256px cubemap 模糊、无天顶极点拉伸 ----
float cloudHash(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}

float cloudNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = cloudHash(i);
    float b = cloudHash(i + vec2(1.0, 0.0));
    float c = cloudHash(i + vec2(0.0, 1.0));
    float d = cloudHash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

const mat2 kRot = mat2(0.80, -0.60, 0.60, 0.80);

float cloudFbm(vec2 p) {
    float v = 0.0;
    float a = 0.50;
    for (int i = 0; i < 5; ++i) {
        v += a * cloudNoise(p);
        p = kRot * p * 2.04 + vec2(1.7, 9.2);
        a *= 0.50;
    }
    return v;
}

float cloudDensity(vec2 uv) {
    vec2 warp = vec2(cloudNoise(uv * 0.65 + vec2(3.1, 1.7)),
                     cloudNoise(uv * 0.65 + vec2(8.3, 4.9))) - 0.5;
    float base = cloudFbm(uv * 0.82 + warp * 0.48);
    float puffs = cloudFbm(uv * 2.35 - warp * 0.65);
    float d = base * 0.78 + puffs * 0.22;
    return smoothstep(0.49, 0.68, d);
}

// ---- 3D 球面晶格星空：无接缝、无极点拉伸、带独立闪烁与恒星色温 ----
vec3 hash33(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}

vec3 starLayer(vec3 dir, float scale, float densityCut, float sizeScale) {
    vec3 p = dir * scale;
    vec3 cell = floor(p);
    vec3 f = fract(p);
    vec3 rnd = hash33(cell);
    if (rnd.x < densityCut) return vec3(0.0);

    vec3 starPos = 0.20 + 0.60 * rnd;
    float d = length(f - starPos);
    float radius = mix(0.085, 0.175, fract(rnd.y * 19.7)) * sizeScale;
    float core = exp(- (d * d) / max(radius * radius * 0.34, 1e-5));
    float twinkle = 0.72 + 0.28 * sin(uTime * (1.8 + 4.5 * rnd.z) + rnd.y * 62.83);

    // 真实恒星色温：蓝白 / 纯白 / 淡暖黄
    vec3 tint = rnd.z < 0.35 ? vec3(0.76, 0.88, 1.00)
              : rnd.z < 0.78 ? vec3(0.98, 0.98, 1.00)
                             : vec3(1.00, 0.88, 0.70);
    float lum = mix(0.65, 1.85, pow(fract(rnd.x * 43.1), 1.6));
    return tint * core * twinkle * lum;
}

void main() {
    vec3 dir = normalize(vDir);
    float h = dir.y;
    float ca = clamp(dot(dir, uSunDir), 0.0, 1.0);
    float moonCa = clamp(dot(dir, uMoonDir), 0.0, 1.0);

    // ① 昼夜解析式大气渐变：白昼晴蓝 <-> 日出日落霞红金 <-> 深夜靛黑
    vec3 dayZenith   = vec3(0.11, 0.29, 0.64) * uTint;
    vec3 dayHorizon  = vec3(0.84, 0.89, 0.94) * uTint;
    vec3 twZenith    = vec3(0.11, 0.14, 0.34);
    vec3 twHorizon   = vec3(0.96, 0.45, 0.22);
    vec3 ngZenith    = vec3(0.010, 0.018, 0.048);
    vec3 ngHorizon   = vec3(0.042, 0.068, 0.125);

    vec3 zenith  = mix(ngZenith, dayZenith, uDayWeight);
    vec3 horizon = mix(ngHorizon, dayHorizon, uDayWeight);
    zenith  = mix(zenith, twZenith, uTwilightWeight * 0.72);
    horizon = mix(horizon, twHorizon, uTwilightWeight * 0.82);
    vec3 below = mix(vec3(0.02, 0.03, 0.05), vec3(0.28, 0.34, 0.28) * uTint, uDayWeight);

    vec3 skyColor;
    if (h >= 0.0) {
        float t = pow(clamp(h, 0.0, 1.0), 0.52);
        skyColor = mix(horizon, zenith, t);
        // 降雨阴天：压低蓝天饱和度并转为冷灰阴云天幕
        vec3 rainSky = mix(vec3(0.32, 0.36, 0.42), vec3(0.16, 0.20, 0.26), t) * mix(0.18, 1.0, uDayWeight);
        skyColor = mix(skyColor, rainSky, uRainAmount * 0.78);

        // 地平线散射薄雾 + 太阳侧低空晚霞/朝霞暖晕
        float horizHaze = pow(clamp(1.0 - h * 2.8, 0.0, 1.0), 1.6);
        float sunHoriz  = pow(ca, 2.5) * (1.0 - smoothstep(0.0, 0.62, h));
        skyColor = mix(skyColor, vec3(0.97, 0.97, 0.98), horizHaze * 0.24 * uDayWeight);
        vec3 warmGlow = mix(uSunColor * 0.96, vec3(1.00, 0.42, 0.16), uTwilightWeight);
        skyColor += warmGlow * sunHoriz * (0.22 * uDayWeight + 0.58 * uTwilightWeight);

        // 夜间月亮附近的柔和冷蓝大气晕
        if (uMoonDir.y > -0.05 && uNightWeight > 0.02) {
            skyColor += uMoonColor * pow(moonCa, 8.0) * 0.10 * uNightWeight;
        }
    } else {
        float t = pow(clamp(-h, 0.0, 1.0), 0.70);
        skyColor = mix(horizon, below, t);
    }

    // ② 夜晚星空 + 淡银河（放在云层之前，云层自然遮挡星辰）
    float cloud = 0.0;
    vec3 color = skyColor;
    if (h > 0.01) {
        vec2 windDrift = uWindDir.xz * (uTime * 0.015);
        vec2 cloudUV = dir.xz / (h + 0.24) * 1.75 - windDrift;
        float horizonFade = smoothstep(0.02, 0.20, h);
        cloud = cloudDensity(cloudUV) * horizonFade * mix(0.58, 1.0, uDayWeight + 0.45 * uTwilightWeight);
        // 降雨时云层增厚聚拢成成片阴雨云
        if (uRainAmount > 0.01) {
            float overcast = smoothstep(0.18, 0.72, cloud + 0.42 * horizonFade);
            cloud = mix(cloud, overcast, uRainAmount * 0.85);
        }

        if (uNightWeight > 0.03) {
            float starVis = uNightWeight * smoothstep(0.03, 0.22, h) * (1.0 - cloud * 0.88);
            // 月亮强光附近略微压暗微弱星星，更符合人眼夜空观感
            starVis *= 1.0 - 0.60 * pow(moonCa, 36.0) * smoothstep(-0.05, 0.15, uMoonDir.y);
            if (starVis > 0.002) {
                vec3 stars = starLayer(dir, 115.0, 0.942, 1.15)
                           + starLayer(dir, 220.0, 0.925, 0.95) * 0.75;
                // 淡淡的斜向银河微光带
                vec3 mwAxis = normalize(vec3(0.55, 0.35, -0.75));
                float mwBand = exp(-abs(dot(dir, mwAxis)) * 4.8);
                float mwDust = cloudFbm(dir.xz / (h + 0.45) * 2.2 + vec2(4.1, 2.3));
                vec3 milkyWay = vec3(0.08, 0.11, 0.18) * mwBand * smoothstep(0.32, 0.76, mwDust);
                color += (stars + milkyWay) * starVis;
            }
        }

        // ③ 实时平面积云：白昼亮白 / 日出日落火烧云 / 夜晚银边冷云
        if (cloud > 0.002) {
            vec3 keyDir = (uDayWeight + uTwilightWeight * 0.5 > 0.15) ? uSunDir : uMoonDir;
            vec2 litStep = keyDir.xz / max(abs(keyDir.y) + 0.35, 0.45) * 0.16;
            float cloudLit = cloudDensity(cloudUV + litStep);
            float selfShadow = clamp(0.86 - (cloudLit - cloud * 0.55) * 1.20, 0.44, 1.0);

            vec3 dayDark    = vec3(0.66, 0.72, 0.83) * uTint;
            vec3 dayBright  = mix(vec3(0.98, 0.985, 1.0), uSunColor * 1.06, 0.24 + 0.42 * pow(ca, 4.0));
            vec3 twDark     = vec3(0.32, 0.22, 0.32);
            vec3 twBright   = vec3(1.00, 0.56, 0.30);
            vec3 ngDark     = vec3(0.025, 0.038, 0.075);
            vec3 ngBright   = vec3(0.11, 0.15, 0.24);

            vec3 cDark   = mix(ngDark, dayDark, uDayWeight);
            vec3 cBright = mix(ngBright, dayBright, uDayWeight);
            cDark   = mix(cDark, twDark, uTwilightWeight * 0.78);
            cBright = mix(cBright, twBright, uTwilightWeight * 0.88);

            vec3 cloudColor = mix(cDark, cBright, selfShadow);
            if (uRainAmount > 0.01) {
                vec3 rainCloud = mix(vec3(0.24, 0.28, 0.34), vec3(0.46, 0.50, 0.56), selfShadow) * mix(0.20, 1.0, uDayWeight);
                cloudColor = mix(cloudColor, rainCloud, uRainAmount * 0.82);
            }

            // 太阳 Mie 银边 / 火烧云亮边
            float thinEdge = 1.0 - smoothstep(0.30, 0.88, cloud);
            float sunMie = (pow(ca, 8.0) * 0.55 + pow(ca, 48.0) * 0.85) * uSunIntensity;
            cloudColor += uSunColor * sunMie * (0.28 + 0.72 * thinEdge) * (0.65 + 0.45 * uTwilightWeight);

            // 夜间月亮银边
            if (uMoonDir.y > -0.05 && uNightWeight > 0.05) {
                float moonRim = pow(moonCa, 14.0) * 0.45 + pow(moonCa, 64.0) * 0.75;
                cloudColor += uMoonColor * moonRim * (0.35 + 0.65 * thinEdge) * 0.55 * uNightWeight;
            }

            color = mix(color, cloudColor, clamp(cloud * 0.94, 0.0, 0.96));
        }
    }

    // 天空曝光 + gamma；白昼轻微抬蓝，夜晚保持通透深邃
    float skyExp = mix(1.05, uExposure, uDayWeight);
    color = pow(clamp(color * skyExp, 0.0, 1.0), vec3(1.0 / 2.2));
    color = clamp(color * vec3(1.0, 1.0, mix(1.02, 1.04, uDayWeight)), 0.0, 1.0);

    float cloudTransmit = (1.0 - cloud * 0.70) * (1.0 - uRainAmount * 0.75);

    // ④ 太阳核心与多层柔光晕（接近地平线自然隐去）
    if (ca > 0.72 && uSunIntensity > 0.001 && h > -0.04) {
        float horizonClip = smoothstep(-0.02, 0.02, h);
        float cosOuter = cos(radians(uSunSize * 1.25));
        float cosInner = cos(radians(uSunSize * 0.55));
        float core = smoothstep(cosOuter, cosInner, ca) * horizonClip;

        float c2 = ca * ca;
        float c4 = c2 * c2;
        float c8 = c4 * c4;
        float c16 = c8 * c8;
        float c32 = c16 * c16;
        float c64 = c32 * c32;
        float c128 = c64 * c64;
        float c24 = c16 * c8;
        float c256 = c128 * c128;

        float glow = clamp(c256 * 0.72 * cloudTransmit + c24 * 0.18, 0.0, 1.0) * uSunIntensity * horizonClip;
        color = mix(color, mix(uSunColor, vec3(1.0, 0.95, 0.85), 0.30), glow * 0.58);

        vec3 disk = mix(uSunColor, vec3(1.0, 0.99, 0.96), 0.75 * uDayWeight + 0.20);
        color += disk * core * 0.95 * uSunIntensity * cloudTransmit;
    }

    // ⑤ 月亮盘面（含月海暗斑纹理）与冷银月晕
    if (moonCa > 0.80 && uMoonDir.y > -0.05 && uNightWeight > 0.02 && h > -0.03) {
        float horizonClip = smoothstep(-0.02, 0.03, h);
        float moonVis = uNightWeight * smoothstep(-0.04, 0.08, uMoonDir.y) * horizonClip;
        float moonAngDeg = 1.45;
        float cosOuter = cos(radians(moonAngDeg * 1.12));
        float cosInner = cos(radians(moonAngDeg * 0.90));
        float moonDisk = smoothstep(cosOuter, cosInner, moonCa);

        // 月晕：柔和冷银蓝大气光环
        float halo = (pow(moonCa, 42.0) * 0.34 + pow(moonCa, 260.0) * 0.62) * (0.45 + 0.55 * cloudTransmit) * moonVis;
        color += uMoonColor * halo * 0.78;

        if (moonDisk > 0.001) {
            // 构造月面局部坐标系，绘制柔和月海暗斑
            vec3 refUp = abs(uMoonDir.y) < 0.95 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
            vec3 mRight = normalize(cross(refUp, uMoonDir));
            vec3 mUp = cross(uMoonDir, mRight);
            vec2 mUV = vec2(dot(dir, mRight), dot(dir, mUp)) / radians(moonAngDeg);
            float r2 = clamp(dot(mUV, mUV), 0.0, 1.0);
            float limb = sqrt(max(1.0 - r2 * 0.55, 0.0));
            float maria = cloudFbm(mUV * 2.4 + vec2(2.7, 5.1));
            float craterShade = mix(0.66, 1.06, smoothstep(0.32, 0.72, maria));
            vec3 moonFace = mix(uMoonColor, vec3(0.98, 0.98, 0.95), 0.58) * craterShade * limb;
            color = mix(color, moonFace, moonDisk * (0.35 + 0.65 * cloudTransmit) * moonVis);
        }
    }

    color = clamp(color, 0.0, 1.0);

    // 可选大气层：放在日月之后，雾关闭时为恒等变换
    color = atmosphere(color, uCameraPos + dir * 180.0);
    FragColor = vec4(color, 1.0);
}
