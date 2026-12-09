#include "Snow.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kTwoPi      = 6.2831853f;
constexpr float kVolumeXZ   = 30.0f;   // 生成区域水平半径
constexpr float kTopY       = 16.0f;   // 生成高度上限
constexpr float kFadeNear   = 12.0f;    // 距离淡入
constexpr float kFadeFar    = 42.0f;   // 距离淡出
} // namespace

Snow::~Snow() {
    if (instVbo_) glDeleteBuffers(1, &instVbo_);
    if (ebo_)     glDeleteBuffers(1, &ebo_);
    if (vbo_)     glDeleteBuffers(1, &vbo_);
    if (vao_)     glDeleteVertexArrays(1, &vao_);
}

bool Snow::init(int maxFlakes) {
    max_ = maxFlakes;
    flakes_.assign(max_, Flake{});
    inst_.reserve((size_t)max_ * 5);
    if (vao_ != 0) return true;

    // 单位四边形：顶点只给 2D 角点，billboard 展开在顶点着色器里做
    const float quad[4 * 2] = {
        -0.5f, -0.5f,
         0.5f, -0.5f,
         0.5f,  0.5f,
        -0.5f,  0.5f,
    };
    const GLuint idx[6] = {0, 1, 2, 0, 2, 3};

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);

    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (const void*)0);

    glGenBuffers(1, &ebo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(idx), idx, GL_STATIC_DRAW);

    // 实例属性：loc3 = 位置(3)，loc4 = 尺寸(1)，loc5 = 透明度(1)
    glGenBuffers(1, &instVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, instVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)max_ * 5 * sizeof(float)),
                 nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (const void*)0);
    glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                          (const void*)(3 * sizeof(float)));
    glVertexAttribDivisor(4, 1);
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                          (const void*)(4 * sizeof(float)));
    glVertexAttribDivisor(5, 1);

    glBindVertexArray(0);

    reset(2024u);
    return true;
}

void Snow::reset(unsigned seed) {
    rng_.seed(seed);
    active_ = 0;
    time_ = 0.0f;
    for (auto& f : flakes_) {
        f.pos = glm::vec3(0.0f, -100.0f, 0.0f);   // 藏到地下
        f.size = 0.16f + 0.16f * u01_(rng_);
        f.speed = 0.9f + 0.9f * u01_(rng_);
        f.phase = u01_(rng_) * kTwoPi;
        f.sway = 0.6f + 1.4f * u01_(rng_);
        f.alpha = 0.70f + 0.30f * u01_(rng_);
    }
}

void Snow::respawn(Flake& f, const glm::vec3& center, bool anywhere) {
    const float rx = (u01_(rng_) * 2.0f - 1.0f) * kVolumeXZ;
    const float rz = (u01_(rng_) * 2.0f - 1.0f) * kVolumeXZ;
    const float ry = anywhere ? (u01_(rng_) * kTopY)
                              : (kTopY * 0.85f + u01_(rng_) * kTopY * 0.15f);
    f.pos = glm::vec3(center.x + rx, ry, center.z + rz);
    f.size = 0.16f + 0.16f * u01_(rng_);
    f.speed = 0.9f + 0.9f * u01_(rng_);
    f.phase = u01_(rng_) * kTwoPi;
    f.sway = 0.6f + 1.4f * u01_(rng_);
}

void Snow::update(float dt, float intensity, float windSpeed,
                  const glm::vec3& windDir, const glm::vec3& center) {
    intensity = std::clamp(intensity, 0.0f, 1.0f);
    active_ = (int)(max_ * intensity + 0.5f);
    if (active_ <= 0) return;

    time_ += dt;                       // 摆动相位
    if (dt > 0.1f) dt = 0.1f;          // 首帧/卡顿保护

    const float windX = windDir.x * windSpeed * 0.55f;
    const float windZ = windDir.z * windSpeed * 0.55f;

    for (int i = 0; i < active_; ++i) {
        Flake& f = flakes_[i];
        if (f.pos.y < -20.0f) {        // 还没出生过
            respawn(f, center, true);
        }

        f.pos.y -= f.speed * dt;
        f.pos.x += (windX + std::sin(time_ * f.sway + f.phase) * 0.30f) * dt;
        f.pos.z += (windZ + std::cos(time_ * f.sway * 0.85f + f.phase) * 0.30f) * dt;

        // 落地 或 飘出生成区域 -> 回到顶部
        const bool below   = f.pos.y < 0.0f;
        const bool outside = std::fabs(f.pos.x - center.x) > kVolumeXZ * 1.2f ||
                             std::fabs(f.pos.z - center.z) > kVolumeXZ * 1.2f;
        if (below || outside) respawn(f, center, false);
    }
}

void Snow::upload() const {
    inst_.clear();
    inst_.reserve((size_t)active_ * 5);
    for (int i = 0; i < active_; ++i) {
        const Flake& f = flakes_[i];
        inst_.push_back(f.pos.x);
        inst_.push_back(f.pos.y);
        inst_.push_back(f.pos.z);
        inst_.push_back(f.size);
        inst_.push_back(f.alpha);
    }
    glBindBuffer(GL_ARRAY_BUFFER, instVbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(inst_.size() * sizeof(float)), inst_.data());
}

void Snow::draw(const Shader& shader, const glm::mat4& viewProj, const glm::mat4& view) const {
    if (active_ <= 0) return;

    upload();

    // 从视图矩阵取出相机的 right / up，用于 billboard 展开
    const glm::vec3 camRight(view[0][0], view[1][0], view[2][0]);
    const glm::vec3 camUp(view[0][1], view[1][1], view[2][1]);

    shader.set("uViewProj", viewProj);
    shader.set("uCamRight", camRight);
    shader.set("uCamUp", camUp);
    shader.set("uFadeNear", kFadeNear);
    shader.set("uFadeFar", kFadeFar);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    glBindVertexArray(vao_);
    glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, active_);
    glBindVertexArray(0);

    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}





