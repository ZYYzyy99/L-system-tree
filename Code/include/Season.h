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
    glm::vec3 ambient{0.26f, 0.29f, 0.35f};          // 兼容樱花等着色器的旧环境光
    glm::vec3 skyAmbient{0.26f, 0.31f, 0.40f};       // 半球环境光：天空侧（冷蓝）
    glm::vec3 groundAmbient{0.28f, 0.30f, 0.25f};    // 半球环境光：地面反弹侧
    glm::vec3 transmissionColor{1.05f, 1.20f, 0.60f};// 叶片透射的颜色乘子（按季节偏黄绿/橙红）
    glm::vec3 fogColor{0.74f, 0.84f, 0.94f};
    glm::vec3 sunDir{0.485f, 0.776f, 0.388f};        // 随季节变化的太阳方向（已归一化）
    float leafDensity = 1.0f;
    float sunIntensity = 1.0f;
};

SeasonLook seasonLook(int index);                              // 0春 1夏 2秋 3冬
SeasonLook blendLook(const SeasonLook& a, const SeasonLook& b, float t);

// 24 小时昼夜光照状态：根据季节基色 + 当前时刻，计算太阳/月亮轨道与光照色板
struct DayNightState {
    glm::vec3 sunDir{0.5f, 0.8f, 0.4f};              // 真实太阳方向（可落到地平线以下）
    glm::vec3 moonDir{-0.5f, -0.8f, -0.4f};          // 真实月亮方向
    glm::vec3 activeLightDir{0.5f, 0.8f, 0.4f};      // 当前主光源方向（白天太阳 / 夜间月亮，带低角安全钳位）
    glm::vec3 activeLightColor{1.4f, 1.35f, 1.2f};   // 当前主光源颜色 × 强度
    glm::vec3 sunDiscColor{1.0f, 0.95f, 0.84f};      // 天空日轮颜色
    float     sunDiscIntensity = 1.0f;
    glm::vec3 moonColor{0.78f, 0.86f, 1.00f};        // 月盘颜色
    glm::vec3 skyAmbient{0.27f, 0.32f, 0.42f};
    glm::vec3 groundAmbient{0.28f, 0.30f, 0.24f};
    glm::vec3 fogColor{0.74f, 0.84f, 0.94f};
    float     dayWeight      = 1.0f;                 // 白昼权重 0~1
    float     twilightWeight = 0.0f;                 // 日出/日落黄金时刻权重 0~1
    float     nightWeight    = 0.0f;                 // 夜晚星空权重 0~1
};

DayNightState evaluateDayNight(const SeasonLook& base, float timeOfDay, float winterWeight);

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
