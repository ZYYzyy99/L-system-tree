#include "ProcTex.h"
#include <algorithm>
#include <cmath>
#include <cmath>
#include <cstdint>

namespace proc {
namespace {
inline float hash2(int x, int y, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)h / 4294967295.0f;
}
inline float smoothStep(float t) { return t * t * (3.0f - 2.0f * t); }

// 周期性 value noise：晶格坐标对 period 取模，贴图四边无缝
float periodicNoise(float x, float y, int period, int seed) {
    const int xi = (int)std::floor(x), yi = (int)std::floor(y);
    const float xf = x - std::floor(x), yf = y - std::floor(y);
    const int p = std::max(period, 1);
    auto wrap = [p](int v) { int r = v % p; return r < 0 ? r + p : r; };
    const int x0 = wrap(xi), x1 = wrap(xi + 1), y0 = wrap(yi), y1 = wrap(yi + 1);
    const float a = hash2(x0, y0, seed), b = hash2(x1, y0, seed);
    const float c = hash2(x0, y1, seed), d = hash2(x1, y1, seed);
    const float u = smoothStep(xf), v = smoothStep(yf);
    return a * (1 - u) * (1 - v) + b * u * (1 - v) + c * (1 - u) * v + d * u * v;
}

float tileFbm(float x, float y, int period, int octaves, int seed, float gain = 0.5f) {
    float sum = 0, amp = 1, norm = 0;
    const int base = std::max(period, 1);
    for (int o = 0; o < octaves; ++o) {
        const int f = 1 << o;
        sum += amp * periodicNoise(x * f, y * f, base * f, seed + o * 131);
        norm += amp;
        amp *= gain;
    }
    return sum / std::max(norm, 1e-6f);
}
} // namespace

// ---------------------------------------------------------------------------
std::vector<unsigned char> bark(int size, int variant) {
    std::vector<unsigned char> tex((size_t)size * size * 3);
    const int vi = ((variant % 4) + 4) % 4;
    const int seed = 17 + vi * 53;

    // 春 / 夏 / 秋 / 冬 四套树皮颜色
    static const float kDark[4][3]  = {{0.12f,0.08f,0.06f}, {0.11f,0.08f,0.06f},
                                       {0.15f,0.09f,0.06f}, {0.17f,0.17f,0.19f}};
    static const float kLight[4][3] = {{0.64f,0.52f,0.40f}, {0.56f,0.45f,0.34f},
                                       {0.62f,0.42f,0.28f}, {0.72f,0.74f,0.76f}};

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = (float)x / size, v = (float)y / size;

            // 竖向裂纹：沿树干方向拉长
            const float warp   = tileFbm(u * 8.0f, v * 2.0f, 8, 3, seed);
            const float cracks = tileFbm(u * 22.0f + warp * 3.0f, v * 4.0f, 22, 4, seed + 7);
            const float fine   = tileFbm(u * 64.0f, v * 16.0f, 64, 3, seed + 19, 0.55f);

            float t = 0.45f + 0.30f * (cracks - 0.5f) + 0.18f * (fine - 0.5f);
            t = std::clamp(t, 0.0f, 1.0f);
            const float groove = std::pow(1.0f - std::fabs(cracks - 0.5f) * 2.0f, 2.2f);
            t = std::clamp(t * (0.60f + 0.65f * groove), 0.0f, 1.0f);

            const float* dark  = kDark[vi];
            const float* light = kLight[vi];
            for (int i = 0; i < 3; ++i) {
                const float c = dark[i] + (light[i] - dark[i]) * t;
                tex[((size_t)y * size + x) * 3 + i] = (unsigned char)(std::clamp(c, 0.0f, 1.0f) * 255.0f);
            }
        }
    }
    return tex;
}

// ---------------------------------------------------------------------------
std::vector<unsigned char> leaf(int size, int variant) {
    std::vector<unsigned char> tex((size_t)size * size * 4, 0);
    const int vi = ((variant % 4) + 4) % 4;
    const int seed = 91 + vi * 37;

    // 春嫩绿 / 夏深绿 / 秋橙红 / 冬枯褐
    static const float kBase[4][3] = {{0.44f,0.70f,0.26f}, {0.22f,0.50f,0.16f},
                                      {0.86f,0.42f,0.10f}, {0.55f,0.34f,0.18f}};

    // 掌状叶的 5 个裂片：0°（正上）、±58°、±116°
    const float kLobeAng[5]  = {0.0f, 1.012f, -1.012f, 2.024f, -2.024f};
    const float kLobeLen[5]  = {1.00f, 0.92f, 0.92f, 0.72f, 0.72f};

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float nx = ((float)x + 0.5f) / size * 2.0f - 1.0f;
            const float ny = ((float)y + 0.5f) / size * 2.0f - 1.0f - 0.08f; // 叶基略低

            const float ang = std::atan2(nx, ny);      // 0 = 正上方
            const float rad = std::sqrt(nx * nx + ny * ny);

            // 裂片叠加：每个裂片是一个高斯"花瓣"，取得最大值形成深锯齿
            float prof = 0.0f;
            for (int i = 0; i < 5; ++i) {
                float d = std::fabs(ang - kLobeAng[i]);
                d = std::min(d, 6.2831853f - d);
                prof = std::max(prof, kLobeLen[i] * std::exp(-(d * d) / (2.0f * 0.255f * 0.255f)));
            }
            const float R = 0.30f + 0.66f * prof;      // 叶心圆盘 + 裂片

            // 边缘 1.5 像素抗锯齿
            const float edge = rad - R;
            if (edge > 0.012f) continue;
            const float alpha = std::clamp((0.012f - edge) / 0.012f, 0.0f, 1.0f);
            if (alpha <= 0.0f) continue;

            // 叶脉：沿 5 个裂片方向的深色细线
            float vein = 0.0f;
            for (int i = 0; i < 5; ++i) {
                float d = std::fabs(ang - kLobeAng[i]);
                d = std::min(d, 6.2831853f - d);
                vein = std::max(vein, std::exp(-d * 12.0f) * std::clamp(rad * 1.4f, 0.0f, 1.0f));
            }

            const float mottle = tileFbm(nx * 3.0f + 4.0f, ny * 3.0f + 4.0f, 4, 3, seed);
            const float shade  = 0.80f + 0.40f * mottle;
            float r = kBase[vi][0] * shade;
            float g = kBase[vi][1] * shade;
            float b = kBase[vi][2] * shade;

            // 叶脉压暗一点，边缘略亮
            const float rim = std::clamp(rad / std::max(R, 0.001f), 0.0f, 1.0f);
            r *= 1.0f - 0.35f * vein;
            g *= 1.0f - 0.30f * vein;
            b *= 1.0f - 0.35f * vein;
            r *= 0.9f + 0.2f * rim;
            g *= 0.9f + 0.2f * rim;
            b *= 0.9f + 0.2f * rim;

            const size_t p = ((size_t)y * size + x) * 4;
            tex[p + 0] = (unsigned char)(std::clamp(r, 0.0f, 1.0f) * 255.0f);
            tex[p + 1] = (unsigned char)(std::clamp(g, 0.0f, 1.0f) * 255.0f);
            tex[p + 2] = (unsigned char)(std::clamp(b, 0.0f, 1.0f) * 255.0f);
            tex[p + 3] = (unsigned char)(alpha * 255.0f);
        }
    }
    return tex;
}
// ---------------------------------------------------------------------------
std::vector<unsigned char> ground(int size) {
    std::vector<unsigned char> tex((size_t)size * size * 3);

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = (float)x / size, v = (float)y / size;

            const float macro = tileFbm(u * 4.0f, v * 4.0f, 4, 4, 5);
            const float micro = tileFbm(u * 48.0f, v * 48.0f, 48, 4, 11, 0.55f);
            const float patch = std::pow(tileFbm(u * 2.0f, v * 2.0f, 2, 3, 23), 2.0f);

            float c[3];
            const float green[3] = {0.20f, 0.40f, 0.14f};
            const float dry[3]   = {0.44f, 0.42f, 0.20f};
            const float dark[3]  = {0.09f, 0.17f, 0.07f};

            for (int i = 0; i < 3; ++i) {
                c[i] = green[i] + (dry[i] - green[i]) * patch * 0.45f;
                c[i] = c[i] + (dark[i] - c[i]) * std::clamp(0.55f - macro, 0.0f, 1.0f);
                c[i] *= 0.70f + 0.60f * micro;
                tex[((size_t)y * size + x) * 3 + i] =
                    (unsigned char)(std::clamp(c[i], 0.0f, 1.0f) * 255.0f);
            }
        }
    }
    return tex;
}

// ---------------------------------------------------------------------------
std::array<std::vector<unsigned char>, 6> sky(int size, const glm::vec3& sunDirection) {
    std::array<std::vector<unsigned char>, 6> faces;
    const glm::vec3 sun = glm::normalize(sunDirection);

    for (int f = 0; f < 6; ++f) {
        std::vector<unsigned char>& tex = faces[f];
        tex.resize((size_t)size * size * 3);

        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const float sx = ((float)x + 0.5f) / size * 2.0f - 1.0f;
                const float sy = ((float)y + 0.5f) / size * 2.0f - 1.0f;

                glm::vec3 dir;
                switch (f) {
                case 0: dir = glm::vec3( 1.0f, -sy, -sx); break;
                case 1: dir = glm::vec3(-1.0f, -sy,  sx); break;
                case 2: dir = glm::vec3(  sx,  1.0f,  sy); break;
                case 3: dir = glm::vec3(  sx, -1.0f, -sy); break;
                case 4: dir = glm::vec3(  sx, -sy,  1.0f); break;
                default: dir = glm::vec3(-sx, -sy, -1.0f); break;
                }
                dir = glm::normalize(dir);

                const float h = dir.y;
                const float zenith[3]  = {0.16f, 0.36f, 0.72f};
                const float horizon[3] = {0.74f, 0.84f, 0.94f};
                const float below[3]   = {0.26f, 0.32f, 0.28f};

                float c[3];
                if (h >= 0.0f) {
                    const float t = std::pow(std::clamp(h, 0.0f, 1.0f), 0.55f);
                    for (int i = 0; i < 3; ++i)
                        c[i] = horizon[i] + (zenith[i] - horizon[i]) * t;

                    // 云
                    const float phi   = std::atan2(dir.x, dir.z);
                    const float theta = std::acos(std::clamp(h, -1.0f, 1.0f));
                    float cloud = tileFbm((phi / 6.2831853f + 0.5f) * 8.0f, theta * 6.0f, 8, 4, 77, 0.55f);
                    cloud = std::clamp((cloud - 0.52f) / 0.26f, 0.0f, 1.0f) *
                            std::clamp((h - 0.05f) / 0.30f, 0.0f, 1.0f);
                    for (int i = 0; i < 3; ++i) c[i] = c[i] + (0.97f - c[i]) * cloud * 0.85f;
                } else {
                    const float t = std::pow(std::clamp(-h, 0.0f, 1.0f), 0.7f);
                    for (int i = 0; i < 3; ++i)
                        c[i] = horizon[i] + (below[i] - horizon[i]) * t;
                }

                // 太阳光晕
                const float sd = std::max(0.0f, glm::dot(dir, sun));
                c[0] += std::pow(sd, 220.0f) * 2.2f;
                c[1] += std::pow(sd, 220.0f) * 1.9f;
                c[2] += std::pow(sd, 220.0f) * 1.5f;
                c[0] += std::pow(sd, 14.0f) * 0.28f;
                c[1] += std::pow(sd, 14.0f) * 0.22f;
                c[2] += std::pow(sd, 14.0f) * 0.15f;

                for (int i = 0; i < 3; ++i)
                    tex[((size_t)y * size + x) * 3 + i] =
                        (unsigned char)(std::clamp(c[i], 0.0f, 1.0f) * 255.0f);
            }
        }
    }
    return faces;
}
} // namespace proc







