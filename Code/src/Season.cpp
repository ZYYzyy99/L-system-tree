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

