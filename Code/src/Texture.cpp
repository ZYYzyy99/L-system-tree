#include "Texture.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <cstdio>

Texture::~Texture() { release(); }

void Texture::release() {
    if (id_) { glDeleteTextures(1, &id_); id_ = 0; }
}

bool Texture::create2D(int w, int h, const std::vector<unsigned char>& rgba, bool mipmap, Wrap wrap) {
    release();
    w_ = w; h_ = h;

    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mipmap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                    wrap == Wrap::Repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                    wrap == Wrap::Repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    if (mipmap) glGenerateMipmap(GL_TEXTURE_2D);

    // 各向异性过滤：驱动不支持时这句会报 INVALID_ENUM，吞掉即可
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 8.0f);
    while (glGetError() != GL_NO_ERROR) {}

    glBindTexture(GL_TEXTURE_2D, 0);
    return id_ != 0;
}

bool Texture::loadFromFile(const std::string& path, bool mipmap) {
    stbi_set_flip_vertically_on_load(1);
    int w = 0, h = 0, comp = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &comp, 4);
    if (!data) { std::fprintf(stderr, "[Texture] load failed: %s\n", path.c_str()); return false; }
    std::vector<unsigned char> rgba(data, data + (size_t)w * h * 4);
    stbi_image_free(data);
    return create2D(w, h, rgba, mipmap, Wrap::Repeat);
}

void Texture::bind(int unit) const {
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, id_);
}
