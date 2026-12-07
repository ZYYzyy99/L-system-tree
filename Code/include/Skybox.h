#pragma once
#include "GL.h"
#include "Mesh.h"
#include "Texture.h"
#include <glm/glm.hpp>
#include <array>
#include <vector>

// ---------------------------------------------------------------------------
//  天空盒：立方体贴图 + 单位立方体
// ---------------------------------------------------------------------------
class Skybox {
public:
    bool create(int faceSize, const glm::vec3& sunDirection);
    void draw() const;
    void bindTexture(int unit) const;

private:
    Mesh    mesh_;
    GLuint  cubeTex_ = 0;
};
