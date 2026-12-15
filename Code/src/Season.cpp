#include "Season.h"
#include <algorithm>
#include <cmath>

SeasonLook seasonLook(int index) {
    SeasonLook l;
    switch (index % 4) {
    case 0: // 春
        l.barkTint = glm::vec3(1.0f, 0.98f, 0.94f);
        l.leafTint = glm::vec3(1.10f, 1.08f, 0.92f);
        l.groundTint = glm::vec3(1.02f, 1.05f, 0.92f);
        l.skyTint = glm::vec3(1.00f, 1.02f, 1.00f);
        l.sunColor = glm::vec3(1.00f, 0.93f, 0.80f);   // 最大分量归一：亮度交给 sunIntensity
        l.ambient = glm::vec3(0.30f, 0.33f, 0.38f);
        l.skyAmbient = glm::vec3(0.30f, 0.35f, 0.43f);
        l.groundAmbient = glm::vec3(0.30f, 0.30f, 0.25f);
        l.transmissionColor = glm::vec3(1.10f, 1.25f, 0.55f);
        l.fogColor = glm::vec3(0.78f, 0.85f, 0.92f);
        l.sunDir = glm::normalize(glm::vec3(0.56f, 0.72f, 0.40f));   // 春日柔光（约 46° 仰角）
        l.leafDensity = 0.55f;
        l.sunIntensity = 1.38f;
        break;
    case 1: // 夏
        l.barkTint = glm::vec3(1.0f);
        l.leafTint = glm::vec3(0.96f, 1.06f, 0.94f);
        l.groundTint = glm::vec3(0.96f, 1.02f, 0.92f);
        l.skyTint = glm::vec3(1.02f, 1.04f, 1.06f);
        l.sunColor = glm::vec3(1.00f, 0.95f, 0.84f);
        l.ambient = glm::vec3(0.26f, 0.29f, 0.35f);
        l.skyAmbient = glm::vec3(0.27f, 0.32f, 0.42f);
        l.groundAmbient = glm::vec3(0.28f, 0.30f, 0.24f);
        l.transmissionColor = glm::vec3(1.05f, 1.30f, 0.55f);
        l.fogColor = glm::vec3(0.74f, 0.84f, 0.94f);
        l.sunDir = glm::normalize(glm::vec3(0.46f, 0.82f, 0.34f));   // 夏日高阳（约 55° 仰角）
        l.leafDensity = 1.00f;
        l.sunIntensity = 1.52f;
        break;
    case 2: // 秋
        l.barkTint = glm::vec3(1.04f, 0.96f, 0.92f);
        l.leafTint = glm::vec3(1.05f, 0.98f, 0.92f);
        l.groundTint = glm::vec3(1.06f, 0.98f, 0.84f);
        l.skyTint = glm::vec3(1.03f, 0.99f, 0.95f);
        l.sunColor = glm::vec3(1.00f, 0.77f, 0.57f);   // 原版 (1.12,0.86,0.64)*1.40 的等价暖色
        l.ambient = glm::vec3(0.30f, 0.29f, 0.29f);
        l.skyAmbient = glm::vec3(0.28f, 0.31f, 0.38f);
        l.groundAmbient = glm::vec3(0.38f, 0.32f, 0.24f);
        l.transmissionColor = glm::vec3(1.45f, 0.85f, 0.40f);
        l.fogColor = glm::vec3(0.84f, 0.79f, 0.72f);
        l.sunDir = glm::normalize(glm::vec3(0.75f, 0.46f, 0.46f));   // 秋日低斜金阳（约 27° 仰角，拉出长影与叶背透射）
        l.leafDensity = 0.45f;
        l.sunIntensity = 1.57f;
        break;
    default: // 冬
        l.barkTint = glm::vec3(0.94f, 0.96f, 1.00f);
        l.leafTint = glm::vec3(0.92f, 0.92f, 0.96f);
        l.groundTint = glm::vec3(0.88f, 0.92f, 0.98f);
        l.skyTint = glm::vec3(0.88f, 0.92f, 1.00f);
        l.sunColor = glm::vec3(1.00f, 0.88f, 0.72f);   // 纠正原版偏冷：冬季体感应偏暖
        l.ambient = glm::vec3(0.28f, 0.30f, 0.36f);
        l.skyAmbient = glm::vec3(0.28f, 0.33f, 0.42f);
        l.groundAmbient = glm::vec3(0.35f, 0.38f, 0.41f); // 雪地反弹：冷亮灰白
        l.transmissionColor = glm::vec3(0.80f, 0.90f, 0.70f);
        l.fogColor = glm::vec3(0.82f, 0.86f, 0.93f);
        l.sunDir = glm::normalize(glm::vec3(0.70f, 0.40f, 0.59f));   // 冬日低冷暖阳（约 24° 仰角，雪面冷蓝长影）
        l.leafDensity = 0.0f;
        l.sunIntensity = 1.22f;
        break;
    }
    return l;
}

SeasonLook blendLook(const SeasonLook& a, const SeasonLook& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    SeasonLook r;
    r.barkTint     = glm::mix(a.barkTint, b.barkTint, t);
    r.leafTint     = glm::mix(a.leafTint, b.leafTint, t);
    r.groundTint   = glm::mix(a.groundTint, b.groundTint, t);
    r.skyTint      = glm::mix(a.skyTint, b.skyTint, t);
    r.sunColor     = glm::mix(a.sunColor, b.sunColor, t);
    r.ambient      = glm::mix(a.ambient, b.ambient, t);
    r.skyAmbient   = glm::mix(a.skyAmbient, b.skyAmbient, t);
    r.groundAmbient = glm::mix(a.groundAmbient, b.groundAmbient, t);
    r.transmissionColor = glm::mix(a.transmissionColor, b.transmissionColor, t);
    r.fogColor     = glm::mix(a.fogColor, b.fogColor, t);
    r.sunDir       = glm::normalize(glm::mix(a.sunDir, b.sunDir, t));
    r.leafDensity  = glm::mix(a.leafDensity, b.leafDensity, t);
    r.sunIntensity = glm::mix(a.sunIntensity, b.sunIntensity, t);
    return r;
}

DayNightState evaluateDayNight(const SeasonLook& base, float timeOfDay, float winterWeight) {
    constexpr float kPi = 3.14159265358979323846f;
    float h = std::fmod(timeOfDay, 24.0f);
    if (h < 0.0f) h += 24.0f;

    // 轨道倾角由当前季节的太阳高度角推导：保证 10:00 时与原四季太阳高度角一致
    const float sinPeak = std::clamp(base.sunDir.y / 0.8660254f, 0.32f, 0.96f);
    const float cosPeak = std::sqrt(std::max(1.0f - sinPeak * sinPeak, 0.0f));

    // phi=0 -> 6:00 东升(+X)，phi=pi/2 -> 12:00 南中(+Z)，phi=pi -> 18:00 西落(-X)
    const float phi = (h - 6.0f) * (2.0f * kPi / 24.0f);
    const glm::vec3 sunDir = glm::normalize(glm::vec3(
        std::cos(phi),
        std::sin(phi) * sinPeak,
        std::sin(phi) * cosPeak));

    // 月亮与太阳相对，夜间最高仰角约 48°，便于在夜空构图中清晰可见并投出冷蓝月影
    const float moonPhi = phi + kPi;
    const float moonMaxElev = 48.0f * (kPi / 180.0f);
    const glm::vec3 moonDir = glm::normalize(glm::vec3(
        std::cos(moonPhi),
        std::sin(moonPhi) * std::sin(moonMaxElev),
        std::sin(moonPhi) * std::cos(moonMaxElev)));

    const float sunY  = sunDir.y;
    const float moonY = moonDir.y;

    const float dayW      = glm::smoothstep(-0.04f, 0.24f, sunY);
    const float twDelta   = (sunY - 0.06f) / 0.145f;
    const float twilightW = std::exp(-twDelta * twDelta);
    const float nightW    = glm::smoothstep(0.06f, -0.14f, sunY);

    // 太阳光色：正午/上午保持季节基色，日出日落平滑过渡到浓郁金橙红
    const glm::vec3 goldenSun(1.00f, 0.46f, 0.16f);
    const float goldenMix = glm::clamp(twilightW * (1.0f - glm::smoothstep(0.16f, 0.36f, sunY)), 0.0f, 0.88f);
    const glm::vec3 sunColor = glm::mix(base.sunColor, goldenSun, goldenMix);

    // 太阳直光强度：接近地平线时平滑归零，与月光无缝衔接无阴影跳变
    const float sunVis  = glm::smoothstep(-0.02f, 0.14f, sunY);
    const float sunInt  = base.sunIntensity * (0.45f + 0.55f * dayW) * sunVis;
    const float moonVis = glm::smoothstep(0.02f, -0.10f, sunY) * glm::smoothstep(0.0f, 0.16f, moonY);
    const glm::vec3 moonLightCol(0.46f, 0.62f, 0.96f);
    const float moonInt = (0.56f + 0.12f * winterWeight) * moonVis;

    // 阴影投影方向在极低仰角时做最小高度钳位（0.15），防止正交阴影拉穿边界
    auto clampLightElev = [](const glm::vec3& d) {
        if (d.y >= 0.15f) return d;
        glm::vec2 xz(d.x, d.z);
        const float len = glm::length(xz);
        xz = (len > 1e-4f) ? (xz / len) * std::sqrt(1.0f - 0.15f * 0.15f) : glm::vec2(0.988f, 0.0f);
        return glm::normalize(glm::vec3(xz.x, 0.15f, xz.y));
    };

    DayNightState s;
    s.sunDir  = sunDir;
    s.moonDir = moonDir;
    s.dayWeight      = dayW;
    s.twilightWeight = twilightW;
    s.nightWeight    = nightW;
    s.sunDiscColor   = sunColor;
    s.sunDiscIntensity = glm::smoothstep(-0.04f, 0.06f, sunY);
    s.moonColor      = glm::vec3(0.84f, 0.90f, 1.00f);

    if (sunY >= -0.02f) {
        s.activeLightDir   = clampLightElev(sunDir);
        s.activeLightColor = sunColor * sunInt;
    } else {
        s.activeLightDir   = clampLightElev(moonDir);
        s.activeLightColor = moonLightCol * moonInt;
    }

    // 半球环境光：白昼 -> 日出日落暖紫橙 -> 深夜冷蓝靛
    const glm::vec3 twSkyAmb(0.44f, 0.27f, 0.28f);
    const glm::vec3 twGndAmb(0.32f, 0.20f, 0.14f);
    const glm::vec3 nightSkyAmb(0.075f, 0.115f, 0.22f);
    const glm::vec3 nightGndAmb = glm::mix(glm::vec3(0.045f, 0.065f, 0.105f),
                                           glm::vec3(0.11f, 0.14f, 0.20f), winterWeight);

    glm::vec3 skyA = glm::mix(nightSkyAmb, base.skyAmbient, dayW);
    glm::vec3 gndA = glm::mix(nightGndAmb, base.groundAmbient, dayW);
    skyA = glm::mix(skyA, twSkyAmb, twilightW * 0.65f);
    gndA = glm::mix(gndA, twGndAmb, twilightW * 0.55f);
    s.skyAmbient    = skyA;
    s.groundAmbient = gndA;

    // 雾色随昼夜联动：白天季节雾 -> 日出日落暖金霞雾 -> 深夜冷蓝薄雾
    const glm::vec3 twFog(0.86f, 0.55f, 0.38f);
    const glm::vec3 nightFog = glm::mix(glm::vec3(0.055f, 0.082f, 0.155f),
                                        glm::vec3(0.10f, 0.135f, 0.22f), winterWeight);
    glm::vec3 fogC = glm::mix(nightFog, base.fogColor, dayW);
    fogC = glm::mix(fogC, twFog, twilightW * 0.62f);
    s.fogColor = fogC;

    return s;
}

void SeasonCycle::update(float dt) { setPhase(phase_ + speed * dt); }

void SeasonCycle::setPhase(float phase) {
    phase_ = std::fmod(phase, 4.0f);
    if (phase_ < 0.0f) phase_ += 4.0f;
}

int SeasonCycle::indexA() const {
    const int i = (int)std::floor(phase_);
    return ((i % 4) + 4) % 4;
}
int SeasonCycle::indexB() const { return (indexA() + 1) % 4; }
float SeasonCycle::blend() const { return phase_ - std::floor(phase_); }

