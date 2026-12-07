#pragma once
#include "GL.h"
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
//  2D 纹理封装：mipmap / 包裹模式 / 各向异性
// ---------------------------------------------------------------------------
class Texture {
public:
    enum class Wrap { Repeat, ClampToEdge };

    Texture() = default;
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    // RGBA8 像素数据
    bool create2D(int w, int h, const std::vector<unsigned char>& rgba,
                  bool mipmap = true, Wrap wrap = Wrap::Repeat);

    // 从图片文件读（stb_image），换真实贴图时用
    bool loadFromFile(const std::string& path, bool mipmap = true);

    void bind(int unit) const;
    void release();
    bool valid() const { return id_ != 0; }

private:
    GLuint id_ = 0;
    int    w_ = 0, h_ = 0;
};
