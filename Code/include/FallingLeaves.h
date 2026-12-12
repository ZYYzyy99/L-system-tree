#pragma once
#include "GL.h"
#include "LSystem.h"
#include <glm/glm.hpp>
#include <random>
#include <vector>

// ---------------------------------------------------------------------------
//  FallingLeaves：随风飘落的落叶（CPU 物理粒子）
//    - 落叶量 = kSpawnRate × 风速（0 风不落）
//    - 下落物理：重力 + 二次空气阻力（终端速度）+ 水平风场追赶 + 飘摆 + 翻滚
//    - 出生点采样自树冠真实叶片位置（LeafSite），渲染复用 leafShader 的
//      实例属性布局（loc 3~8），只挂 uFalling=1 走 billboard 分支
// ---------------------------------------------------------------------------

// 一片正在飘落的叶子
struct FallingLeaf {
    glm::vec3 pos{0.0f};       // 世界坐标（每帧由物理积分更新）
    glm::vec3 vel{0.0f};       // 速度
    float size      = 0.28f;   // 叶宽（来自来源叶片）
    float rot       = 0.0f;    // 绕视线轴翻滚角（填入 aInstRot）
    float rotVel    = 0.0f;    // 翻滚角速度
    float flutAmp   = 0.0f;    // 飘摆幅度
    float flutFreq  = 0.0f;    // 飘摆频率
    float phase     = 0.0f;    // 随机相位（阵风/飘摆共用锚点）
    float threshold = 0.0f;    // [0,1) 随机阈值：leaf.frag 作色相抖动种子
    float birth     = 0.0f;    // 出生时的模拟时间
    float settle    = -1.0f;   // >=0：已落地进入缩小淡出阶段（秒数）
    bool  alive     = false;
};

class FallingLeaves {
public:
    ~FallingLeaves();

    // canopy：树冠叶片位置来源（指向 Tree 的骨架向量，重建后仍有效）
    bool init(const std::vector<LeafSite>* canopy);
    // 清空并重设随机种子：interactive 随机、capture 用固定种子保证可复现
    void reset(unsigned seed);

    // 每帧推进物理（windSpeed<=0 停止生成，已落的继续落完）
    void update(float dt, float simTime, float windSpeed, const glm::vec3& windDir, float groundY, float leafFactor = 1.0f);   // leafFactor：落叶强度倍率（0~1，冬季传 0 则不生成新落叶）

    // 需先绑定 leafShader_ 且已 set uFalling=1 / uLeafDensity=1（落叶不受季节密度裁剪）
    void draw() const;
    bool valid() const { return vao_ != 0; }
    int  count() const { return active_; }

private:
    void spawn(float dt, float simTime, float windSpeed, const glm::vec3& windDir, float leafFactor);
    void uploadInstances();

    const std::vector<LeafSite>* canopy_ = nullptr;
    std::vector<FallingLeaf> leaves_;      // 固定容量环形池
    std::vector<float>       inst_;        // 每叶 12 个 float（实例数据缓存）
    std::mt19937 rng_{1234u};
    std::uniform_real_distribution<float> u01_{0.0f, 1.0f};
    float  spawnAcc_ = 0.0f;               // 生成配额（每秒 kSpawnRate×风速 片）
    int    active_   = 0;
    size_t next_     = 0;                  // 环形回收指针

    GLuint vao_ = 0, vbo_ = 0, ebo_ = 0, instVbo_ = 0;
    GLsizei indexCount_ = 0;
};
