#pragma once
#include "GL.h"
#include "Shader.h"
#include <glm/glm.hpp>
#include <random>
#include <vector>

// ---------------------------------------------------------------------------
//  Snow：冬季降雪粒子（CPU 物理 + GPU 实例化 billboard）
//    - 只在冬季出现：强度由当前季节"冬季权重"驱动，其它季节自动为 0
//    - 雪花绕相机一侧的立方体区域生成，落地/飘出后回收重生
//    - 水平漂移跟随风速 windSpeed_（复用了落叶那套风的参数）
// ---------------------------------------------------------------------------
class Snow {
public:
    ~Snow();

    bool init(int maxFlakes = 3000);
    void reset(unsigned seed);

    // intensity: 0~1（冬季权重）；windSpeed/windDir 复用场景里的风
    // center: 生成区域中心（一般传相机注视点）
    void update(float dt, float intensity, float windSpeed,
                const glm::vec3& windDir, const glm::vec3& center);

    // 需要先 use 好 shader；内部负责混合状态与还原
    void draw(const Shader& shader, const glm::mat4& viewProj, const glm::mat4& view) const;

    int count() const { return active_; }

private:
    struct Flake {
        glm::vec3 pos{0.0f};
        float size = 0.06f;
        float speed = 1.0f;
        float phase = 0.0f;
        float sway = 1.0f;
        float alpha = 1.0f;
    };

    void respawn(Flake& f, const glm::vec3& center, bool anywhere);
    void upload() const;

    std::vector<Flake> flakes_;
    mutable std::vector<float> inst_;
    std::mt19937 rng_{2024u};
    std::uniform_real_distribution<float> u01_{0.0f, 1.0f};

    int    max_    = 0;
    int    active_ = 0;
    float  time_   = 0.0f;

    GLuint vao_ = 0, vbo_ = 0, ebo_ = 0, instVbo_ = 0;
};

