#pragma once
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
//  可调参数
// ---------------------------------------------------------------------------
struct LSystemParams {
    int      iterations  = 6;      // 迭代次数（3^n 增长，别超过 9）
    float    angleDeg    = 25.0f;  // 分叉角
    float    lengthScale = 0.75f;  // 每画一段，长度乘它
    float    radiusScale = 0.70f;  // 每画一段，半径乘它
    float    trunkLength = 2.0f;
    float    trunkRadius = 0.12f;
    float    tropism     = 0.10f;  // 向上生长的倾向
    float    leafSize    = 0.28f;
    unsigned seed        = 1234u;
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
};

// ---------------------------------------------------------------------------
//  一片叶子
// ---------------------------------------------------------------------------
struct LeafSite {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec3 tangent{1.0f, 0.0f, 0.0f};
    float     size = 0.3f;
    float     cut = 0.0f;         // 0~1 随机数，阶段7 落叶用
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




