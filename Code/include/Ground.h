#pragma once
#include "Mesh.h"
#include "Texture.h"

// ---------------------------------------------------------------------------
//  地面：一个大平面 + 可平铺草地贴图
// ---------------------------------------------------------------------------
class Ground {
public:
    bool create(float halfSize, float metersPerTile);
    void draw() const;
    void bindTexture(int unit) const;

private:
    Mesh    mesh_;
    Texture texture_;
};
