#pragma once
#include "GL.h"
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>

// ---------------------------------------------------------------------------
//  GLSL 程序封装：编译、链接、uniform 位置缓存
// ---------------------------------------------------------------------------
class Shader {
public:
    Shader() = default;
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    bool loadFromFile(const std::string& vsPath, const std::string& fsPath, const std::string& name);
    bool build(const std::string& vsSrc, const std::string& fsSrc, const std::string& name);
    void use() const;

    GLint uniform(const std::string& n) const;
    void set(const std::string& n, int v) const;
    void set(const std::string& n, float v) const;
    void set(const std::string& n, const glm::vec3& v) const;
    void set(const std::string& n, const glm::mat4& v) const;

private:
    void destroy();
    GLuint program_ = 0;
    mutable std::unordered_map<std::string, GLint> cache_;
};
