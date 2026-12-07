#include "Mesh.h"
#include <cstddef>

Mesh::~Mesh() {
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (instanceVbo_) glDeleteBuffers(1, &instanceVbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

void Mesh::upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    if (!vao_) glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);

    if (!vbo_) glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vertices.size() * sizeof(Vertex)), vertices.data(), GL_STATIC_DRAW);

    const GLsizei stride = sizeof(Vertex);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)offsetof(Vertex, position));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (const void*)offsetof(Vertex, uv));

    if (!ebo_) glGenBuffers(1, &ebo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(indices.size() * sizeof(uint32_t)),
                 indices.data(), GL_STATIC_DRAW);

    glBindVertexArray(0);
    indexCount_ = (GLsizei)indices.size();
}

void Mesh::uploadInstances(const std::vector<float>& data, const std::vector<InstanceAttrib>& attribs,
                           int instanceCount) {
    (void)instanceCount;
    if (!vao_) glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);

    if (!instanceVbo_) glGenBuffers(1, &instanceVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(data.size() * sizeof(float)), data.data(), GL_DYNAMIC_DRAW);

    int floatsPerInstance = 0;
    for (auto& a : attribs) floatsPerInstance += a.components;
    const GLsizei stride = floatsPerInstance * sizeof(float);

    int offsetFloats = 0;
    for (auto& a : attribs) {
        glEnableVertexAttribArray((GLuint)a.location);
        glVertexAttribPointer((GLuint)a.location, a.components, GL_FLOAT, GL_FALSE, stride,
                              (const void*)(size_t)(offsetFloats * sizeof(float)));
        glVertexAttribDivisor((GLuint)a.location, 1);
        offsetFloats += a.components;
    }
    glBindVertexArray(0);
}

void Mesh::draw(GLenum mode) const {
    if (!vao_ || indexCount_ == 0) return;
    glBindVertexArray(vao_);
    glDrawElements(mode, indexCount_, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void Mesh::drawInstanced(int instanceCount, GLenum mode) const {
    if (!vao_ || indexCount_ == 0 || instanceCount <= 0) return;
    glBindVertexArray(vao_);
    glDrawElementsInstanced(mode, indexCount_, GL_UNSIGNED_INT, nullptr, instanceCount);
    glBindVertexArray(0);
}
