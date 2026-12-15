#pragma once
#include "GL.h"
#include "LSystem.h"
#include <glm/glm.hpp>
#include <random>
#include <vector>

// ---------------------------------------------------------------------------
//  FallingLeaves：随风飘落的落叶 + 秋季落地实体堆积层（CPU 物理 + GPU 实例化）
//    - 空中落叶：重力 + 二次空气阻力 + 水平风场追赶 + 飘摆 + 翻滚（uFalling=1 billboard）
//    - 实体堆积：秋季落叶落地后不再消失，而是平贴起伏地形法线保留在 settled_ 池中，
//      通过 64x64 累积高度网格逐层叠高形成真实的实体落叶层（uFalling=2 贴地渲染）
// ---------------------------------------------------------------------------

struct FallingLeaf {
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    float size      = 0.28f;
    float rot       = 0.0f;
    float rotVel    = 0.0f;
    float flutAmp   = 0.0f;
    float flutFreq  = 0.0f;
    float phase     = 0.0f;
    float threshold = 0.0f;
    float birth     = 0.0f;
    float settle    = -1.0f;   // 非秋季短暂停留淡出计时
    bool  alive     = false;
};

struct SettledLeaf {
    glm::vec3 pos{0.0f};       // 世界坐标（贴合地形 + 堆积厚度）
    glm::vec3 normal{0, 1, 0}; // 略带随机微倾角的地表法线
    glm::vec3 tangent{1, 0, 0};
    float     size      = 0.26f;
    float     yaw       = 0.0f;
    float     threshold = 0.0f;
    float     pileLift  = 0.012f; // 相对地表的堆积抬高，换地形起伏时用于重新贴地
    float     tiltX     = 0.0f;   // 随机法线微倾角，避免重贴地后失去蓬松感
    float     tiltZ     = 0.0f;
};

class FallingLeaves {
public:
    ~FallingLeaves();

    bool init(const std::vector<LeafSite>* canopy);
    void reset(unsigned seed);
    void clearSettled();
    void resnapSettled(float terrainRelief);

    // autumnWeight > 0.12 时自动开启秋季落叶并落地保留堆积；积雪深或回春自动清理堆积层
    void update(float dt, float simTime, float windSpeed, const glm::vec3& windDir,
                float terrainRelief = 1.0f, float autumnWeight = 0.0f, float snowCover = 0.0f);

    void draw() const;          // 空中飘落（uFalling = 1）
    void drawSettled() const;   // 地面堆积（uFalling = 2）
    bool valid() const { return vao_ != 0; }
    int  count() const { return active_; }
    int  settledCount() const { return (int)settled_.size(); }

private:
    void spawn(float dt, float simTime, float windSpeed, const glm::vec3& windDir, float autumnWeight);
    void addSettled(const FallingLeaf& l, float terrainRelief);
    void uploadInstances();
    void uploadSettled();

    const std::vector<LeafSite>* canopy_ = nullptr;
    std::vector<FallingLeaf> leaves_;
    std::vector<float>       inst_;
    std::vector<SettledLeaf> settled_;
    std::vector<float>       settledInst_;
    std::vector<float>       pileGrid_;     // 64x64 局部堆积厚度网格（[-14m, +14m]）
    size_t                   settledNext_ = 0;
    bool                     settledDirty_ = false;

    std::mt19937 rng_{1234u};
    std::uniform_real_distribution<float> u01_{0.0f, 1.0f};
    float  spawnAcc_ = 0.0f;
    int    active_   = 0;
    size_t next_     = 0;

    GLuint vao_ = 0, vbo_ = 0, ebo_ = 0, instVbo_ = 0;
    GLuint settledVao_ = 0, settledInstVbo_ = 0;
    GLsizei indexCount_ = 0;
};
