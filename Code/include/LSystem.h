#pragma once
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
//  可调参数
// ---------------------------------------------------------------------------
struct LSystemParams {
    bool     sakura = false;
    int      iterations  = 6;      // 迭代次数（3^n 增长，别超过 9）
    float    angleDeg    = 25.0f;  // 分叉角
    float    lengthScale = 0.75f;  // 每画一段，长度乘它
    float    radiusScale = 0.70f;  // 每画一段，半径乘它
    float    trunkLength = 2.0f;
    float    trunkRadius = 0.12f;
    float    trunkThickness = 1.0f;  // 树干粗细倍率（1.0 = 原样）；UI 滑块 0.5~2.0
    float    tropism     = 0.10f;  // 向上生长的倾向
    float    leafSize    = 0.28f;
    unsigned seed        = 1234u;
    bool     improvedSkeleton = true; // 保留原版，方便同种子对比
    float    firstBranchHeight = 0.90f;
    float    crownSpread = 1.65f;      // 主枝相对细枝的展开角倍率
    bool     branchHierarchy = true;  // 关闭时保留第1步的尺寸规则
    float    trunkStrength = 1.50f;   // 主干基础半径倍率
    float    segmentTaper = 0.84f;    // 同一侧枝沿途的半径缩放
    float    childRadiusScale = 0.65f;
    float    primaryLengthScale = 1.15f;
    float    childLengthScale = 0.78f;
    float    branchInternodeScale = 0.90f;
    bool     distributedLeaves = true;
    float    leavesPerMeter = 65.0f;
    float    leafBearingRadius = 0.045f;
    bool     refinedMesh = true;
    float    rootFlare = 0.65f;

    int generationStage() const {
        if (!improvedSkeleton) return 0;
        if (!branchHierarchy) return 1;
        if (!distributedLeaves) return 2;
        return refinedMesh ? 4 : 3;
    }

    void setGenerationStage(int stage) {
        improvedSkeleton = stage >= 1;
        branchHierarchy = stage >= 2;
        distributedLeaves = stage >= 3;
        refinedMesh = stage >= 4;
    }
};

// ---------------------------------------------------------------------------
//  一段枝干
// ---------------------------------------------------------------------------
struct Segment {
    glm::vec3 a{0.0f};            // 起点
    glm::vec3 b{0.0f};            // 终点
    glm::vec3 ref{1.0f, 0.0f, 0.0f}; // 与 a->b 垂直的参考向量（阶段3 建圆柱用）
    float     r0 = 0.0f;          // 起点半径
    float     r1 = 0.0f;          // 终点半径
    float     v0 = 0.0f;          // 纹理 v 起点（沿枝条累积长度，单位米）
    float     v1 = 0.0f;          // 纹理 v 终点
    int       depth = 0;          // 分叉层级
    int       parent = -1;        // 连接到哪一段枝条；根段为 -1
};

// ---------------------------------------------------------------------------
//  一片叶子
// ---------------------------------------------------------------------------
struct LeafSite {
    glm::vec3 attachment{0.0f}; // 细枝上的着生点，花梗从这里长出
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec3 tangent{1.0f, 0.0f, 0.0f};
    float     size = 0.3f;
    float     cut = 0.0f;         // 0~1 随机数，阶段7 落叶用
    float     rotation = -1.0f;   // 负数沿用原版实例旋转
};

// ---------------------------------------------------------------------------
//  一棵树的骨架（纯 CPU 数据，不含任何 OpenGL）
// ---------------------------------------------------------------------------
struct Skeleton {
    std::vector<Segment>  branches;
    std::vector<LeafSite> leaves;
    glm::vec3 boundsMin{0.0f};
    glm::vec3 boundsMax{0.0f};

    void computeBounds();
    glm::vec3 center() const { return (boundsMin + boundsMax) * 0.5f; }
    float radius() const;
};

// ---------------------------------------------------------------------------
//  随机三维 L-system
// ---------------------------------------------------------------------------
class LSystem {
public:
    void        buildRules(const LSystemParams& p);
    std::string expand(const LSystemParams& p) const;
    Skeleton    interpret(const LSystemParams& p, const std::string& program) const;
    Skeleton    generate(const LSystemParams& p);

    const std::string& grammarText() const { return grammarText_; }

private:
    std::string axiom_ = "A";
    std::map<char, std::vector<std::string>> rules_;
    std::string grammarText_;
};
