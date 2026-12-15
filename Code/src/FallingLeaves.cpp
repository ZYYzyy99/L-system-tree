#include "FallingLeaves.h"
#include "Ground.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr size_t kMaxLeaves   = 800;            // 空中活跃落叶上限
constexpr size_t kMaxSettled  = 3600;           // 地面实体堆积落叶上限
constexpr int    kPileGridN   = 64;             // 堆积厚度网格分辨率
constexpr float  kPileHalfExt = 14.0f;          // 堆积网格半边长（米）
constexpr float  kGravity     = 9.8f;
constexpr float  kTerminal    = 2.2f;
constexpr float  kDragQ       = kGravity / (kTerminal * kTerminal);
constexpr float  kWindCatch   = 1.8f;
constexpr float  kWindDrift   = 0.25f;
constexpr float  kSpawnRate   = 2.5f;
constexpr float  kAutumnRate  = 16.0f;          // 秋季自然飘落速率（片/秒，即使无风也会缓缓飘落堆积）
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

    const float quad[8 * 4] = {
        -0.5f, 0.0f, 0.0f,  0.0f, 0.0f, 1.0f,  0.0f, 0.0f,
         0.5f, 0.0f, 0.0f,  0.0f, 0.0f, 1.0f,  1.0f, 0.0f,
         0.5f, 1.0f, 0.0f,  0.0f, 0.0f, 1.0f,  1.0f, 1.0f,
        -0.5f, 1.0f, 0.0f,  0.0f, 0.0f, 1.0f,  0.0f, 1.0f,
    };
    const GLuint idx[6] = {0, 1, 2, 0, 2, 3};

    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);

    glGenBuffers(1, &ebo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(idx), idx, GL_STATIC_DRAW);
    indexCount_ = 6;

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
        s.pos.y = gy + s.pileLift;
        s.normal = glm::normalize(gn + glm::vec3(s.tiltX, 0.0f, s.tiltZ));
        glm::vec3 ref = (std::fabs(s.normal.x) < 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
        s.tangent = glm::normalize(ref - s.normal * glm::dot(ref, s.normal));
    }
    settledDirty_ = true;
    uploadSettled();
}

void FallingLeaves::addSettled(const FallingLeaf& l, float terrainRelief) {
    // 查 64x64 局部高度网格并递增堆积厚度，让后落叶片真实盖在先落叶片之上
    const int gx = std::clamp((int)std::floor((l.pos.x + kPileHalfExt) / (2.0f * kPileHalfExt) * kPileGridN),
                              0, kPileGridN - 1);
    const int gz = std::clamp((int)std::floor((l.pos.z + kPileHalfExt) / (2.0f * kPileHalfExt) * kPileGridN),
                              0, kPileGridN - 1);
    float& cellH = pileGrid_[(size_t)(gz * kPileGridN + gx)];
    const float lift = 0.014f + cellH + 0.008f * u01_(rng_);
    cellH = std::min(cellH + 0.0050f, 0.14f);

    const float gy = Ground::heightAt(l.pos.x, l.pos.z, terrainRelief);
    const glm::vec3 gn = Ground::normalAt(l.pos.x, l.pos.z, terrainRelief);
    const float tiltX = (u01_(rng_) - 0.5f) * 0.36f;
    const float tiltZ = (u01_(rng_) - 0.5f) * 0.36f;
    const glm::vec3 n = glm::normalize(gn + glm::vec3(tiltX, 0.0f, tiltZ));
    glm::vec3 ref = (std::fabs(n.x) < 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 t = glm::normalize(ref - n * glm::dot(ref, n));

    SettledLeaf s;
    s.pos       = glm::vec3(l.pos.x, gy + lift, l.pos.z);
    s.normal    = n;
    s.tangent   = t;
    s.size      = l.size * (0.58f + 0.24f * u01_(rng_));
    s.yaw       = u01_(rng_) * kTwoPi;
    s.threshold = l.threshold;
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

void FallingLeaves::spawn(float dt, float simTime, float windSpeed,
                          const glm::vec3& windDir, float autumnWeight) {
    if (!canopy_ || canopy_->empty()) return;
    const float rate = kSpawnRate * std::max(windSpeed, 0.0f)
                     + ((autumnWeight > 0.12f) ? kAutumnRate * autumnWeight : 0.0f);
    if (rate <= 0.01f) return;

    spawnAcc_ += rate * dt;
    while (spawnAcc_ >= 1.0f && active_ < (int)kMaxLeaves) {
        spawnAcc_ -= 1.0f;
        FallingLeaf& l = leaves_[next_];
        next_ = (next_ + 1) % kMaxLeaves;
        if (l.alive) --active_;

        const size_t idx = (size_t)(u01_(rng_) * (double)canopy_->size());
        l.pos       = (*canopy_)[idx].position + glm::vec3(u01_(rng_) - 0.5f, 0.0f, u01_(rng_) - 0.5f) * 0.25f;
        l.vel       = windDir * (windSpeed * (0.28f + 0.45f * u01_(rng_)))
                    + glm::vec3((u01_(rng_) - 0.5f) * 1.15f, -0.15f * u01_(rng_), (u01_(rng_) - 0.5f) * 1.15f);
        l.size      = (*canopy_)[idx].size * (0.85f + 0.30f * u01_(rng_));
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
                           float terrainRelief, float autumnWeight, float snowCover) {
    if (!valid()) return;

    // 积雪深覆盖或切回春夏时清空秋季堆积层
    if (!settled_.empty() && (snowCover > 0.65f || (autumnWeight <= 0.01f && snowCover <= 0.01f))) {
        clearSettled();
    }

    spawn(dt, simTime, windSpeed, windDir, autumnWeight);

    const glm::vec3 perp = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), windDir));
    const bool keepOnGround = (autumnWeight > 0.12f && snowCover <= 0.65f);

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
                addSettled(l, terrainRelief);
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
