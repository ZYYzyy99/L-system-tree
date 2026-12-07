#include "GL.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdio>
#include <vector>

#define LSYS_GL_DEFINE(ret, name, args) ret(APIENTRY* name) args = nullptr;
LSYS_GL_FUNCTIONS(LSYS_GL_DEFINE)
#undef LSYS_GL_DEFINE

bool loadGLFunctions() {
    std::vector<const char*> missing;
#define LSYS_GL_LOAD(ret, name, args)                                            \
    name = reinterpret_cast<ret(APIENTRY*) args>(glfwGetProcAddress(#name));     \
    if (!name) missing.push_back(#name);
    LSYS_GL_FUNCTIONS(LSYS_GL_LOAD)
#undef LSYS_GL_LOAD

    if (!missing.empty()) {
        std::fprintf(stderr, "[GL] failed to load:\n");
        for (auto m : missing) std::fprintf(stderr, "   - %s\n", m);
        return false;
    }
    return true;
}
