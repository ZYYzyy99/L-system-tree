#pragma once
#include "Mesh.h"
#include "Texture.h"
#include <glm/glm.hpp>

// ---------------------------------------------------------------------------
//  Grass：树根土壤圈上的草（实例化草叶）
//    - 只在土壤圈内的环形区生成（[0.38, soilRadius]），高度随机、颜色随机
//    - 单叶 = 1 个四边形实例：静态 loc0 aCorner / loc1 aNormal / loc2 aUV；
//      实例 loc3 aInstPos vec3、loc4 aInstParams vec4(h, w, seed, lean)
//    - 顶点着色器做尖端收窄 + 随机方向弯垂 + 风摆（相机水平面向，叶保持直立）
//    - 额外烘一张轻量接触阴影贴图（每丛一个软斑），给地面/草根补"接地感"，
//      不额外跑 shadow pass，避免 4K 阴影图重复绘制几千片草
// ---------------------------------------------------------------------------
class Grass {
public:
    // soilRadius>0.43 且 density>0 时才生成；seed 固定保证 capture 可复现
    bool build(float soilRadius, float maxHeight, int density, unsigned seed);
    void drawInstanced() const { if (count_ > 0) mesh_.drawInstanced(count_); }
    void bindContactShadow(int unit) const { contactShadow_.bind(unit); }
    bool empty() const { return count_ <= 0; }
    int  count() const { return count_; }

private:
    Mesh    mesh_;
    Texture contactShadow_;   // R = 草丛接触阴影（0=无，1=最深）
    int     count_ = 0;
};
