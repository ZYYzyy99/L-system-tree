#include "Grass.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
constexpr float kPi        = 3.14159265f;
constexpr float kInnerRing = 0.38f;   // 树干底座（半径约 0.2m）外再留一圈空隙
} // namespace

bool Grass::build(float soilRadius, float maxHeight, int density, unsigned seed) {
    count_ = 0;
    if (soilRadius <= kInnerRing + 0.05f || density <= 0 || maxHeight <= 0.0f) return true;

    // 环形区面积 → 实例数（密度 = 株/m²）
    const float area = kPi * (soilRadius * soilRadius - kInnerRing * kInnerRing);
    int n = (int)std::lround((float)density * area);
    n = std::max(8, std::min(n, 4096));

    // 单叶四边形：底宽 1 高 1，法线 +Z（与叶子同布局）；收窄/弯垂在顶点着色器完成
    const std::vector<Vertex> verts = {
        {{-0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
        {{ 0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
        {{ 0.5f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}},
        {{-0.5f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
    };
    const std::vector<uint32_t> idx = {0, 1, 2, 0, 2, 3};

    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);

    std::vector<float> inst;
    inst.reserve((size_t)n * 7);
    for (int i = 0; i < n; ++i) {
        // 圆环内面积加权均匀分布
        const float ang = u01(rng) * (2.0f * kPi);
        const float rr  = std::sqrt(kInnerRing * kInnerRing +
                                    u01(rng) * (soilRadius * soilRadius - kInnerRing * kInnerRing));
        // 高度随机：[0.20, maxHeight]（默认 maxHeight=0.45：不矮也不太高）
        const float h    = 0.20f + (maxHeight - 0.20f) * u01(rng);
        const float w    = 0.028f + 0.02f * u01(rng);   // 叶底宽
        const float s    = u01(rng);                    // 颜色/弯向/风相位随机种子
        const float lean = 0.15f + 0.35f * u01(rng);    // 下垂量

        inst.push_back(std::cos(ang) * rr);
        inst.push_back(0.002f);                          // 稍微抬离地面防闪面
        inst.push_back(std::sin(ang) * rr);
        inst.push_back(h);
        inst.push_back(w);
        inst.push_back(s);
        inst.push_back(lean);
    }

    mesh_.upload(verts, idx);
    mesh_.uploadInstances(inst, {{3, 3}, {4, 4}}, n);
    count_ = n;
    return true;
}
