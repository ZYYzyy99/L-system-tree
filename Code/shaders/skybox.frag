#version 330 core
in vec3 vDir;
out vec4 FragColor;

uniform samplerCube uSky;      // 保留兼容绑定；天空与云层改为实时程序化解析计算
uniform vec3  uTint;
uniform float uExposure;       // 天空单独曝光（不叠加 ACES，避免蓝天发灰）
uniform vec3  uSunDir;         // 季节太阳方向（已归一化）
uniform vec3  uSunColor;       // 季节太阳色（已归一化）
uniform float uSunSize;        // 日轮角半径（度）
uniform float uSunIntensity;
uniform float uTime;           // 实时云层缓动时钟
uniform vec3  uWindDir;        // 风向驱动云层漂移

// ---- 可选层：大气/体积雾 ----
uniform vec3 uCameraPos;
uniform vec3 uLightDir;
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
    // 域扭曲 + 多频细碎积云边缘，形成立体清晰的蓬松云团
    vec2 warp = vec2(cloudNoise(uv * 0.65 + vec2(3.1, 1.7)),
                     cloudNoise(uv * 0.65 + vec2(8.3, 4.9))) - 0.5;
    float base = cloudFbm(uv * 0.82 + warp * 0.48);
    float puffs = cloudFbm(uv * 2.35 - warp * 0.65);
    float d = base * 0.78 + puffs * 0.22;
    return smoothstep(0.49, 0.68, d);
}

void main() {
    vec3 dir = normalize(vDir);
    float h = dir.y;
    float ca = clamp(dot(dir, uSunDir), 0.0, 1.0);

    // ① 解析式瑞利大气渐变：天顶深蓝 -> 地平线通透薄雾，无 8bit 贴图色带
    vec3 zenith  = vec3(0.11, 0.29, 0.64);
    vec3 horizon = vec3(0.84, 0.89, 0.94);
    vec3 below   = vec3(0.28, 0.34, 0.28);

    vec3 skyColor;
    if (h >= 0.0) {
        float t = pow(clamp(h, 0.0, 1.0), 0.52);
        skyColor = mix(horizon, zenith, t);
        // 地平线散射薄雾 + 朝向太阳一侧的低空暖晕（秋冬低仰角尤为自然）
        float horizHaze = pow(clamp(1.0 - h * 2.8, 0.0, 1.0), 1.6);
        float sunHoriz  = pow(ca, 3.0) * (1.0 - smoothstep(0.0, 0.55, h));
        skyColor = mix(skyColor, vec3(0.97, 0.97, 0.98), horizHaze * 0.28);
        skyColor = mix(skyColor, uSunColor * 0.96, sunHoriz * 0.24);
    } else {
        float t = pow(clamp(-h, 0.0, 1.0), 0.70);
        skyColor = mix(horizon, below, t);
    }
    skyColor *= uTint;

    // ② 实时平面云穹 + 1 步太阳方向自阴影 + Mie 银边前向散射（不再对日轮抠圆形空洞）
    float cloud = 0.0;
    vec3 color = skyColor;
    if (h > 0.015) {
        vec2 windDrift = uWindDir.xz * (uTime * 0.015);
        vec2 cloudUV = dir.xz / (h + 0.24) * 1.75 - windDrift;
        float horizonFade = smoothstep(0.02, 0.20, h);
        cloud = cloudDensity(cloudUV) * horizonFade;

        if (cloud > 0.002) {
            // 沿太阳水平方向偏置 1 次采样：区分云朵亮白受光顶面与冷灰背光底面
            vec2 sunStep = uSunDir.xz / max(uSunDir.y + 0.35, 0.45) * 0.16;
            float cloudLit = cloudDensity(cloudUV + sunStep);
            float selfShadow = clamp(0.86 - (cloudLit - cloud * 0.55) * 1.20, 0.46, 1.0);

            // Mie 前向散射银边：云经过太阳附近时边缘泛暖金银边，而非被硬挖成灰洞
            float mie = pow(ca, 8.0) * 0.55 + pow(ca, 48.0) * 0.85;
            float thinEdge = (1.0 - smoothstep(0.30, 0.88, cloud));

            vec3 cloudDark   = vec3(0.66, 0.72, 0.83) * uTint;
            vec3 cloudBright = mix(vec3(0.98, 0.985, 1.0), uSunColor * 1.06, 0.24 + 0.42 * pow(ca, 4.0));
            vec3 cloudColor  = mix(cloudDark, cloudBright, selfShadow);
            cloudColor += uSunColor * mie * (0.28 + 0.72 * thinEdge) * 0.70;

            color = mix(skyColor, cloudColor, clamp(cloud * 0.94, 0.0, 0.96));
        }
    }

    // 天空曝光 + gamma；末尾轻微抬蓝保持晴空通透感
    color = pow(clamp(color * uExposure, 0.0, 1.0), vec3(1.0 / 2.2));
    color = clamp(color * vec3(1.0, 1.0, 1.04), 0.0, 1.0);

    // ③ 太阳核心与多层柔光晕：受云厚自然遮挡透射（薄云透光、厚云柔化），无灰环伪影
    if (ca > 0.75) {
        float cosOuter = cos(radians(uSunSize * 1.25));
        float cosInner = cos(radians(uSunSize * 0.55));
        float core = smoothstep(cosOuter, cosInner, ca);

        float c2 = ca * ca;
        float c4 = c2 * c2;
        float c8 = c4 * c4;
        float c16 = c8 * c8;
        float c32 = c16 * c16;
        float c64 = c32 * c32;
        float c128 = c64 * c64;
        float c24 = c16 * c8;
        float c256 = c128 * c128;

        float cloudTransmit = 1.0 - cloud * 0.68;
        float glow = clamp(c256 * 0.70 * cloudTransmit + c24 * 0.16, 0.0, 1.0);
        color = mix(color, mix(uSunColor, vec3(1.0, 0.97, 0.90), 0.35), glow * 0.55);

        vec3 disk = mix(uSunColor, vec3(1.0, 0.99, 0.96), 0.80);
        color += disk * core * 0.95 * uSunIntensity * cloudTransmit;
    }
    color = clamp(color, 0.0, 1.0);

    // 可选大气层：放在日轮之后，雾关闭时为恒等变换
    color = atmosphere(color, uCameraPos + dir * 180.0);
    FragColor = vec4(color, 1.0);
}
