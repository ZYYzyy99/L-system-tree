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
        l.sunColor = glm::vec3(1.00f, 0.96f, 0.88f);
        l.ambient = glm::vec3(0.30f, 0.33f, 0.38f);
        l.fogColor = glm::vec3(0.78f, 0.85f, 0.92f);
        l.leafDensity = 0.55f;
        l.sunIntensity = 1.35f;
        break;
    case 1: // 夏
        l.barkTint = glm::vec3(1.0f);
        l.leafTint = glm::vec3(0.96f, 1.06f, 0.94f);
        l.groundTint = glm::vec3(0.96f, 1.02f, 0.92f);
        l.skyTint = glm::vec3(1.02f, 1.04f, 1.06f);
        l.sunColor = glm::vec3(1.00f, 0.98f, 0.92f);
        l.ambient = glm::vec3(0.26f, 0.29f, 0.35f);
        l.fogColor = glm::vec3(0.74f, 0.84f, 0.94f);
        l.leafDensity = 1.00f;
        l.sunIntensity = 1.55f;
        break;
    case 2: // 秋
        l.barkTint = glm::vec3(1.04f, 0.96f, 0.92f);
        l.leafTint = glm::vec3(1.05f, 0.98f, 0.92f);
        l.groundTint = glm::vec3(1.06f, 0.98f, 0.84f);
        l.skyTint = glm::vec3(1.03f, 0.99f, 0.95f);
        l.sunColor = glm::vec3(1.12f, 0.86f, 0.64f);
        l.ambient = glm::vec3(0.30f, 0.29f, 0.29f);
        l.fogColor = glm::vec3(0.84f, 0.79f, 0.72f);
        l.leafDensity = 0.45f;
        l.sunIntensity = 1.40f;
        break;
    default: // 冬
        l.barkTint = glm::vec3(0.94f, 0.96f, 1.00f);
        l.leafTint = glm::vec3(0.92f, 0.92f, 0.96f);
        l.groundTint = glm::vec3(0.88f, 0.92f, 0.98f);
        l.skyTint = glm::vec3(0.88f, 0.92f, 1.00f);
        l.sunColor = glm::vec3(0.88f, 0.92f, 1.00f);
        l.ambient = glm::vec3(0.28f, 0.30f, 0.36f);
        l.fogColor = glm::vec3(0.82f, 0.86f, 0.93f);
        l.leafDensity = 0.0f;
        l.sunIntensity = 1.10f;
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
    r.fogColor     = glm::mix(a.fogColor, b.fogColor, t);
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

