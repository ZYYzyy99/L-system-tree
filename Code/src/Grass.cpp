#include "Grass.h"
#include "Ground.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
constexpr float kPi        = 3.14159265f;
constexpr float kInnerRing = 0.38f;   // 树干底座（半径约 0.2m）外留出空隙
constexpr int   kMaxBlades = 22000;   // 叶片实例上限（1 次 instanced draw，轻量流畅）

void pushTuft(std::vector<float>& inst, int& total,
              float px, float pz, float tuftH, int blades, float terrainRelief,
              std::mt19937& rng, std::uniform_real_distribution<float>& u01) {
    const float centerA = u01(rng) * 2.0f * kPi;
    const float spread  = 0.70f + 1.15f * u01(rng);
    for (int k = 0; k < blades && total < kMaxBlades; ++k, ++total) {
        const float nrm = (blades > 1)
            ? ((float)k - 0.5f * (float)(blades - 1)) / (0.5f * (float)(blades - 1))
            : 0.0f;
        const float a = centerA + nrm * (0.5f * spread) + (u01(rng) - 0.5f) * 0.25f;
        const float jitterR = 0.025f * u01(rng);
        const float jx = px + std::cos(a) * jitterR;
        const float jz = pz + std::sin(a) * jitterR;
        const float h = tuftH * (1.0f - 0.34f * std::abs(nrm)) * (0.86f + 0.20f * u01(rng));
        const float w = 0.012f + 0.013f * u01(rng);
        const float s = u01(rng);

        inst.push_back(jx);
        inst.push_back(Ground::heightAt(jx, jz, terrainRelief) - 0.012f);
        inst.push_back(jz);
        inst.push_back(h);
        inst.push_back(w);
        inst.push_back(s);
        inst.push_back(a);
    }
}
} // namespace

bool Grass::build(float soilRadius, float maxHeight, int density, unsigned seed,
                  bool naturalMeadow, const std::vector<GrassAnchor>& anchors,
                  float terrainRelief) {
    count_ = 0;
    const bool hasSoilRing = (soilRadius > kInnerRing + 0.05f);
    if ((!hasSoilRing && !naturalMeadow) || density <= 0 || maxHeight <= 0.0f) return true;

    const std::vector<Vertex> verts = {
        {{-0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
        {{ 0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
        {{ 0.5f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}},
        {{-0.5f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
    };
    const std::vector<uint32_t> idx = {0, 1, 2, 0, 2, 3};

    std::mt19937 rng(seed ^ 0x51a7c3u);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);

    std::vector<float> inst;
    inst.reserve(16000u * 7u);
    int total = 0;

    // 密度缩放系数（默认 75 /m² -> 1.0）
    const float densityScale = std::clamp((float)density / 75.0f, 0.10f, 2.0f);
    const float heightScale  = std::clamp(maxHeight / 0.45f, 0.35f, 1.8f);

    // ① 可选：树根土壤圈草地（兼容用户主动拉大 Soil radius 滑块）
    if (hasSoilRing) {
        const float area = kPi * (soilRadius * soilRadius - kInnerRing * kInnerRing);
        int nTufts = std::clamp((int)std::lround((float)density * area), 2, 3200);
        for (int i = 0; i < nTufts && total < kMaxBlades; ++i) {
            const float ang = u01(rng) * (2.0f * kPi);
            const float rr  = std::sqrt(kInnerRing * kInnerRing +
                                        u01(rng) * (soilRadius * soilRadius - kInnerRing * kInnerRing));
            const float tuftH = 0.20f + (maxHeight - 0.20f) * u01(rng);
            const int blades  = 5 + (int)(u01(rng) * 4.0f);
            pushTuft(inst, total, std::cos(ang) * rr, std::sin(ang) * rr, tuftH, blades, terrainRelief, rng, u01);
        }
    }

    // ② 自然丛生草簇：打破“塑料平面 + 野花插针感”，无圆形硬边界
    if (naturalMeadow) {
        // 2a. 树根周围缝隙的矮草簇（有机不规则簇生，不遮挡板根骨架）
        if (!hasSoilRing) {
            const int rootClusters = (int)std::lround(16.0f * densityScale);
            for (int c = 0; c < rootClusters && total < kMaxBlades; ++c) {
                const float baseA = u01(rng) * 2.0f * kPi;
                const float baseR = 0.55f + 1.45f * std::pow(u01(rng), 0.75f);
                const float cx = std::cos(baseA) * baseR;
                const float cz = std::sin(baseA) * baseR;
                const int tufts = 5 + (int)(u01(rng) * 5.0f);
                for (int t = 0; t < tufts && total < kMaxBlades; ++t) {
                    const float a = u01(rng) * 2.0f * kPi;
                    const float off = std::sqrt(u01(rng)) * 0.42f;
                    const float px = cx + std::cos(a) * off;
                    const float pz = cz + std::sin(a) * off;
                    if (px * px + pz * pz < 0.42f * 0.42f) continue;
                    const float h = (0.11f + 0.15f * u01(rng)) * heightScale;
                    const int blades = 6 + (int)(u01(rng) * 4.0f);
                    pushTuft(inst, total, px, pz, h, blades, terrainRelief, rng, u01);
                }
            }
        }

        // 2b. 岩石脚下、灌木基部与野花丛伴生草簇（让点缀真正“长在草里”）
        for (const auto& anchor : anchors) {
            if (total >= kMaxBlades) break;
            if (anchor.kind == 0) {
                // 岩石边缘：3~6 簇贴石脚生长，高矮错落
                const int tufts = std::max(1, (int)std::lround((3.0f + 3.0f * u01(rng)) * densityScale));
                for (int t = 0; t < tufts && total < kMaxBlades; ++t) {
                    const float a = u01(rng) * 2.0f * kPi;
                    const float r = anchor.radius + 0.02f + 0.22f * u01(rng);
                    const float h = (0.13f + 0.17f * u01(rng)) * heightScale;
                    const int blades = 6 + (int)(u01(rng) * 4.0f);
                    pushTuft(inst, total, anchor.pos.x + std::cos(a) * r,
                             anchor.pos.y + std::sin(a) * r, h, blades, terrainRelief, rng, u01);
                }
            } else if (anchor.kind == 1) {
                // 灌木裙边：5~8 簇遮住灌木根部硬接缝
                const int tufts = std::max(2, (int)std::lround((5.0f + 3.0f * u01(rng)) * densityScale));
                for (int t = 0; t < tufts && total < kMaxBlades; ++t) {
                    const float a = u01(rng) * 2.0f * kPi;
                    const float r = anchor.radius * (0.65f + 0.55f * u01(rng));
                    const float h = (0.15f + 0.18f * u01(rng)) * heightScale;
                    const int blades = 6 + (int)(u01(rng) * 4.0f);
                    pushTuft(inst, total, anchor.pos.x + std::cos(a) * r,
                             anchor.pos.y + std::sin(a) * r, h, blades, terrainRelief, rng, u01);
                }
            } else {
                // 野花基部：约 65% 的野花伴生 1~2 簇细草，消除细茎孤立感
                if (u01(rng) > 0.65f * std::min(densityScale, 1.35f)) continue;
                const int tufts = (u01(rng) < 0.45f) ? 2 : 1;
                for (int t = 0; t < tufts && total < kMaxBlades; ++t) {
                    const float a = u01(rng) * 2.0f * kPi;
                    const float r = 0.02f + 0.11f * u01(rng);
                    const float h = (0.10f + 0.14f * u01(rng)) * heightScale;
                    const int blades = 5 + (int)(u01(rng) * 4.0f);
                    pushTuft(inst, total, anchor.pos.x + std::cos(a) * r,
                             anchor.pos.y + std::sin(a) * r, h, blades, terrainRelief, rng, u01);
                }
            }
        }

        // 2c. 中近景零星草地斑块（按距离自然稀疏，无明显外圈）
        const int meadowPatches = (int)std::lround(46.0f * densityScale);
        for (int p = 0; p < meadowPatches && total < kMaxBlades; ++p) {
            const float pa = u01(rng) * 2.0f * kPi;
            const float pr = 1.4f + 11.0f * std::pow(u01(rng), 0.78f);
            const float cx = std::cos(pa) * pr;
            const float cz = std::sin(pa) * pr;
            const float distFade = 1.0f - std::clamp((pr - 6.5f) / 7.0f, 0.0f, 0.55f);
            const int tufts = std::max(3, (int)std::lround((7.0f + 7.0f * u01(rng)) * distFade));
            for (int t = 0; t < tufts && total < kMaxBlades; ++t) {
                const float a = u01(rng) * 2.0f * kPi;
                const float off = std::sqrt(u01(rng)) * (0.42f + 0.72f * u01(rng));
                const float px = cx + std::cos(a) * off;
                const float pz = cz + std::sin(a) * off;
                if (hasSoilRing && px * px + pz * pz < soilRadius * soilRadius) continue;
                const float h = (0.10f + 0.14f * u01(rng)) * heightScale * (0.85f + 0.25f * distFade);
                const int blades = 6 + (int)(u01(rng) * 3.0f);
                pushTuft(inst, total, px, pz, h, blades, terrainRelief, rng, u01);
            }
        }
    }

    const int n = (int)(inst.size() / 7u);
    mesh_.upload(verts, idx);
    mesh_.uploadInstances(inst, {{3, 3}, {4, 4}}, n);
    count_ = n;
    return true;
}
