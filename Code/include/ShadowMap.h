#pragma once
#include "GL.h"
#include <glm/glm.hpp>

// ---------------------------------------------------------------------------
//  Shadow Map：一张深度纹理 + 一个 FBO
//    1) 从太阳视角渲染场景深度
//    2) 主渲染时比较深度，判定遮挡
// ---------------------------------------------------------------------------
class ShadowMap {
public:
    bool create(int size);
    void bindForWriting() const;
    void bindTexture(int unit) const;

    // halfExtent：正交框的半边长（米）。阴影需要覆盖"树 + 地面点缀"，
    // 所以由调用方按场景范围算好后传进来，而不是只按树冠半径。
    glm::mat4 lightMatrix(const glm::vec3& center, float halfExtent, const glm::vec3& lightDir) const;

    int size() const { return size_; }

private:
    GLuint fbo_ = 0;
    GLuint depthTex_ = 0;
    int    size_ = 2048;
};
