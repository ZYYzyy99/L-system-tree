#pragma once
#include "Mesh.h"
#include "Tree.h"
#include <array>
#include <glm/glm.hpp>
#include <vector>

// ---------------------------------------------------------------------------
//  ForestParams：外围自然林地生成参数（UI Environment 面板可实时调节）
// ---------------------------------------------------------------------------
struct ForestParams {
    int      count         = 30;     // 周边树木数量（0~60）
    float    innerRadius   = 8.5f;   // 围绕主树的林间空地半径（米），保证主树不被遮挡
    float    outerRadius   = 26.5f;  // 森林外缘半径（米），让中远景树群层次分明且不没入浓雾
    float    minScale      = 0.58f;  // 最小树木缩放
    float    maxScale      = 1.32f;  // 最大树木缩放
    unsigned seed          = 7771u;  // 确定性随机种子
    float    terrainRelief = 1.0f;   // 地形起伏倍率（与 Ground::heightAt 同步）
};

struct ForestInstance {
    int       proto       = 0;       // 原型索引 [0..4]
    glm::vec3 pos{0.0f};             // 树根贴地世界坐标
    float     yawRad      = 0.0f;    // 绕 Y 轴随机朝向
    float     scaleXZ     = 1.0f;    // 水平冠幅缩放
    float     scaleY      = 1.0f;    // 树高缩放
    glm::mat4 model{1.0f};           // 缓存模型矩阵 T * Ry * S
    glm::vec3 leafTintMul{1.0f};     // 单棵树叶色微调（秋季红/金/赭层次、夏季翠绿深浅）
    glm::vec3 barkTintMul{1.0f};     // 单棵树树皮明暗微调
    glm::vec3 crownCenter{0.0f};     // 世界空间树冠球心（Bent Normal / Crown AO）
    float     crownRadius   = 1.0f;  // 世界空间树冠球半径
    float     crownRadiusXZ = 1.0f;  // 世界空间树冠水平半径
    float     height        = 4.0f;  // 局部树高（风摆归一化用）
    float     rootRadius    = 0.14f; // 树干根部半径（根际吸湿加深用）
};

// ---------------------------------------------------------------------------
//  Forest：程序化多树种林地
//    - 预生成 5 种不同形态（高挑、阔冠、自然偏枝、幼树、大乔木）的 L-system 树原型
//    - 蓝噪声风格最小间距撒点，自动避让主树空地与默认相机视线走廊
//    - 每棵树具备独立高度/冠幅/朝向/叶色/树皮色差，并随地形起伏实时贴地
//    - 附带贴合地形起伏的树冠接地软阴影网格（复用 decorShadowShader）
// ---------------------------------------------------------------------------
class Forest {
public:
    static constexpr int kPrototypeCount = 5;

    void build(const ForestParams& p);
    void resnapTerrain(float terrainRelief);

    bool empty() const { return instances_.empty(); }
    int  treeCount() const { return (int)instances_.size(); }
    int  totalBranchCount() const { return totalBranches_; }
    int  totalLeafCount() const { return totalLeaves_; }

    const Tree& prototype(int idx) const { return prototypes_[idx]; }
    const std::vector<ForestInstance>& instances() const { return instances_; }
    void drawShadows() const { shadowMesh_.draw(); }

private:
    void ensurePrototypes(unsigned seed);
    void updateInstanceTransform(ForestInstance& inst, float terrainRelief);
    void rebuildShadows(float terrainRelief);

    std::array<Tree, kPrototypeCount> prototypes_;
    bool     prototypesReady_ = false;
    unsigned protoSeed_       = 0u;

    std::vector<ForestInstance> instances_;
    Mesh shadowMesh_;
    int  totalBranches_ = 0;
    int  totalLeaves_   = 0;
};
