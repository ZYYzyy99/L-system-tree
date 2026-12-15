#pragma once
#include "Mesh.h"
#include "Texture.h"
#include <glm/glm.hpp>

// ---------------------------------------------------------------------------
//  Ground：基于 FBM 噪声的自然起伏地形网格（主树根圈平缓贴地，中近景缓丘，远景连绵山丘）
//    - 静态 heightAt / normalAt 供树根、草簇、岩石、灌木、野花、阴影与落叶统一贴地查询
// ---------------------------------------------------------------------------
class Ground {
public:
    static float     heightAt(float x, float z, float relief = 1.0f);
    static glm::vec3 normalAt(float x, float z, float relief = 1.0f);

    bool create(float halfSize, float metersPerTile, float relief = 1.0f);
    void rebuildMesh(float relief);
    void draw() const;
    void bindTexture(int unit) const;

private:
    Mesh    mesh_;
    Texture texture_;
    float   halfSize_      = 180.0f;
    float   metersPerTile_ = 4.0f;
};
