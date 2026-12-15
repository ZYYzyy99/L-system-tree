#include "Ground.h"
#include "ProcTex.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {
inline uint32_t hash2u(int x, int z, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float vnoise2(float x, float z, uint32_t seed) {
    const int xi = (int)std::floor(x);
    const int zi = (int)std::floor(z);
    float fx = x - (float)xi;
    float fz = z - (float)zi;
    // Quintic smoothstep：二阶导数连续，地形法线完全无棱线折痕
    fx = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
    fz = fz * fz * fz * (fz * (fz * 6.0f - 15.0f) + 10.0f);

    auto h = [seed](int ix, int iz) {
        return (float)(hash2u(ix, iz, seed) & 0x00ffffffu) / 16777215.0f;
    };
    const float a = h(xi,     zi);
    const float b = h(xi + 1, zi);
    const float c = h(xi,     zi + 1);
    const float d = h(xi + 1, zi + 1);
    return (a + (b - a) * fx) * (1.0f - fz) + (c + (d - c) * fx) * fz;
}

float fbm2(float x, float z, int octaves, uint32_t seed) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    float px = x, pz = z;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * vnoise2(px, pz, seed + (uint32_t)i * 131u);
        norm += amp;
        // 旋转八度方向，消除轴向网格感
        const float nx = px * 1.62f - pz * 1.24f;
        const float nz = px * 1.24f + pz * 1.62f;
        px = nx; pz = nz;
        amp *= 0.5f;
    }
    return sum / std::max(norm, 1e-6f);
}
} // namespace

float Ground::heightAt(float x, float z, float relief) {
    if (relief <= 1e-4f) return 0.0f;
    const float r = std::sqrt(x * x + z * z);

    // 主树根区（r <= 1.55m）保持平缓，确保全部板根扎实贴地不浮空
    const float rootBlend = glm::smoothstep(1.55f, 4.80f, r);

    // 中近景草坡缓丘（±0.75m）+ 细腻微起伏（±0.14m）
    const float nearHills = (fbm2(x * 0.055f + 3.1f, z * 0.055f - 1.7f, 3, 101u) - 0.48f) * 1.75f;
    const float microWave = (fbm2(x * 0.165f - 5.4f, z * 0.165f + 2.9f, 2, 211u) - 0.50f) * 0.28f;

    // 远景连绵山丘（r > 15m 渐起）：彻底打破无限纯平地平线
    const float farBlend = glm::smoothstep(15.0f, 56.0f, r);
    const float farHills = (fbm2(x * 0.017f + 7.3f, z * 0.017f + 4.2f, 3, 307u) - 0.40f) * 8.2f;

    return relief * (rootBlend * (nearHills + microWave) + farBlend * farHills);
}

glm::vec3 Ground::normalAt(float x, float z, float relief) {
    if (relief <= 1e-4f) return glm::vec3(0.0f, 1.0f, 0.0f);
    const float eps = 0.20f;
    const float hL = heightAt(x - eps, z, relief);
    const float hR = heightAt(x + eps, z, relief);
    const float hD = heightAt(x, z - eps, relief);
    const float hU = heightAt(x, z + eps, relief);
    return glm::normalize(glm::vec3(hL - hR, 2.0f * eps, hD - hU));
}

void Ground::rebuildMesh(float relief) {
    // 非均匀细分网格：主树周边加密（约 0.5~0.9m 步距），远景顺滑拉伸覆盖连绵山丘
    constexpr int N = 160;
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    verts.reserve((size_t)(N + 1) * (N + 1));
    idx.reserve((size_t)N * N * 6);

    auto warp = [this](float s) {
        const float a = std::fabs(s);
        const float w = halfSize_ * (0.24f * a + 0.76f * a * a);
        return (s < 0.0f) ? -w : w;
    };

    for (int iz = 0; iz <= N; ++iz) {
        const float sz = ((float)iz / (float)N) * 2.0f - 1.0f;
        const float z = warp(sz);
        const float v = (z + halfSize_) / metersPerTile_;
        for (int ix = 0; ix <= N; ++ix) {
            const float sx = ((float)ix / (float)N) * 2.0f - 1.0f;
            const float x = warp(sx);
            const float u = (x + halfSize_) / metersPerTile_;
            const float y = heightAt(x, z, relief);
            verts.push_back({{x, y, z}, normalAt(x, z, relief), {u, v}});
        }
    }

    const uint32_t row = (uint32_t)(N + 1);
    for (int iz = 0; iz < N; ++iz) {
        for (int ix = 0; ix < N; ++ix) {
            const uint32_t v00 = (uint32_t)iz * row + (uint32_t)ix;
            const uint32_t v10 = v00 + 1;
            const uint32_t v01 = v00 + row;
            const uint32_t v11 = v01 + 1;
            // 从 +Y 俯视为逆时针（法线朝 +Y）
            idx.push_back(v00); idx.push_back(v11); idx.push_back(v10);
            idx.push_back(v00); idx.push_back(v01); idx.push_back(v11);
        }
    }
    mesh_.upload(verts, idx);
}

bool Ground::create(float halfSize, float metersPerTile, float relief) {
    halfSize_      = halfSize;
    metersPerTile_ = metersPerTile;
    rebuildMesh(relief);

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
