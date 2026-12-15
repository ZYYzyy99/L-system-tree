#include "Rain.h"
#include "Ground.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kBoxHalfXZ = 12.5f;   // 降雨围绕注视点的水平半边长（米），紧凑包裹让雨帘更绵密
constexpr float kBoxTopY   = 12.5f;   // 出生高度（米）
} // namespace

Rain::~Rain() {
    if (splashInstVbo_) glDeleteBuffers(1, &splashInstVbo_);
    if (splashVao_)     glDeleteVertexArrays(1, &splashVao_);
    if (dropInstVbo_)   glDeleteBuffers(1, &dropInstVbo_);
    if (dropEbo_)       glDeleteBuffers(1, &dropEbo_);
    if (dropVbo_)       glDeleteBuffers(1, &dropVbo_);
    if (dropVao_)       glDeleteVertexArrays(1, &dropVao_);
}

bool Rain::init(int maxDrops, int maxSplashes) {
    maxDrops_    = std::max(maxDrops, 0);
    maxSplashes_ = std::max(maxSplashes, 0);
    drops_.resize((size_t)maxDrops_);
    splashes_.assign((size_t)maxSplashes_, Splash{});
    dropInst_.reserve((size_t)maxDrops_ * 7);
    splashInst_.reserve((size_t)maxSplashes_ * 9);
    if (dropVao_ != 0) return true;

    // 共享单位四边形：corner.xy ∈ [-0.5, 0.5], uv ∈ [0, 1]
    const float quad[4 * 4] = {
        -0.5f, -0.5f, 0.0f, 0.0f,
         0.5f, -0.5f, 1.0f, 0.0f,
         0.5f,  0.5f, 1.0f, 1.0f,
        -0.5f,  0.5f, 0.0f, 1.0f,
    };
    const GLuint idx[6] = {0, 1, 2, 0, 2, 3};

    glGenBuffers(1, &dropVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, dropVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);

    glGenBuffers(1, &dropEbo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, dropEbo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(idx), idx, GL_STATIC_DRAW);

    auto bindQuad = [&]() {
        glBindBuffer(GL_ARRAY_BUFFER, dropVbo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, dropEbo_);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (const void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (const void*)(2 * sizeof(float)));
    };

    // ① 雨丝 VAO（loc2 pos vec3, loc3 params vec4(len, width, alpha, seed)）
    glGenVertexArrays(1, &dropVao_);
    glBindVertexArray(dropVao_);
    bindQuad();
    glGenBuffers(1, &dropInstVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, dropInstVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)maxDrops_ * 7 * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (const void*)0);
    glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (const void*)(3 * sizeof(float)));
    glVertexAttribDivisor(3, 1);

    // ② 地面水花涟漪 VAO（loc2 pos vec3, loc3 normal vec3, loc4 params vec3(progress, maxRad, alpha)）
    glGenVertexArrays(1, &splashVao_);
    glBindVertexArray(splashVao_);
    bindQuad();
    glGenBuffers(1, &splashInstVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, splashInstVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)maxSplashes_ * 9 * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (const void*)0);
    glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (const void*)(3 * sizeof(float)));
    glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (const void*)(6 * sizeof(float)));
    glVertexAttribDivisor(4, 1);

    glBindVertexArray(0);
    reset(4242u);
    return true;
}

void Rain::reset(unsigned seed) {
    rng_.seed(seed);
    for (auto& d : drops_) respawnDrop(d, glm::vec3(0.0f), 1.0f, true);
    for (auto& s : splashes_) s.alive = false;
    activeDrops_ = 0;
    activeSplashes_ = 0;
    splashNext_ = 0;
}

void Rain::respawnDrop(Drop& d, const glm::vec3& center, float terrainRelief, bool anywhere) {
    const float rx = (u01_(rng_) * 2.0f - 1.0f) * kBoxHalfXZ;
    const float rz = (u01_(rng_) * 2.0f - 1.0f) * kBoxHalfXZ;
    const float x = center.x + rx;
    const float z = center.z + rz;
    const float gy = Ground::heightAt(x, z, terrainRelief);
    const float y = anywhere ? (gy + u01_(rng_) * kBoxTopY) : (gy + kBoxTopY * (0.85f + 0.25f * u01_(rng_)));
    d.pos    = glm::vec3(x, y, z);
    d.length = 0.36f + 0.38f * u01_(rng_);
    d.width  = 0.008f + 0.006f * u01_(rng_);
    d.speed  = 13.5f + 5.0f * u01_(rng_);
    d.alpha  = 0.24f + 0.30f * u01_(rng_);
    d.seed   = u01_(rng_);
}

void Rain::spawnSplash(float x, float z, float terrainRelief, float intensity) {
    if (maxSplashes_ <= 0) return;
    Splash& s = splashes_[splashNext_];
    splashNext_ = (splashNext_ + 1) % (size_t)maxSplashes_;
    const float gy = Ground::heightAt(x, z, terrainRelief);
    s.pos    = glm::vec3(x, gy + 0.022f, z);
    s.normal = Ground::normalAt(x, z, terrainRelief);
    s.age    = 0.0f;
    s.life   = 0.22f + 0.14f * u01_(rng_);
    s.maxRad = 0.10f + 0.10f * u01_(rng_);
    s.alpha  = (0.28f + 0.24f * u01_(rng_)) * std::clamp(intensity, 0.35f, 1.0f);
    s.alive  = true;
}

void Rain::update(float dt, float intensity, float windSpeed,
                  const glm::vec3& windDir, const glm::vec3& center, float terrainRelief) {
    dt = std::clamp(dt, 0.0f, 0.08f);
    intensity = std::clamp(intensity, 0.0f, 1.0f);
    activeDrops_ = (int)std::lround((float)maxDrops_ * intensity);

    const glm::vec3 horizVel = windDir * (windSpeed * 0.98f);

    for (int i = 0; i < activeDrops_; ++i) {
        Drop& d = drops_[i];
        d.pos.x += horizVel.x * dt;
        d.pos.z += horizVel.z * dt;
        d.pos.y -= d.speed * dt;

        // 超出水平包裹盒时折回注视点附近
        if (d.pos.x < center.x - kBoxHalfXZ) d.pos.x += 2.0f * kBoxHalfXZ;
        else if (d.pos.x > center.x + kBoxHalfXZ) d.pos.x -= 2.0f * kBoxHalfXZ;
        if (d.pos.z < center.z - kBoxHalfXZ) d.pos.z += 2.0f * kBoxHalfXZ;
        else if (d.pos.z > center.z + kBoxHalfXZ) d.pos.z -= 2.0f * kBoxHalfXZ;

        const float gy = Ground::heightAt(d.pos.x, d.pos.z, terrainRelief);
        if (d.pos.y <= gy) {
            if (u01_(rng_) < 0.35f) spawnSplash(d.pos.x, d.pos.z, terrainRelief, intensity);
            respawnDrop(d, center, terrainRelief, false);
        }
    }

    activeSplashes_ = 0;
    for (auto& s : splashes_) {
        if (!s.alive) continue;
        s.age += dt;
        if (s.age >= s.life) { s.alive = false; continue; }
        ++activeSplashes_;
    }

    upload();
}

void Rain::upload() const {
    dropInst_.clear();
    dropInst_.reserve((size_t)activeDrops_ * 7);
    for (int i = 0; i < activeDrops_; ++i) {
        const Drop& d = drops_[i];
        dropInst_.push_back(d.pos.x); dropInst_.push_back(d.pos.y); dropInst_.push_back(d.pos.z);
        dropInst_.push_back(d.length); dropInst_.push_back(d.width);
        dropInst_.push_back(d.alpha);  dropInst_.push_back(d.seed);
    }
    glBindBuffer(GL_ARRAY_BUFFER, dropInstVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(dropInst_.size() * sizeof(float)), dropInst_.data(), GL_DYNAMIC_DRAW);

    splashInst_.clear();
    splashInst_.reserve((size_t)activeSplashes_ * 9);
    for (const auto& s : splashes_) {
        if (!s.alive) continue;
        splashInst_.push_back(s.pos.x);    splashInst_.push_back(s.pos.y);    splashInst_.push_back(s.pos.z);
        splashInst_.push_back(s.normal.x); splashInst_.push_back(s.normal.y); splashInst_.push_back(s.normal.z);
        splashInst_.push_back(std::clamp(s.age / std::max(s.life, 1e-4f), 0.0f, 1.0f));
        splashInst_.push_back(s.maxRad);
        splashInst_.push_back(s.alpha);
    }
    glBindBuffer(GL_ARRAY_BUFFER, splashInstVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(splashInst_.size() * sizeof(float)), splashInst_.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Rain::drawDrops(const Shader& shader, const glm::mat4& viewProj,
                     const glm::vec3& camPos, const glm::vec3& rainVelDir,
                     const glm::vec3& color) const {
    if (!dropVao_ || activeDrops_ <= 0) return;

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    shader.use();
    shader.set("uViewProj", viewProj);
    shader.set("uCamPos", camPos);
    shader.set("uVelDir", glm::normalize(rainVelDir));
    shader.set("uColor", color);

    glBindVertexArray(dropVao_);
    glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, activeDrops_);
    glBindVertexArray(0);

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

void Rain::drawSplashes(const Shader& shader, const glm::mat4& viewProj,
                        const glm::vec3& color) const {
    if (!splashVao_ || activeSplashes_ <= 0) return;

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    shader.use();
    shader.set("uViewProj", viewProj);
    shader.set("uColor", color);

    glBindVertexArray(splashVao_);
    glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, activeSplashes_);
    glBindVertexArray(0);

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}
