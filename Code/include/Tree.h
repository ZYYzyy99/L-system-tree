#pragma once
#include "LSystem.h"
#include "Mesh.h"
#include <glm/glm.hpp>
#include <string>

// ---------------------------------------------------------------------------
//  Tree：把 Skeleton 变成 GPU 网格
//    - 所有枝段合并成 1 个 Mesh（1 次 draw call）
//    - 叶子用实例化：十字双片 × N
// ---------------------------------------------------------------------------
class Tree {
public:
    void rebuild(const LSystemParams& p);

    void drawTrunk() const;
    void drawLeaves() const;

    int branchCount() const { return (int)skel_.branches.size(); }
    int leafCount() const { return (int)skel_.leaves.size(); }
    const std::vector<LeafSite>& leafSites() const { return skel_.leaves; }   // 落叶出生点采样用
    glm::vec3 center() const { return skel_.center(); }
    float radius() const { return skel_.radius(); }
    float height() const { return skel_.boundsMax.y; }   // 树顶高度（风摆幅按高度衰减用）
    glm::vec3 crownCenter() const { return crownCenter_; }
    float crownRadius() const { return crownRadius_; }
    float crownRadiusXZ() const { return crownRadiusXZ_; }
    const std::string& grammar() const { return grammar_; }

private:
    void buildTrunk(const std::vector<Segment>& segs, int sides, bool refined, float rootFlare, unsigned seed);
    void buildLeaves(const std::vector<LeafSite>& leaves, bool refined);

    LSystem   lsys_;
    Skeleton  skel_;
    Mesh      trunkMesh_;
    Mesh      leafMesh_;
    glm::vec3 crownCenter_{0.0f, 2.0f, 0.0f};
    float     crownRadius_   = 1.0f;
    float     crownRadiusXZ_ = 1.0f;
    std::string grammar_;
};
