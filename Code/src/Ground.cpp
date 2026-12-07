#include "Ground.h"
#include "ProcTex.h"
#include <cstdio>

bool Ground::create(float halfSize, float metersPerTile) {
    const float tiles = halfSize * 2.0f / metersPerTile;

    std::vector<Vertex> verts;
    verts.push_back({{-halfSize, 0.0f, -halfSize}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}});
    verts.push_back({{ halfSize, 0.0f, -halfSize}, {0.0f, 1.0f, 0.0f}, {tiles, 0.0f}});
    verts.push_back({{ halfSize, 0.0f,  halfSize}, {0.0f, 1.0f, 0.0f}, {tiles, tiles}});
    verts.push_back({{-halfSize, 0.0f,  halfSize}, {0.0f, 1.0f, 0.0f}, {0.0f, tiles}});

    // 逆时针（从上方看），否则会被背面剔除
    const std::vector<uint32_t> idx = {0, 2, 1, 0, 3, 2};
    mesh_.upload(verts, idx);

    // 程序化草地 -> RGBA
    const int size = 512;
    const auto rgb = proc::ground(size);
    std::vector<unsigned char> rgba((size_t)size * size * 4);
    for (size_t i = 0, p = 0; i < rgb.size(); i += 3, p += 4) {
        rgba[p + 0] = rgb[i + 0];
        rgba[p + 1] = rgb[i + 1];
        rgba[p + 2] = rgb[i + 2];
        rgba[p + 3] = 255;
    }
    return texture_.create2D(size, size, rgba, true, Texture::Wrap::Repeat);
}

void Ground::draw() const { mesh_.draw(); }
void Ground::bindTexture(int unit) const { texture_.bind(unit); }
