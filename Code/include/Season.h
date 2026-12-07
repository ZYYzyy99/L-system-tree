#pragma once
#include <glm/glm.hpp>

// ---------------------------------------------------------------------------
//  四季：色板 + 时间轴
// ---------------------------------------------------------------------------
struct SeasonLook {
    glm::vec3 barkTint{1.0f};
    glm::vec3 leafTint{1.0f};
    glm::vec3 groundTint{1.0f};
    glm::vec3 skyTint{1.0f};
    glm::vec3 sunColor{1.0f};
    glm::vec3 ambient{0.26f, 0.29f, 0.35f};
    glm::vec3 fogColor{0.74f, 0.84f, 0.94f};
    float leafDensity = 1.0f;
    float sunIntensity = 1.0f;
};

SeasonLook seasonLook(int index);                              // 0春 1夏 2秋 3冬
SeasonLook blendLook(const SeasonLook& a, const SeasonLook& b, float t);

class SeasonCycle {
public:
    void update(float dt);
    void setPhase(float phase);

    int   indexA() const;
    int   indexB() const;
    float blend() const;
    float phase() const { return phase_; }

    float speed = 0.06f;      // 每秒推进多少季（0.06 ≈ 16 秒一季）

private:
    float phase_ = 1.0f;      // 从夏天开始
};
