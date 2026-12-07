#pragma once
#include "GL.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

struct Vertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
};

struct InstanceAttrib { int location; int components; };

// ---------------------------------------------------------------------------
//  Mesh：VAO + VBO + EBO，支持静态网格和实例数据
// ---------------------------------------------------------------------------
class Mesh {
public:
    Mesh() = default;
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
    void uploadInstances(const std::vector<float>& data, const std::vector<InstanceAttrib>& attribs,
                         int instanceCount);

    void draw(GLenum mode = GL_TRIANGLES) const;
    void drawInstanced(int instanceCount, GLenum mode = GL_TRIANGLES) const;

private:
    GLuint vao_ = 0, vbo_ = 0, ebo_ = 0, instanceVbo_ = 0;
    GLsizei indexCount_ = 0;
};
