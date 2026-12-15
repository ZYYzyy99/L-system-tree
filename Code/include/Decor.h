#pragma once
#include "Mesh.h"
#include <array>
#include <glm/glm.hpp>
#include <vector>

// ---------------------------------------------------------------------------
//  Decor：地面环境点缀（随机石头 / 灌木 / 野花）
//    - 只在树根土壤圈之外的环形区撒点；同一 seed -> 同一套摆位（capture 可复现）
//    - 石头 = 带风化切面的岩石（3 种外形）；灌木 = 分枝 + 折叶网格（2 种疏密）；
//      野花 = 细茎 + 花瓣 + 花心（1 套通用网格）
//    - 全部走实例化：每实例 10 float（位置3 + 缩放/朝向4 + 种子/摇摆/色调3）
//    - 着色在 decor.frag 完成：程序化石纹/苔藓、季节叶色、积雪、雾、ACES，
//      与树干/草地走同一套色调映射，避免点缀"颜色跳出来"
// ---------------------------------------------------------------------------
struct DecorParams {
    int      rocks     = 48;      // 石头数量（0 = 关闭）
    int      shrubs    = 16;       // 灌木数量
    int      flowers   = 650;      // 野花数量
    float    radius    = 16.0f;    // 撒点外半径（米）
    float    rockScale     = 1.0f;    // 石头尺寸倍率
    float    soilRadius    = 0.0f;    // 树根土壤圈半径：圈内留空，避免点缀长在裸土上
    float    terrainRelief = 1.0f;    // 地形起伏倍率（用于贴合地面高度）
    unsigned seed          = 2026u;   // 撒点种子（Rescatter 换一个值即可整片重排）
};

struct GrassAnchor {
    glm::vec2 pos{0.0f};
    float     radius = 0.0f;
    int       kind   = 0;   // 0=石头 1=灌木 2=野花
};

class Decor {
public:
    void setSunDir(const glm::vec3& dir) { shadowSun_ = dir; }   // 阴影方向跟随场景太阳

    void build(const DecorParams& params);   // 重新撒点（确定性；网格只创建一次）
    void drawRocks() const;
    void drawShrubs() const;
    void drawFlowers() const;
    void drawShadows() const;                // 接地的软阴影贴片（石头 + 灌木，一次 draw）

    int  rockCount() const { return rockCount_; }
    int  shrubCount() const { return shrubCount_; }
    int  flowerCount() const { return flowerCount_; }
    bool empty() const { return rockCount_ + shrubCount_ + flowerCount_ == 0; }
    const std::vector<GrassAnchor>& grassAnchors() const { return grassAnchors_; }

private:
    std::array<Mesh, 3> rockMeshes_;    // 3 种岩石外形（同一套实例布局）
    std::array<Mesh, 2> shrubMeshes_;   // 2 种叶团疏密
    Mesh flowerMesh_;

    std::array<int, 3> rockInst_{};
    std::array<int, 2> shrubInst_{};
    int flowerInst_ = 0;

    // 接地阴影贴片：一次撒点后在 CPU 端把所有石头/灌木的贴片烘成一张静态网格
    // （贴片数量 = 石头数 + 灌木数，每颗 4 个顶点，一次 draw 画完）
    Mesh      shadowMesh_;
    glm::vec3 shadowSun_{0.5f, 0.8f, 0.4f};   // 太阳方向（由场景传入，决定影子朝哪儿拉长）

    int  rockCount_ = 0, shrubCount_ = 0, flowerCount_ = 0;
    bool meshesReady_ = false;          // 网格/实例缓冲只在首次 build 时创建
    std::vector<GrassAnchor> grassAnchors_;   // 石头/灌木/野花位置：供自然丛生草簇贴边生长
};