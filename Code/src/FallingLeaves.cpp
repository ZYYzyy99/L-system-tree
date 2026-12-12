#include "FallingLeaves.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr size_t kMaxLeaves = 800;            // 活跃落叶上限
constexpr float  kGravity   = 9.8f;           // 重力加速度（场景单位/s²）
constexpr float  kTerminal  = 2.2f;           // 终端下落速度：叶子薄、阻力大，落得慢
constexpr float  kDragQ     = kGravity / (kTerminal * kTerminal);  // 二次阻力系数 ≈2.02
constexpr float  kWindCatch = 1.8f;           // 水平方向追风系数（约 0.5s 跟上风速）
constexpr float  kWindDrift = 0.25f;          // 落叶水平漂移 = 风速×0.25（叶面乱流，不会被瞬间吹走）
constexpr float  kSpawnRate = 2.5f;           // 每秒落叶数 = kSpawnRate × 风速（风越大掉得越多）
constexpr float  kMaxAge    = 30.0f;          // 单叶最长寿命兜底
constexpr float  kSettleDur = 0.5f;           // 落地后缩小淡出时长
constexpr float  kTwoPi     = 6.2831853f;
} // namespace

FallingLeaves::~FallingLeaves() {
    if (instVbo_) glDeleteBuffers(1, &instVbo_);
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

bool FallingLeaves::init(const std::vector<LeafSite>* canopy) {
    canopy_ = canopy;
    leaves_.assign(kMaxLeaves, FallingLeaf{});
    inst_.reserve(kMaxLeaves * 12);
    if (vao_ != 0) return true;

    // 单片四边形（与 Tree::buildLeaves 同布局：宽 1、底->顶 1；法线 +Z）
    const float quad[8 * 4] = {
        -0.5f, 0.0f, 0.0f,  0.0f, 0.0f, 1.0f,  0.0f, 0.0f,
         0.5f, 0.0f, 0.0f,  0.0f, 0.0f, 1.0f,  1.0f, 0.0f,
         0.5f, 1.0f, 0.0f,  0.0f, 0.0f, 1.0f,  1.0f, 1.0f,
        -0.5f, 1.0f, 0.0f,  0.0f, 0.0f, 1.0f,  0.0f, 1.0f,
    };
    const GLuint idx[6] = {0, 1, 2, 0, 2, 3};

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);

    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    const GLsizei stride = 8 * sizeof(float);   // pos3 + normal3 + uv2
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));

    glGenBuffers(1, &ebo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(idx), idx, GL_STATIC_DRAW);
    indexCount_ = 6;

    // 实例属性：与 leaf.vert 的 loc 3~8 一一对应（pos/normal/tangent/size/rot/threshold）
    glGenBuffers(1, &instVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, instVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(kMaxLeaves * 12 * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
    const GLuint  locs[6]  = {3, 4, 5, 6, 7, 8};
    const GLint   comps[6] = {3, 3, 3, 1, 1, 1};
    int off = 0;
    for (int i = 0; i < 6; ++i) {
        glEnableVertexAttribArray(locs[i]);
        glVertexAttribPointer(locs[i], comps[i], GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                              (const void*)(size_t)(off * sizeof(float)));
        glVertexAttribDivisor(locs[i], 1);
        off += comps[i];
    }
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
}

// 生成：落叶量与风速成正比（再乘 leafFactor 季节倍率）；出生点从树冠真实叶位随机采样
void FallingLeaves::spawn(float dt, float simTime, float windSpeed, const glm::vec3& windDir, float leafFactor) {
    if (!canopy_ || canopy_->empty() || windSpeed <= 0.01f || leafFactor <= 0.01f) return;
    spawnAcc_ += kSpawnRate * windSpeed * leafFactor * dt;
    while (spawnAcc_ >= 1.0f && active_ < (int)kMaxLeaves) {
        spawnAcc_ -= 1.0f;
        FallingLeaf& l = leaves_[next_];
        next_ = (next_ + 1) % kMaxLeaves;
        if (l.alive) --active_;

        const size_t idx = (size_t)(u01_(rng_) * (double)canopy_->size());
        l.pos = (*canopy_)[idx].position + glm::vec3(u01_(rng_) - 0.5f, 0.0f, u01_(rng_) - 0.5f) * 0.05f;
        l.vel      = windDir * (windSpeed * (0.2f + 0.4f * u01_(rng_)));   // 出生即随风向带初速
        l.size     = (*canopy_)[idx].size * (0.85f + 0.30f * u01_(rng_));   // 与树冠叶子真实尺寸一致（透视下自然随视角远近缩放）
        l.rot      = u01_(rng_) * kTwoPi;
        l.rotVel   = (u01_(rng_) - 0.5f) * 6.0f;          // ±3 rad/s 翻滚
        l.flutAmp  = 0.15f + 0.35f * u01_(rng_);         // 飘摆幅度（世界单位）
        l.flutFreq = 1.2f + 3.6f * u01_(rng_);
        l.phase    = u01_(rng_) * kTwoPi;
        l.threshold = u01_(rng_);
        l.birth    = simTime;
        l.settle   = -1.0f;
        l.alive    = true;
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
        inst_.push_back(0.0f);    inst_.push_back(1.0f);    inst_.push_back(0.0f);   // normal（billboard 分支不用）
        inst_.push_back(1.0f);    inst_.push_back(0.0f);    inst_.push_back(0.0f);   // tangent（billboard 分支不用）
        inst_.push_back(l.size * fade);
        inst_.push_back(l.rot);
        inst_.push_back(l.threshold);
    }
    glBindBuffer(GL_ARRAY_BUFFER, instVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(inst_.size() * sizeof(float)), inst_.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void FallingLeaves::update(float dt, float simTime, float windSpeed,
                           const glm::vec3& windDir, float groundY, float leafFactor) {
    if (!valid()) return;
    spawn(dt, simTime, windSpeed, windDir, leafFactor);

    const glm::vec3 perp = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), windDir));
    for (auto& l : leaves_) {
        if (!l.alive) continue;
        if (l.settle >= 0.0f) {
            l.settle += dt;
            if (l.settle >= kSettleDur) { l.alive = false; --active_; }
            continue;
        }
        // 阵风：与顶点着色器同一公式（0.8+0.2·sin），视觉上同一阵风
        const float gust = 0.8f + 0.2f * sinf(simTime * 0.35f + l.phase);
        const glm::vec3 windTarget = windDir * (windSpeed * kWindDrift * gust);
        // 水平：指数追风（0.5s 内跟上风速）；垂直：重力 - 二次阻力 -> 终端速度
        l.vel.x += (windTarget.x - l.vel.x) * kWindCatch * dt;
        l.vel.z += (windTarget.z - l.vel.z) * kWindCatch * dt;
        l.vel.y -= kGravity * dt;
        l.vel.y -= kDragQ * l.vel.y * std::fabs(l.vel.y) * dt;
        // 飘摆：垂直于风向的周期侧摆，幅度随风速加强（<=6 m/s 封顶）
        const float swayScale = 0.5f + 0.5f * std::min(windSpeed, 6.0f) / 6.0f;
        const float sway = l.flutAmp * sinf(simTime * l.flutFreq + l.phase) * swayScale;
        l.pos += (l.vel + perp * sway) * dt;
        l.rot  += l.rotVel * dt;
        // 落地：停在 y=地面，缩小淡出后回收
        if (l.pos.y <= groundY) {
            l.pos.y  = groundY;
            l.vel    = glm::vec3(l.vel.x * 0.4f, 0.0f, l.vel.z * 0.4f);
            l.settle = 0.0f;
        }
        if (simTime - l.birth > kMaxAge) { l.alive = false; --active_; }
    }
    uploadInstances();
}

void FallingLeaves::draw() const {
    if (!vao_ || active_ <= 0) return;
    glBindVertexArray(vao_);
    glDrawElementsInstanced(GL_TRIANGLES, indexCount_, GL_UNSIGNED_INT, nullptr, active_);
    glBindVertexArray(0);
}
