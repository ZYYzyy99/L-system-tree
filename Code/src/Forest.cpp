#include "Forest.h"
#include "Ground.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <random>

namespace {
constexpr float kTwoPi = 6.28318530718f;

// 在起伏地形上烘一块 2x2 子格（9 顶点）的柔性树荫贴片，防止跨丘脊时穿模
void appendTreeShadowPatch(std::vector<Vertex>& verts, std::vector<uint32_t>& idx,
                           const glm::vec3& pos, float radius, float strength, float terrainRelief) {
    constexpr int N = 2;
    const uint32_t base = (uint32_t)verts.size();
    const glm::vec3 n(0.0f, strength, 0.0f);
    for (int j = 0; j <= N; ++j) {
        const float v = -1.0f + 2.0f * (float)j / (float)N;
        for (int i = 0; i <= N; ++i) {
            const float u = -1.0f + 2.0f * (float)i / (float)N;
            const float wx = pos.x + u * radius;
            const float wz = pos.z + v * radius;
            const float wy = Ground::heightAt(wx, wz, terrainRelief) + 0.038f;
            verts.push_back({{wx, wy, wz}, n, {u, v}});
        }
    }
    const int stride = N + 1;
    for (int j = 0; j < N; ++j) {
        for (int i = 0; i < N; ++i) {
            const uint32_t a = base + (uint32_t)(j * stride + i);
            const uint32_t b = a + 1;
            const uint32_t c = a + (uint32_t)stride;
            const uint32_t d = c + 1;
            idx.insert(idx.end(), {a, b, d, a, d, c});
        }
    }
}
} // namespace

void Forest::ensurePrototypes(unsigned seed) {
    if (prototypesReady_ && protoSeed_ == seed) return;
    protoSeed_ = seed;

    // 5 套形态差异明显的林地树种原型：高叶密 + 适当放大叶卡与着叶枝径，让周边树冠与主树同样丰满蓬松
    struct ProtoSpec {
        int   iters;
        float trunkLen, trunkRad, thickness, angleDeg, crownSpread, tropism, firstBranch, leavesPerM, leafSize, bearingRad;
        unsigned seedOffset;
    };
    const ProtoSpec specs[kPrototypeCount] = {
        // 0: 挺拔高挑林木（高干、丰满直立冠）
        {5, 2.35f, 0.125f, 0.96f, 22.0f, 1.48f, 0.15f, 0.92f, 92.0f, 0.40f, 0.068f, 101u},
        // 1: 阔冠橡树型（低分叉、广展厚实树冠）
        {6, 1.85f, 0.132f, 1.18f, 30.0f, 1.85f, 0.06f, 0.78f, 54.0f, 0.34f, 0.052f, 211u},
        // 2: 自然舒展乔木（中等高度、错落侧枝）
        {6, 2.05f, 0.122f, 1.04f, 26.0f, 1.65f, 0.10f, 0.85f, 52.0f, 0.34f, 0.052f, 317u},
        // 3: 林下幼树/中层树（纤细轻盈、浓密冠层填充中低层）
        {5, 1.55f, 0.102f, 0.86f, 25.0f, 1.58f, 0.12f, 0.70f, 105.0f, 0.37f, 0.068f, 431u},
        // 4: 苍劲大乔木（高大厚实、宏伟冠幅）
        {6, 2.22f, 0.130f, 1.16f, 27.5f, 1.74f, 0.11f, 0.88f, 50.0f, 0.35f, 0.052f, 547u},
    };

    for (int i = 0; i < kPrototypeCount; ++i) {
        const auto& s = specs[i];
        LSystemParams lp;
        lp.iterations        = s.iters;
        lp.trunkLength       = s.trunkLen;
        lp.trunkRadius       = s.trunkRad;
        lp.trunkThickness    = s.thickness;
        lp.angleDeg          = s.angleDeg;
        lp.crownSpread       = s.crownSpread;
        lp.tropism           = s.tropism;
        lp.firstBranchHeight = s.firstBranch;
        lp.leavesPerMeter    = s.leavesPerM;
        lp.leafSize          = s.leafSize;
        lp.leafBearingRadius = s.bearingRad;
        lp.seed              = seed + s.seedOffset;
        lp.refinedMesh       = true;
        lp.rootFlare         = 0.55f;
        prototypes_[i].rebuild(lp);
    }
    prototypesReady_ = true;
}

void Forest::updateInstanceTransform(ForestInstance& inst, float terrainRelief) {
    const Tree& proto = prototypes_[inst.proto];
    // 树根沿起伏地形略微下沉 0.14m，避免在山坡上露出根底悬空缝隙
    const float gy = Ground::heightAt(inst.pos.x, inst.pos.z, terrainRelief);
    inst.pos.y = gy - 0.14f * inst.scaleXZ;

    glm::mat4 m(1.0f);
    m = glm::translate(m, inst.pos);
    m = glm::rotate(m, inst.yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::scale(m, glm::vec3(inst.scaleXZ, inst.scaleY, inst.scaleXZ));
    inst.model = m;

    inst.crownCenter   = glm::vec3(m * glm::vec4(proto.crownCenter(), 1.0f));
    inst.crownRadius   = proto.crownRadius() * std::max(inst.scaleXZ, inst.scaleY);
    inst.crownRadiusXZ = proto.crownRadiusXZ() * inst.scaleXZ;
    inst.height        = proto.height();
}

void Forest::rebuildShadows(float terrainRelief) {
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    verts.reserve(instances_.size() * 9);
    idx.reserve(instances_.size() * 24);
    for (const auto& inst : instances_) {
        const float r = std::max(inst.crownRadiusXZ * 1.15f, 1.6f);
        appendTreeShadowPatch(verts, idx, inst.pos, r, 0.42f, terrainRelief);
    }
    shadowMesh_.upload(verts, idx);
}

void Forest::build(const ForestParams& p) {
    instances_.clear();
    totalBranches_ = 0;
    totalLeaves_   = 0;

    const int targetCount = std::clamp(p.count, 0, 64);
    if (targetCount == 0) {
        shadowMesh_.upload({}, {});
        return;
    }

    ensurePrototypes(p.seed);

    std::mt19937 rng(p.seed ^ 0x9E3779B9u);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);

    const float rIn  = std::max(p.innerRadius, 5.5f);
    const float rOut = std::max(p.outerRadius, rIn + 4.0f);
    const float sMin = std::clamp(p.minScale, 0.35f, 1.8f);
    const float sMax = std::max(sMin + 0.05f, std::clamp(p.maxScale, 0.4f, 2.0f));

    // 默认启动机位大致在 (yaw=32°, dist≈11~14m)，在前景保留一条自然视线走廊，避免树干直接挡住镜头
    const glm::vec2 camDir(std::sin(glm::radians(32.0f)), std::cos(glm::radians(32.0f)));

    // 叶色自然变奏：让秋季林海有暖枫红、琥珀金、亮鹅黄、深赭棕，夏季林海有鲜翠绿到沉稳墨绿的层次
    const glm::vec3 tintPalette[6] = {
        {1.15f, 0.82f, 0.72f},  // 暖橙红/枫叶调
        {1.22f, 0.68f, 0.62f},  // 深红枫调
        {1.06f, 1.08f, 0.84f},  // 明亮金黄/鲜绿
        {0.84f, 0.96f, 0.82f},  // 沉稳深绿/青黄
        {1.10f, 0.98f, 0.86f},  // 琥珀暖金
        {0.88f, 0.78f, 0.74f},  // 暗赭稳重调
    };

    const int maxAttempts = targetCount * 45;
    for (int attempt = 0; attempt < maxAttempts && (int)instances_.size() < targetCount; ++attempt) {
        // 按扇区均匀 + 径向略偏中近景分布，让前后排林冠错落成片、形成真实森林纵深
        const float sector = ((float)instances_.size() + u01(rng) * 0.90f) / (float)targetCount;
        const float angle  = sector * kTwoPi + (u01(rng) - 0.5f) * 0.50f;
        const float tRad   = std::pow(u01(rng), 0.62f);
        const float radius = rIn + (rOut - rIn) * tRad;
        const float x = std::cos(angle) * radius;
        const float z = std::sin(angle) * radius;

        // 避让默认相机视线通道（前景 20° 扇区内近中距留空）
        const glm::vec2 dirXZ = glm::normalize(glm::vec2(x, z));
        if (glm::dot(dirXZ, camDir) > 0.90f && radius < rIn + 7.5f) continue;

        const float baseScale = sMin + (sMax - sMin) * u01(rng);
        // 远处山坡上的树略高一点以烘托林海天际线，近林缘高低错落
        const float distScaleBoost = 0.90f + 0.24f * tRad;
        const float scaleXZ = baseScale * distScaleBoost * (0.88f + 0.24f * u01(rng));
        const float scaleY  = baseScale * distScaleBoost * (0.84f + 0.34f * u01(rng));

        const float minSpacing = 3.2f * std::max(scaleXZ, 0.82f);
        bool tooClose = false;
        for (const auto& other : instances_) {
            const float dx = x - other.pos.x;
            const float dz = z - other.pos.z;
            const float req = 0.5f * (minSpacing + 3.2f * std::max(other.scaleXZ, 0.82f));
            if (dx * dx + dz * dz < req * req) { tooClose = true; break; }
        }
        if (tooClose) continue;

        ForestInstance inst;
        inst.proto       = (int)(rng() % (unsigned)kPrototypeCount);
        inst.pos         = glm::vec3(x, 0.0f, z);
        inst.yawRad      = u01(rng) * kTwoPi;
        inst.scaleXZ     = scaleXZ;
        inst.scaleY      = scaleY;
        const glm::vec3& pal = tintPalette[rng() % 6u];
        const float bright = 0.92f + 0.16f * u01(rng);
        inst.leafTintMul = pal * bright;
        const float barkB = 0.85f + 0.25f * u01(rng);
        inst.barkTintMul = glm::vec3(barkB, barkB * (0.96f + 0.06f * u01(rng)), barkB * 0.95f);
        inst.rootRadius  = 0.16f * scaleXZ;

        updateInstanceTransform(inst, p.terrainRelief);
        totalBranches_ += prototypes_[inst.proto].branchCount();
        totalLeaves_   += prototypes_[inst.proto].leafCount();
        instances_.push_back(inst);
    }

    rebuildShadows(p.terrainRelief);
}

void Forest::resnapTerrain(float terrainRelief) {
    if (instances_.empty()) return;
    for (auto& inst : instances_) {
        updateInstanceTransform(inst, terrainRelief);
    }
    rebuildShadows(terrainRelief);
}
