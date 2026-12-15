#include "FallingLeaves.h"
#include "Forest.h"
#include "Ground.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr size_t kMaxLeaves   = 1400;           // 空中活跃落叶上限（覆盖主树 + 周边林地）
constexpr size_t kMaxSettled  = 9000;           // 地面 3D 实体堆积落叶上限
constexpr int    kPileGridN   = 160;            // 堆积厚度网格分辨率（覆盖 [-28m, +28m] 整片林地）
constexpr float  kPileHalfExt = 28.0f;          // 堆积网格半边长（米）
constexpr float  kMaxPileH    = 0.30f;          // 树下最高蓬松落叶堆厚度（米）
constexpr float  kGravity     = 9.8f;
constexpr float  kTerminal    = 2.2f;
constexpr float  kDragQ       = kGravity / (kTerminal * kTerminal);
constexpr float  kWindCatch   = 1.8f;
constexpr float  kWindDrift   = 0.25f;
constexpr float  kAutumnCalmRate = 1.15f;       // 秋季无风静谧零星飘落（片/秒）
constexpr float  kAutumnWindRate = 1.55f;       // 秋季随风加速系数
constexpr float  kMaxAge      = 30.0f;
constexpr float  kSettleDur   = 0.5f;
constexpr float  kTwoPi       = 6.2831853f;

void setupInstanceAttribs(GLuint instVbo) {
    glBindBuffer(GL_ARRAY_BUFFER, instVbo);
    const GLuint locs[6]  = {3, 4, 5, 6, 7, 8};
    const GLint  comps[6] = {3, 3, 3, 1, 1, 1};
    int off = 0;
    for (int i = 0; i < 6; ++i) {
        glEnableVertexAttribArray(locs[i]);
        glVertexAttribPointer(locs[i], comps[i], GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                              (const void*)(size_t)(off * sizeof(float)));
        glVertexAttribDivisor(locs[i], 1);
        off += comps[i];
    }
}
} // namespace

FallingLeaves::~FallingLeaves() {
    if (settledInstVbo_) glDeleteBuffers(1, &settledInstVbo_);
    if (settledVao_)     glDeleteVertexArrays(1, &settledVao_);
    if (instVbo_)        glDeleteBuffers(1, &instVbo_);
    if (ebo_)            glDeleteBuffers(1, &ebo_);
    if (vbo_)            glDeleteBuffers(1, &vbo_);
    if (vao_)            glDeleteVertexArrays(1, &vao_);
}

bool FallingLeaves::init(const std::vector<LeafSite>* canopy) {
    canopy_ = canopy;
    leaves_.assign(kMaxLeaves, FallingLeaf{});
    inst_.reserve(kMaxLeaves * 12);
    settled_.reserve(kMaxSettled);
    settledInst_.reserve(kMaxSettled * 12);
    pileGrid_.assign((size_t)(kPileGridN * kPileGridN), 0.0f);
    if (vao_ != 0) return true;

    // 3x3 立体微卷叶片网格：边缘和叶尖略向上卷曲（z>0），低视角下呈现出真实蓬松厚度与边缘受光
    constexpr int kCols = 2, kRows = 2;
    std::vector<float> meshVerts;
    meshVerts.reserve((kCols + 1) * (kRows + 1) * 8);
    for (int iy = 0; iy <= kRows; ++iy) {
        const float v = (float)iy / (float)kRows;
        for (int ix = 0; ix <= kCols; ++ix) {
            const float u = (float)ix / (float)kCols;
            const float px = u - 0.5f;
            const float py = v;
            // 叶片中心贴地、两侧边缘与梢端自然卷翘（干枯落叶的自然杯状翘曲）
            const float curl = 0.24f * (px * px * 4.0f) + 0.16f * std::pow(py - 0.35f, 2.0f);
            const float dzdx = 0.24f * 8.0f * px;
            const float dzdy = 0.16f * 2.0f * (py - 0.35f);
            const glm::vec3 n = glm::normalize(glm::vec3(-dzdx, -dzdy, 1.0f));
            meshVerts.push_back(px); meshVerts.push_back(py); meshVerts.push_back(curl);
            meshVerts.push_back(n.x); meshVerts.push_back(n.y); meshVerts.push_back(n.z);
            meshVerts.push_back(u);  meshVerts.push_back(v);
        }
    }
    std::vector<GLuint> idx;
    idx.reserve(kCols * kRows * 6);
    for (int iy = 0; iy < kRows; ++iy) {
        for (int ix = 0; ix < kCols; ++ix) {
            const GLuint a = (GLuint)(iy * (kCols + 1) + ix);
            const GLuint b = a + 1;
            const GLuint c = a + (GLuint)(kCols + 1);
            const GLuint d = c + 1;
            idx.insert(idx.end(), {a, b, d, a, d, c});
        }
    }

    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(meshVerts.size() * sizeof(float)), meshVerts.data(), GL_STATIC_DRAW);

    glGenBuffers(1, &ebo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * sizeof(GLuint)), idx.data(), GL_STATIC_DRAW);
    indexCount_ = (GLsizei)idx.size();

    auto bindQuad = [&]() {
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
        const GLsizei stride = 8 * sizeof(float);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
    };

    // ① 空中飘落 VAO
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    bindQuad();
    glGenBuffers(1, &instVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, instVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(kMaxLeaves * 12 * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
    setupInstanceAttribs(instVbo_);

    // ② 地面实体堆积 VAO（复用相同四边网格与 leafShader 布局）
    glGenVertexArrays(1, &settledVao_);
    glBindVertexArray(settledVao_);
    bindQuad();
    glGenBuffers(1, &settledInstVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, settledInstVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(kMaxSettled * 12 * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
    setupInstanceAttribs(settledInstVbo_);

    glBindVertexArray(0);
    return true;
}

void FallingLeaves::reset(unsigned seed) {
    rng_.seed(seed);
    spawnAcc_ = 0.0f;
    forestSpawnAcc_ = 0.0f;
    for (auto& l : leaves_) l.alive = false;
    active_ = 0;
    next_ = 0;
    inst_.clear();
    clearSettled();
}

void FallingLeaves::clearSettled() {
    settled_.clear();
    settledInst_.clear();
    settledNext_ = 0;
    std::fill(pileGrid_.begin(), pileGrid_.end(), 0.0f);
    settledDirty_ = false;
}

void FallingLeaves::resnapSettled(float terrainRelief) {
    if (settled_.empty()) return;
    for (auto& s : settled_) {
        const float gy = Ground::heightAt(s.pos.x, s.pos.z, terrainRelief);
        const glm::vec3 gn = Ground::normalAt(s.pos.x, s.pos.z, terrainRelief);
        const float shade = glm::length(s.normal);
        s.pos.y = gy + s.pileLift;
        const glm::vec3 n = glm::normalize(gn + glm::vec3(s.tiltX, 0.0f, s.tiltZ));
        s.normal = n * std::clamp(shade, 0.45f, 1.15f);
        glm::vec3 ref = (std::fabs(n.x) < 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
        s.tangent = glm::normalize(ref - n * glm::dot(ref, n));
    }
    settledDirty_ = true;
    uploadSettled();
}

void FallingLeaves::depositSettled(float x, float z, float leafSize, float threshold,
                                   float terrainRelief, float heightBoost) {
    // 96x96 局部高度网格 + 3x3 平滑扩散堆高，让树根周围与下风向自然堆起 15~30cm 蓬松叶堆
    const int gx = std::clamp((int)std::floor((x + kPileHalfExt) / (2.0f * kPileHalfExt) * kPileGridN),
                              0, kPileGridN - 1);
    const int gz = std::clamp((int)std::floor((z + kPileHalfExt) / (2.0f * kPileHalfExt) * kPileGridN),
                              0, kPileGridN - 1);

    const float curH = pileGrid_[(size_t)(gz * kPileGridN + gx)];
    // 越靠近树根与树冠投影区堆积越蓬松，形成自然的锥形叶堆轮廓
    const float rRoot = std::sqrt(x * x + z * z);
    const float moundBias = 1.0f + 0.45f * std::exp(-rRoot * rRoot * 0.16f);
    const float addCenter = 0.0115f * heightBoost * moundBias;
    for (int dz = -1; dz <= 1; ++dz) {
        const int nz = gz + dz;
        if (nz < 0 || nz >= kPileGridN) continue;
        for (int dx = -1; dx <= 1; ++dx) {
            const int nx = gx + dx;
            if (nx < 0 || nx >= kPileGridN) continue;
            const float w = (dx == 0 && dz == 0) ? 1.0f : ((dx == 0 || dz == 0) ? 0.45f : 0.22f);
            float& h = pileGrid_[(size_t)(nz * kPileGridN + nx)];
            h = std::min(h + addCenter * w, kMaxPileH);
        }
    }

    const float lift = 0.016f + curH + 0.014f * u01_(rng_);
    const float gy = Ground::heightAt(x, z, terrainRelief);
    const glm::vec3 gn = Ground::normalAt(x, z, terrainRelief);
    // 叶堆越厚、倾角越随机蓬松，在光照下形成丰富的立体棱面与阴影层叠
    const float ruffle = 0.46f + 0.36f * std::min(curH / 0.12f, 1.0f);
    const float tiltX = (u01_(rng_) - 0.5f) * ruffle;
    const float tiltZ = (u01_(rng_) - 0.5f) * ruffle;
    const glm::vec3 n = glm::normalize(gn + glm::vec3(tiltX, 0.0f, tiltZ));
    glm::vec3 ref = (std::fabs(n.x) < 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 t = glm::normalize(ref - n * glm::dot(ref, n));

    // 用法线长度编码层叠高度明暗：底层陈叶暗褐荫蔽(0.58)，上层新叶明快暖金(1.06)
    const float layerT = std::clamp(curH / 0.16f, 0.0f, 1.0f);
    const float layerShade = 0.62f + 0.44f * layerT;

    SettledLeaf s;
    s.pos       = glm::vec3(x, gy + lift, z);
    s.normal    = n * layerShade;
    s.tangent   = t;
    s.size      = leafSize * (0.78f + 0.34f * u01_(rng_));
    s.yaw       = u01_(rng_) * kTwoPi;
    s.threshold = threshold;
    s.pileLift  = lift;
    s.tiltX     = tiltX;
    s.tiltZ     = tiltZ;

    if (settled_.size() < kMaxSettled) {
        settled_.push_back(s);
    } else {
        settled_[settledNext_] = s;
        settledNext_ = (settledNext_ + 1) % kMaxSettled;
    }
    settledDirty_ = true;
}

void FallingLeaves::addSettled(const FallingLeaf& l, float terrainRelief, bool autumnCluster) {
    depositSettled(l.pos.x, l.pos.z, l.size, l.threshold, terrainRelief, 1.0f);
    if (autumnCluster) {
        // 秋季每片落叶落地时顺带卷聚一片微偏移伴生落叶，让地面 3D 落叶堆可见渐厚，同时不让空中落叶过于杂乱
        const float ang = u01_(rng_) * kTwoPi;
        const float rad = 0.08f + 0.22f * u01_(rng_);
        depositSettled(l.pos.x + std::cos(ang) * rad, l.pos.z + std::sin(ang) * rad,
                       l.size * (0.85f + 0.25f * u01_(rng_)), u01_(rng_), terrainRelief, 0.65f);
    }
}

void FallingLeaves::addPileBurst(int count, float windSpeed, const glm::vec3& windDir,
                                 float terrainRelief, const Forest* forest) {
    if (!canopy_ || canopy_->empty() || count <= 0) return;
    const float driftDist = std::clamp(windSpeed * 0.42f, 0.15f, 2.2f);
    for (int i = 0; i < count; ++i) {
        const size_t idx = (size_t)(u01_(rng_) * (double)canopy_->size());
        const auto& site = (*canopy_)[idx];
        const float scatterR = 0.35f + 1.35f * u01_(rng_);
        const float ang = u01_(rng_) * kTwoPi;
        const float drift = driftDist * (0.25f + 0.95f * u01_(rng_));
        const float x = site.position.x + windDir.x * drift + std::cos(ang) * scatterR;
        const float z = site.position.z + windDir.z * drift + std::sin(ang) * scatterR;
        depositSettled(x, z, site.size * (0.90f + 0.26f * u01_(rng_)), u01_(rng_), terrainRelief, 0.85f);
    }
    if (forest && !forest->empty()) {
        const int perTree = std::clamp(count / 12, 12, 45);
        addForestPileBurst(*forest, perTree, windSpeed, windDir, terrainRelief);
        return;
    }
    uploadSettled();
}

void FallingLeaves::addForestPileBurst(const Forest& forest, int leavesPerTree, float windSpeed,
                                       const glm::vec3& windDir, float terrainRelief) {
    if (forest.empty() || leavesPerTree <= 0) return;
    const float driftDist = std::clamp(windSpeed * 0.42f, 0.15f, 2.2f);
    for (const auto& inst : forest.instances()) {
        const auto& sites = forest.prototype(inst.proto).leafSites();
        if (sites.empty()) continue;
        for (int i = 0; i < leavesPerTree; ++i) {
            const size_t idx = (size_t)(u01_(rng_) * (double)sites.size());
            const auto& site = sites[idx];
            const glm::vec3 wp = glm::vec3(inst.model * glm::vec4(site.position, 1.0f));
            const float scatterR = (0.35f + 1.30f * u01_(rng_)) * inst.scaleXZ;
            const float ang = u01_(rng_) * kTwoPi;
            const float drift = driftDist * (0.25f + 0.95f * u01_(rng_));
            const float x = wp.x + windDir.x * drift + std::cos(ang) * scatterR;
            const float z = wp.z + windDir.z * drift + std::sin(ang) * scatterR;
            depositSettled(x, z, site.size * inst.scaleXZ * (0.88f + 0.28f * u01_(rng_)),
                           u01_(rng_), terrainRelief, 0.78f);
        }
    }
    uploadSettled();
}

void FallingLeaves::trimSettledOutside(float maxRadius) {
    if (settled_.empty()) return;
    const float r2 = maxRadius * maxRadius;
    settled_.erase(std::remove_if(settled_.begin(), settled_.end(), [&](const SettledLeaf& s) {
        return s.pos.x * s.pos.x + s.pos.z * s.pos.z > r2;
    }), settled_.end());
    settledNext_ = settled_.empty() ? 0 : (settledNext_ % settled_.size());
    settledDirty_ = true;
    uploadSettled();
}

void FallingLeaves::spawnLeafAt(const glm::vec3& worldPos, float baseSize, float simTime,
                                float windSpeed, const glm::vec3& windDir) {
    FallingLeaf& l = leaves_[next_];
    next_ = (next_ + 1) % kMaxLeaves;
    if (l.alive) --active_;

    l.pos       = worldPos + glm::vec3(u01_(rng_) - 0.5f, 0.0f, u01_(rng_) - 0.5f) * 0.25f;
    l.vel       = windDir * (windSpeed * (0.28f + 0.45f * u01_(rng_)))
                + glm::vec3((u01_(rng_) - 0.5f) * 1.15f, -0.15f * u01_(rng_), (u01_(rng_) - 0.5f) * 1.15f);
    l.size      = baseSize * (0.85f + 0.30f * u01_(rng_));
    l.rot       = u01_(rng_) * kTwoPi;
    l.rotVel    = (u01_(rng_) - 0.5f) * 6.0f;
    l.flutAmp   = 0.28f + 0.55f * u01_(rng_);
    l.flutFreq  = 1.2f + 3.6f * u01_(rng_);
    l.phase     = u01_(rng_) * kTwoPi;
    l.threshold = u01_(rng_);
    l.birth     = simTime;
    l.settle    = -1.0f;
    l.alive     = true;
    ++active_;
}

void FallingLeaves::spawn(float dt, float simTime, float windSpeed,
                          const glm::vec3& windDir, float autumnWeight,
                          float leafDensity, const Forest* forest) {
    if (!canopy_ || canopy_->empty()) return;
    const float density = std::clamp(leafDensity, 0.0f, 1.0f);
    if (density <= 0.05f) return;   // 冬季光秃枝干不再凭空掉叶

    const float w = std::max(windSpeed, 0.0f);
    // 与树冠风场同节奏的阵风脉冲：风歇时零星一两片，阵风扫过时摇落一小股，自然有呼吸感
    const float gustWave  = 0.5f + 0.5f * std::sin(simTime * 0.52f);
    const float microGust = 0.5f + 0.5f * std::sin(simTime * 1.15f + 1.3f);
    const float gustPulse = 0.26f + 0.74f * (gustWave * (0.62f + 0.38f * microGust));

    // 春夏健康绿叶不易脱落：微风几乎不落叶，仅强风(>2.6m/s)偶有零星吹落
    float greenRate = 0.0f;
    if (w > 2.6f) {
        const float excess = w - 2.6f;
        greenRate = 0.30f * std::pow(excess, 1.30f);
    } else if (w > 1.0f) {
        greenRate = 0.06f * (w - 1.0f);
    }

    // 秋季叶片松动：微风缓落(约 2~5 片/秒随阵风起伏)，大风时明显成股飘落
    float autumnRate = 0.0f;
    if (autumnWeight > 0.12f) {
        const float aw = std::clamp((autumnWeight - 0.12f) / 0.88f, 0.0f, 1.0f);
        autumnRate = aw * (kAutumnCalmRate + kAutumnWindRate * w + 0.11f * w * w);
    }

    const float rate = (greenRate * (1.0f - std::clamp(autumnWeight, 0.0f, 1.0f)) + autumnRate)
                     * gustPulse * density;
    if (rate <= 0.005f) return;

    // ① 主树落叶
    spawnAcc_ += rate * dt;
    while (spawnAcc_ >= 1.0f && active_ < (int)kMaxLeaves) {
        spawnAcc_ -= 1.0f;
        const size_t idx = (size_t)(u01_(rng_) * (double)canopy_->size());
        const auto& site = (*canopy_)[idx];
        spawnLeafAt(site.position, site.size, simTime, windSpeed, windDir);
    }

    // ② 周边森林树木同步落叶：按林木数量成比例从各棵树的树冠真实叶位飘落
    if (forest && !forest->empty()) {
        const auto& trees = forest->instances();
        const float forestMul = std::clamp((float)trees.size() * 0.18f, 0.8f, 4.8f);
        forestSpawnAcc_ += rate * forestMul * dt;
        while (forestSpawnAcc_ >= 1.0f && active_ < (int)kMaxLeaves) {
            forestSpawnAcc_ -= 1.0f;
            const auto& inst = trees[(size_t)(u01_(rng_) * (double)trees.size())];
            const auto& sites = forest->prototype(inst.proto).leafSites();
            if (sites.empty()) continue;
            const auto& site = sites[(size_t)(u01_(rng_) * (double)sites.size())];
            const glm::vec3 wp = glm::vec3(inst.model * glm::vec4(site.position, 1.0f));
            spawnLeafAt(wp, site.size * inst.scaleXZ, simTime, windSpeed, windDir);
        }
    }
}

void FallingLeaves::uploadInstances() {
    inst_.clear();
    inst_.reserve((size_t)active_ * 12);
    for (const auto& l : leaves_) {
        if (!l.alive) continue;
        const float fade = (l.settle >= 0.0f) ? std::max(0.0f, 1.0f - l.settle / kSettleDur) : 1.0f;
        inst_.push_back(l.pos.x); inst_.push_back(l.pos.y); inst_.push_back(l.pos.z);
        inst_.push_back(0.0f);    inst_.push_back(1.0f);    inst_.push_back(0.0f);
        inst_.push_back(1.0f);    inst_.push_back(0.0f);    inst_.push_back(0.0f);
        inst_.push_back(l.size * fade);
        inst_.push_back(l.rot);
        inst_.push_back(l.threshold);
    }
    glBindBuffer(GL_ARRAY_BUFFER, instVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(inst_.size() * sizeof(float)), inst_.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void FallingLeaves::uploadSettled() {
    if (!settledDirty_) return;
    settledDirty_ = false;
    settledInst_.clear();
    settledInst_.reserve(settled_.size() * 12);
    for (const auto& s : settled_) {
        settledInst_.push_back(s.pos.x);     settledInst_.push_back(s.pos.y);     settledInst_.push_back(s.pos.z);
        settledInst_.push_back(s.normal.x);  settledInst_.push_back(s.normal.y);  settledInst_.push_back(s.normal.z);
        settledInst_.push_back(s.tangent.x); settledInst_.push_back(s.tangent.y); settledInst_.push_back(s.tangent.z);
        settledInst_.push_back(s.size);
        settledInst_.push_back(s.yaw);
        settledInst_.push_back(s.threshold);
    }
    glBindBuffer(GL_ARRAY_BUFFER, settledInstVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(settledInst_.size() * sizeof(float)),
                 settledInst_.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void FallingLeaves::update(float dt, float simTime, float windSpeed, const glm::vec3& windDir,
                           float terrainRelief, float autumnWeight, float snowCover,
                           float leafDensity, bool clearForSpring, const Forest* forest) {
    if (!valid()) return;

    // 积雪深覆盖或回到初春时自动清理旧落叶堆积层
    if (!settled_.empty() && (snowCover > 0.65f || clearForSpring)) {
        clearSettled();
    }

    spawn(dt, simTime, windSpeed, windDir, autumnWeight, leafDensity, forest);

    const glm::vec3 perp = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), windDir));
    // 非深雪/非初春时，落下的树叶都会真实保留并堆积在地面上（秋季加速成堆）
    const bool keepOnGround = (snowCover <= 0.65f && !clearForSpring);
    const bool autumnCluster = (autumnWeight > 0.12f);

    for (auto& l : leaves_) {
        if (!l.alive) continue;
        if (l.settle >= 0.0f) {
            l.settle += dt;
            if (l.settle >= kSettleDur) { l.alive = false; --active_; }
            continue;
        }
        const float gust = 0.8f + 0.2f * sinf(simTime * 0.35f + l.phase);
        const glm::vec3 windTarget = windDir * (windSpeed * kWindDrift * gust);
        l.vel.x += (windTarget.x - l.vel.x) * kWindCatch * dt;
        l.vel.z += (windTarget.z - l.vel.z) * kWindCatch * dt;
        l.vel.y -= kGravity * dt;
        l.vel.y -= kDragQ * l.vel.y * std::fabs(l.vel.y) * dt;

        const float swayScale = 0.5f + 0.5f * std::min(windSpeed, 6.0f) / 6.0f;
        const float sway = l.flutAmp * sinf(simTime * l.flutFreq + l.phase) * swayScale;
        l.pos += (l.vel + perp * sway) * dt;
        l.rot += l.rotVel * dt;

        const float gy = Ground::heightAt(l.pos.x, l.pos.z, terrainRelief);
        if (l.pos.y <= gy) {
            if (keepOnGround) {
                addSettled(l, terrainRelief, autumnCluster);
                l.alive = false;
                --active_;
                continue;
            }
            l.pos.y  = gy;
            l.vel    = glm::vec3(l.vel.x * 0.4f, 0.0f, l.vel.z * 0.4f);
            l.settle = 0.0f;
        }
        if (simTime - l.birth > kMaxAge) { l.alive = false; --active_; }
    }
    uploadInstances();
    uploadSettled();
}

void FallingLeaves::draw() const {
    if (!vao_ || active_ <= 0) return;
    glBindVertexArray(vao_);
    glDrawElementsInstanced(GL_TRIANGLES, indexCount_, GL_UNSIGNED_INT, nullptr, active_);
    glBindVertexArray(0);
}

void FallingLeaves::drawSettled() const {
    if (!settledVao_ || settled_.empty()) return;
    glBindVertexArray(settledVao_);
    glDrawElementsInstanced(GL_TRIANGLES, indexCount_, GL_UNSIGNED_INT, nullptr, (GLsizei)settled_.size());
    glBindVertexArray(0);
}
