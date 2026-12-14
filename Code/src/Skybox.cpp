#include "Skybox.h"
#include "ProcTex.h"
#include <cstdio>

bool Skybox::create(int faceSize, const glm::vec3& sunDirection) {
    // 单位立方体 36 个顶点（天空盒不需要法线/UV）
    static const float kCube[] = {
        -1,-1,-1,  1,-1,-1,  1, 1,-1,   1, 1,-1, -1, 1,-1, -1,-1,-1,  // -Z
        -1,-1, 1,  1,-1, 1,  1, 1, 1,   1, 1, 1, -1, 1, 1, -1,-1, 1,  // +Z
        -1,-1,-1, -1,-1, 1, -1, 1, 1,  -1, 1, 1, -1, 1,-1, -1,-1,-1,  // -X
         1,-1,-1,  1,-1, 1,  1, 1, 1,   1, 1, 1,  1, 1,-1,  1,-1,-1,  // +X
        -1,-1,-1,  1,-1,-1,  1,-1, 1,   1,-1, 1, -1,-1, 1, -1,-1,-1,  // -Y
        -1, 1,-1,  1, 1,-1,  1, 1, 1,   1, 1, 1, -1, 1, 1, -1, 1,-1,  // +Y
    };

    std::vector<Vertex> verts;
    verts.reserve(36);
    for (int i = 0; i < 36; ++i) {
        Vertex v;
        v.position = glm::vec3(kCube[i * 3], kCube[i * 3 + 1], kCube[i * 3 + 2]);
        verts.push_back(v);
    }
    std::vector<uint32_t> idx(36);
    for (uint32_t i = 0; i < 36; ++i) idx[i] = i;
    mesh_.upload(verts, idx);

    // 程序化生成 6 个面
    const auto faces = proc::sky(faceSize, sunDirection);

    glGenTextures(1, &cubeTex_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubeTex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int i = 0; i < 6; ++i) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGBA8, faceSize, faceSize, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, faces[i].data());
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    return cubeTex_ != 0;
}

void Skybox::draw() const { mesh_.draw(); }

void Skybox::bindTexture(int unit) const {
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubeTex_);
}
