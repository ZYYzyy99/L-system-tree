#version 330 core
in vec3 vDir;
out vec4 FragColor;

uniform samplerCube uSky;
uniform vec3 uTint;
uniform float uExposure;       // 天空单独曝光（不叠加 ACES，避免蓝天发灰）
uniform vec3 uSunDir;          // 固定太阳方向（已归一化）
uniform vec3 uSunColor;        // 季节太阳色（已归一化）
uniform float uSunSize;        // 日轮角半径（度）
uniform float uSunIntensity;

// ---- 可选层：大气/体积雾 ----
// 雾是独立开关（F 键 / Atmosphere 面板）。关闭时 atmosphere() 在
// uFogDensity<=0 处直接返回入参，天空与日轮等价于下面这套主体实现。
uniform vec3 uCameraPos;
uniform vec3 uLightDir;
uniform sampler2D uShadowMap;
uniform int uShadowEnabled;
#include "fog.glsl"

void main() {
    vec3 dir = normalize(vDir);
    vec4 sky = texture(uSky, dir);
    vec3 skyColor = sky.rgb * uTint;   // ProcTex RGB 只存天空渐变
    float cloud = sky.a;               // A = 云量
    // cubemap 是 8bit，云边缘的低 alpha 经过过滤后偏淡；这里提一次对比，
    // 让云重新有体积感，同时保留柔边。
    cloud = smoothstep(0.06, 0.55, cloud);

    // 日轮相关计算只在太阳附近做：背对太阳的视角（如 shade-wide）整屏跳过，
    // 避免每个像素都做日轮/光晕的幂运算。
    float ca = clamp(dot(dir, uSunDir), 0.0, 1.0);
    float core = 0.0;
    if (ca > 0.80) {
        float cosOuter = cos(radians(uSunSize * 1.15));
        float cosInner = cos(radians(uSunSize * 0.55));
        core = smoothstep(cosOuter, cosInner, ca);

        // 太阳把正下方云烧穿：否则白云上的白盘完全看不见。
        // 4° 内逐渐露天空、0.5° 内基本无云；边缘仍保留薄云，过渡不突兀。
        float burn = smoothstep(cos(radians(4.0)), cos(radians(0.5)), ca);
        cloud *= 1.0 - 0.95 * burn;
    }

    // 云颜色在 shader 里合成：背光冷灰、朝向太阳的一侧带暖边，不整体染橙。
    float c2 = ca * ca;
    float c4 = c2 * c2;
    float sunRim = c2 * c4;   // ca^6
    vec3 cloudCool = vec3(0.90, 0.92, 0.96);
    vec3 cloudWarm = uSunColor * (0.85 + 0.35 * sunRim);
    vec3 cloudColor = mix(cloudCool, cloudWarm, 0.30 + 0.50 * sunRim);
    cloudColor *= 0.85 + 0.25 * cloud;   // 云边缘略暗，保留体积感
    vec3 color = mix(skyColor, cloudColor, clamp(cloud, 0.0, 1.0));

    // 天空曝光 + gamma；末尾轻微抬蓝，让蓝天更通透
    color = pow(clamp(color * uExposure, 0.0, 1.0), vec3(1.0 / 2.2));
    color = clamp(color * vec3(1.0, 1.0, 1.06), 0.0, 1.0);

    if (ca > 0.80) {
        // 日轮在显示空间叠加：无 HDR 时也能保留核心层次，不把整块天压成死白。
        // 光晕用太阳色做柔和 mix；蓝天上叠加强橙色会发粉/发灰，保持低强度更耐看。
        float c8  = c4 * c4;
        float c16 = c8 * c8;
        float c32 = c16 * c16;
        float c64 = c32 * c32;
        float c128 = c64 * c64;
        float c24 = c16 * c8;      // ca^24：大范围柔光
        float c256 = c128 * c128;  // ca^256：紧光晕
        float glow = clamp(c256 * 0.65 + c24 * 0.12, 0.0, 1.0);
        color = mix(color, uSunColor, glow * 0.50);

        vec3 disk = mix(uSunColor, vec3(1.0, 0.985, 0.96), 0.78);
        color += disk * core * 0.95 * uSunIntensity;
        color = mix(color, uSunColor, core * 0.12);   // 核心边缘带一点暖色，避免纯白硬边
    }
    color = clamp(color, 0.0, 1.0);

    // 可选大气层：放在日轮之后，雾开着时日轮被雾"蒙"住而不是被抹掉；
    // 雾关闭时这里是恒等变换，天空与日轮完全回到主体版本。
    color = atmosphere(color, uCameraPos + dir * 180.0);
    FragColor = vec4(color, 1.0);
}
