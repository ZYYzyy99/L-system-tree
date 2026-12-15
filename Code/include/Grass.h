#pragma once
#include "Decor.h"
#include "Mesh.h"
#include <glm/glm.hpp>
#include <vector>

// ---------------------------------------------------------------------------
//  Grass：自然丛生草簇 + 可选土壤圈草地（实例化草叶）
//    - 默认无土壤圈时：围绕树根缝隙、岩石脚下、灌木基部、野花丛与草地斑块自然丛生
//    - 开启 soilRadius>0.43 时：同步在土壤圈内生成环形草地
//    - 单叶 = 1 个四边形实例：静态 loc0 aCorner / loc1 aNormal / loc2 aUV；
//      实例 loc3 aInstPos vec3、loc4 aInstParams vec4(h, w, seed, lean)
// ---------------------------------------------------------------------------
class Grass {
public:
    bool build(float soilRadius, float maxHeight, int density, unsigned seed,
               bool naturalMeadow = false,
               const std::vector<GrassAnchor>& anchors = {},
               float terrainRelief = 1.0f);
    void drawInstanced() const { if (count_ > 0) mesh_.drawInstanced(count_); }
    bool empty() const { return count_ <= 0; }
    int  count() const { return count_; }

private:
    Mesh mesh_;
    int  count_ = 0;
};
