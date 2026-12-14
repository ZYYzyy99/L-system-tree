#include "Shader.h"
#include <glm/gtc/type_ptr.hpp>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

namespace {
std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { std::fprintf(stderr, "[Shader] cannot open %s\n", path.c_str()); return {}; }
    std::stringstream ss; ss << f.rdbuf(); return ss.str();
}

GLuint compileOne(GLenum type, const std::string& src, const std::string& name) {
    GLuint sh = glCreateShader(type);
    const char* p = src.c_str();
    // GLSL 的 #version 必须从有效源码开头开始；部分驱动不接受 UTF-8 BOM。
    if (src.compare(0, 3, "\xEF\xBB\xBF") == 0) p += 3;
    glShaderSource(sh, 1, &p, nullptr);
    glCompileShader(sh);

    GLint ok = GL_FALSE;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 1 ? len : 1);
        glGetShaderInfoLog(sh, len, nullptr, log.data());
        std::fprintf(stderr, "[Shader] %s compile failed (%s):\n%s\n", name.c_str(),
                     type == GL_VERTEX_SHADER ? "vert" : "frag", log.data());
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}
} // namespace

Shader::~Shader() { destroy(); }

void Shader::destroy() {
    if (program_) { glDeleteProgram(program_); program_ = 0; }
    cache_.clear();
}

bool Shader::loadFromFile(const std::string& vsPath, const std::string& fsPath, const std::string& name) {
    const std::string vs = readFile(vsPath);
    std::string fs = readFile(fsPath);
    // GLSL 3.30 has no native include. Expand our shared atmosphere function.
    // 只认行首的 #include（前导空白允许），避免注释里提到这个串时被误替换。
    const std::string marker = "#include \"fog.glsl\"";
    size_t pos = std::string::npos;
    for (size_t lineStart = 0; lineStart < fs.size();) {
        size_t lineEnd = fs.find('\n', lineStart);
        if (lineEnd == std::string::npos) lineEnd = fs.size();
        size_t at = lineStart;
        while (at < lineEnd && (fs[at] == ' ' || fs[at] == '\t')) ++at;
        if (fs.compare(at, marker.size(), marker) == 0) { pos = at; break; }
        lineStart = lineEnd + 1;
    }
    if (pos != std::string::npos) {
        auto fog = readFile(fsPath.substr(0, fsPath.find_last_of("/\\") + 1) + "fog.glsl");
        if (fog.empty()) return false;
        fs.replace(pos, marker.size(), fog);
    }
    if (vs.empty() || fs.empty()) return false;
    return build(vs, fs, name);
}

bool Shader::build(const std::string& vsSrc, const std::string& fsSrc, const std::string& name) {
    destroy();
    GLuint vs = compileOne(GL_VERTEX_SHADER, vsSrc, name);
    if (!vs) return false;
    GLuint fs = compileOne(GL_FRAGMENT_SHADER, fsSrc, name);
    if (!fs) { glDeleteShader(vs); return false; }

    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(program_, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 1 ? len : 1);
        glGetProgramInfoLog(program_, len, nullptr, log.data());
        std::fprintf(stderr, "[Shader] %s link failed:\n%s\n", name.c_str(), log.data());
        glDeleteProgram(program_);
        program_ = 0;
        return false;
    }
    cache_.clear();
    return true;
}

void Shader::use() const { glUseProgram(program_); }

GLint Shader::uniform(const std::string& n) const {
    auto it = cache_.find(n);
    if (it != cache_.end()) return it->second;
    GLint loc = glGetUniformLocation(program_, n.c_str());
    cache_.emplace(n, loc);
    return loc;
}

void Shader::set(const std::string& n, int v) const { glUniform1i(uniform(n), v); }
void Shader::set(const std::string& n, float v) const { glUniform1f(uniform(n), v); }
void Shader::set(const std::string& n, const glm::vec3& v) const { glUniform3f(uniform(n), v.x, v.y, v.z); }
void Shader::set(const std::string& n, const glm::mat4& v) const {
    glUniformMatrix4fv(uniform(n), 1, GL_FALSE, glm::value_ptr(v));
}
