#include "Grass.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
constexpr float kPi        = 3.14159265f;
constexpr float kInnerRing = 0.38f;   // 树干底座（半径约 0.2m）外再留一圈空隙
constexpr int   kMaxBlades = 20000;   // 叶片实例上限（防过密拖垮 draw）
} // namespace

bool Grass::build(float soilRadius, float maxHeight, int density, unsigned seed) {
    count_ = 0;
    if (soilRadius <= kInnerRing + 0.05f || density <= 0 || maxHeight <= 0.0f) return true;

    // 环形区面积 → 草丛数（密度 = 丛/m²）
    const float area = kPi * (soilRadius * soilRadius - kInnerRing * kInnerRing);
    int nTufts = (int)std::lround((float)density * area);
    nTufts = std::max(2, std::min(nTufts, 4096));

    // 单叶四边形：底宽 1 高 1，法线 +Z；收窄/弯垂/朝向在顶点着色器完成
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
    inst.reserve((size_t)nTufts * 8 * 7);

    std::vector<glm::vec3> tufts;   // x,z = 丛心；y = 丛高（用于草影斑大小）
    tufts.reserve((size_t)nTufts);

    int total = 0;
    for (int i = 0; i < nTufts && total < kMaxBlades; ++i) {
        // 草丛位置：圆环内面积加权均匀分布
        const float ang = u01(rng) * (2.0f * kPi);
        const float rr  = std::sqrt(kInnerRing * kInnerRing +
                                    u01(rng) * (soilRadius * soilRadius - kInnerRing * kInnerRing));
        const float px  = std::cos(ang) * rr;
        const float pz  = std::sin(ang) * rr;
        // 每丛基准高度随机：[0.20, maxHeight]（默认上限 0.45）
        const float tuftH   = 0.20f + (maxHeight - 0.20f) * u01(rng);
        tufts.emplace_back(px, tuftH, pz);
        // 每丛 5~8 片叶：围绕丛心扇形散开、朝向各异（从任何角度看都有体量感）
        const int   blades  = 5 + (int)(u01(rng) * 4.0f);
        const float centerA = u01(rng) * 2.0f * kPi;         // 扇形的中轴方向
        const float spread  = 0.55f + 0.75f * u01(rng);      // 扇形张角（弧度）
        for (int k = 0; k < blades && total < kMaxBlades; ++k, ++total) {
            const float nrm = (blades > 1) ? ((float)k - 0.5f * (float)(blades - 1)) / (0.5f * (float)(blades - 1))
                                           : 0.0f;           // [-1, 1]，中心 0
            const float a   = centerA + nrm * (0.5f * spread);
            // 中间高、外圈矮（真实草墩形状），再加 ±10% 抖动
            const float h   = tuftH * (1.0f - 0.38f * std::abs(nrm)) * (0.90f + 0.10f * u01(rng));
            const float w   = 0.020f + 0.020f * u01(rng);    // 叶底宽（更细的叶形）
            const float s   = u01(rng);                      // 颜色/风相位/下垂随机种子

            inst.push_back(px);
            inst.push_back(0.002f);                          // 稍微抬离地面防闪面
            inst.push_back(pz);
            inst.push_back(h);
            inst.push_back(w);
            inst.push_back(s);
            inst.push_back(a);                               // 叶面朝向角（弧度）
        }
    }

    const int n = (int)(inst.size() / 7u);
    mesh_.upload(verts, idx);
    mesh_.uploadInstances(inst, {{3, 3}, {4, 4}}, n);

    // 轻量接触阴影：把每丛草烘成一个软斑到 256² 贴图（R 通道），
    // 地面 pass 采样后只压暗草根附近，不额外绘制 4K shadow map。
    constexpr int kShadowSize = 256;
    std::vector<unsigned char> shadow((size_t)kShadowSize * kShadowSize * 4, 0);
    for (const glm::vec3& t : tufts) {
        const float u = t.x / (2.0f * soilRadius) + 0.5f;
        const float v = t.z / (2.0f * soilRadius) + 0.5f;
        const int cx = (int)std::lround(u * kShadowSize);
        const int cy = (int)std::lround(v * kShadowSize);
        const float rWorld = 0.070f + 0.045f * std::clamp(t.y / 0.45f, 0.0f, 1.0f);
        const int rPx = std::max(2, (int)std::lround(rWorld / (2.0f * soilRadius) * kShadowSize));
        for (int dy = -rPx; dy <= rPx; ++dy) {
            for (int dx = -rPx; dx <= rPx; ++dx) {
                const int x = cx + dx, y = cy + dy;
                if (x < 0 || x >= kShadowSize || y < 0 || y >= kShadowSize) continue;
                const float d = std::sqrt((float)(dx * dx + dy * dy)) / (float)rPx;
                if (d >= 1.0f) continue;
                const float falloff = (1.0f - d) * (1.0f - d);
                const unsigned char val = (unsigned char)(std::clamp(falloff * 0.85f, 0.0f, 1.0f) * 255.0f);
                const size_t base = ((size_t)y * kShadowSize + x) * 4;
                if (val > shadow[base]) {
                    shadow[base + 0] = val;
                    shadow[base + 1] = val;
                    shadow[base + 2] = val;
                    shadow[base + 3] = 255;
                }
            }
        }
    }
    contactShadow_.create2D(kShadowSize, kShadowSize, shadow, true, Texture::Wrap::ClampToEdge);

    count_ = n;
    return true;
}
