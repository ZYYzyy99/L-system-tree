#pragma once
// ---------------------------------------------------------------------------
//  极简 OpenGL 3.3 函数加载器
//  Windows 的 opengl32.lib 只导出 GL 1.1，1.2 以后（VBO/Shader/FBO…）必须在
//  运行时用 glfwGetProcAddress 取地址。这里用 X-Macro 一次搞定。
// ---------------------------------------------------------------------------
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include <cstddef>

typedef char      GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;

#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#endif
#ifndef GL_ELEMENT_ARRAY_BUFFER
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#endif
#ifndef GL_STATIC_DRAW
#define GL_STATIC_DRAW 0x88E4
#endif
#ifndef GL_DYNAMIC_DRAW
#define GL_DYNAMIC_DRAW 0x88E8
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_INFO_LOG_LENGTH
#define GL_INFO_LOG_LENGTH 0x8B84
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_RENDERBUFFER
#define GL_RENDERBUFFER 0x8D41
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_DEPTH_ATTACHMENT
#define GL_DEPTH_ATTACHMENT 0x8D00
#endif
#ifndef GL_DEPTH_COMPONENT24
#define GL_DEPTH_COMPONENT24 0x81A6
#endif
#ifndef GL_TEXTURE_COMPARE_MODE
#define GL_TEXTURE_COMPARE_MODE 0x884C
#endif
#ifndef GL_TEXTURE_COMPARE_FUNC
#define GL_TEXTURE_COMPARE_FUNC 0x884D
#endif
#ifndef GL_COMPARE_REF_TO_TEXTURE
#define GL_COMPARE_REF_TO_TEXTURE 0x884E
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TEXTURE1
#define GL_TEXTURE1 0x84C1
#endif
#ifndef GL_TEXTURE2
#define GL_TEXTURE2 0x84C2
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_CLAMP_TO_BORDER
#define GL_CLAMP_TO_BORDER 0x812D
#endif
#ifndef GL_R8
#define GL_R8 0x8229
#endif
#ifndef GL_TEXTURE_3D
#define GL_TEXTURE_3D 0x806F
#endif
#ifndef GL_TEXTURE_WRAP_R
#define GL_TEXTURE_WRAP_R 0x8072
#endif
#ifndef GL_TEXTURE_CUBE_MAP
#define GL_TEXTURE_CUBE_MAP 0x8513
#endif
#ifndef GL_TEXTURE_CUBE_MAP_POSITIVE_X
#define GL_TEXTURE_CUBE_MAP_POSITIVE_X 0x8515
#endif
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif
#ifndef GL_SAMPLE_ALPHA_TO_COVERAGE
#define GL_SAMPLE_ALPHA_TO_COVERAGE 0x809E
#endif
#ifndef GL_NONE
#define GL_NONE 0
#endif
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_RGB8
#define GL_RGB8 0x8051
#endif

#define LSYS_GL_FUNCTIONS(X)                                                              \
    X(void, glGenBuffers, (GLsizei n, GLuint * buffers))                                    \
    X(void, glDeleteBuffers, (GLsizei n, const GLuint* buffers))                            \
    X(void, glBindBuffer, (GLenum target, GLuint buffer))                                   \
    X(void, glBufferData, (GLenum target, GLsizeiptr size, const void* data, GLenum usage)) \
    X(void, glBufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, const void* data)) \
    X(void, glGenVertexArrays, (GLsizei n, GLuint * arrays))                                \
    X(void, glDeleteVertexArrays, (GLsizei n, const GLuint* arrays))                        \
    X(void, glBindVertexArray, (GLuint array))                                             \
    X(void, glEnableVertexAttribArray, (GLuint index))                                      \
    X(void, glDisableVertexAttribArray, (GLuint index))                                     \
    X(void, glVertexAttribPointer, (GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer)) \
    X(void, glVertexAttribDivisor, (GLuint index, GLuint divisor))                          \
    X(GLuint, glCreateShader, (GLenum type))                                                \
    X(void, glShaderSource, (GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length)) \
    X(void, glCompileShader, (GLuint shader))                                               \
    X(void, glGetShaderiv, (GLuint shader, GLenum pname, GLint * params))                    \
    X(void, glGetShaderInfoLog, (GLuint shader, GLsizei bufSize, GLsizei * length, GLchar * infoLog)) \
    X(void, glDeleteShader, (GLuint shader))                                                \
    X(GLuint, glCreateProgram, (void))                                                      \
    X(void, glAttachShader, (GLuint program, GLuint shader))                                \
    X(void, glLinkProgram, (GLuint program))                                                \
    X(void, glGetProgramiv, (GLuint program, GLenum pname, GLint * params))                  \
    X(void, glGetProgramInfoLog, (GLuint program, GLsizei bufSize, GLsizei * length, GLchar * infoLog)) \
    X(void, glUseProgram, (GLuint program))                                                 \
    X(void, glDeleteProgram, (GLuint program))                                              \
    X(GLint, glGetUniformLocation, (GLuint program, const GLchar* name))                    \
    X(void, glUniform1i, (GLint location, GLint v0))                                        \
    X(void, glUniform1f, (GLint location, GLfloat v0))                                      \
    X(void, glUniform2f, (GLint location, GLfloat v0, GLfloat v1))                          \
    X(void, glUniform3f, (GLint location, GLfloat v0, GLfloat v1, GLfloat v2))              \
    X(void, glUniform4f, (GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3))  \
    X(void, glUniform3fv, (GLint location, GLsizei count, const GLfloat* value))            \
    X(void, glUniform1fv, (GLint location, GLsizei count, const GLfloat* value))            \
    X(void, glUniformMatrix3fv, (GLint location, GLsizei count, GLboolean transpose, const GLfloat* value)) \
    X(void, glUniformMatrix4fv, (GLint location, GLsizei count, GLboolean transpose, const GLfloat* value)) \
    X(void, glActiveTexture, (GLenum texture))                                              \
    X(void, glTexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
    X(void, glGenerateMipmap, (GLenum target))                                              \
    X(void, glGenFramebuffers, (GLsizei n, GLuint * framebuffers))                          \
    X(void, glDeleteFramebuffers, (GLsizei n, const GLuint* framebuffers))                  \
    X(void, glBindFramebuffer, (GLenum target, GLuint framebuffer))                         \
    X(void, glFramebufferTexture2D, (GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level)) \
    X(GLenum, glCheckFramebufferStatus, (GLenum target))                                    \
    X(void, glGenRenderbuffers, (GLsizei n, GLuint * renderbuffers))                        \
    X(void, glDeleteRenderbuffers, (GLsizei n, const GLuint* renderbuffers))                \
    X(void, glBindRenderbuffer, (GLenum target, GLuint renderbuffer))                       \
    X(void, glRenderbufferStorage, (GLenum target, GLenum internalformat, GLsizei width, GLsizei height)) \
    X(void, glFramebufferRenderbuffer, (GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer)) \
    X(void, glBlendFuncSeparate, (GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha)) \
    X(void, glDrawArraysInstanced, (GLenum mode, GLint first, GLsizei count, GLsizei instancecount)) \
    X(void, glDrawElementsInstanced, (GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instancecount)) \
    X(void, glDrawBuffers, (GLsizei n, const GLenum* bufs))

#define LSYS_GL_DECLARE(ret, name, args) typedef ret(APIENTRY* PFN_##name) args; extern PFN_##name name;
LSYS_GL_FUNCTIONS(LSYS_GL_DECLARE)
#undef LSYS_GL_DECLARE

bool loadGLFunctions();

