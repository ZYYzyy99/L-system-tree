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

// 树皮高度场（0~1）：竖向裂缝 + 横向浅槽 + 细颗粒，四边无缝。
// 颜色贴图与法线贴图共用它，保证凹凸与明暗来自同一处。
float barkHeight(float u, float v, int seed) {
    const float warp   = tileFbm(u * 8.0f, v * 2.0f, 8, 3, seed);                     // 裂缝走向的弧度扭曲
    const float cracks = tileFbm(u * 22.0f + warp * 3.0f, v * 4.0f, 22, 4, seed + 7);  // 主干竖向裂缝
    const float fine   = tileFbm(u * 64.0f, v * 16.0f, 64, 3, seed + 19, 0.55f);       // 表面细颗粒
    const float groove = std::pow(1.0f - std::fabs(cracks - 0.5f) * 2.0f, 2.2f);       // 裂缝 V 形剖面

    float h = 0.45f + 0.30f * (cracks - 0.5f) + 0.18f * (fine - 0.5f);
    h *= 0.60f + 0.65f * groove;                       // 裂缝处压暗成沟，两侧鼓起成脊
    return std::clamp(h, 0.0f, 1.0f);
}
} // namespace

// ---------------------------------------------------------------------------
// Interpolate adjacent periodic XY slices along Z. Baking the octaves once
// keeps every volume sample down to a single trilinear texture lookup.
std::vector<unsigned char> fogVolume(int size) {
    std::vector<unsigned char> field(size_t(size) * size * size);
    for (int z = 0; z < size; ++z) {
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                float sum = 0, norm = 0, amplitude = 1;
                for (int cells = 8; cells <= 64; cells *= 2) {
                    const float scale = float(cells) / size;
                    const float slice = z * scale;
                    const int lo = int(slice), hi = (lo + 1) % cells;
                    const float f = smoothStep(slice - lo);
                    const int seed = 157 * cells;
                    const float a = periodicNoise(x*scale, y*scale, cells, seed + lo);
                    const float b = periodicNoise(x*scale, y*scale, cells, seed + hi);
                    sum += (a + (b - a)*f) * amplitude;
                    norm += amplitude;
                    amplitude *= 0.55f;
                }
                field[(z*size + y)*size + x] = static_cast<unsigned char>(255 * sum / norm);
            }
        }
    }
    return field;
}

std::vector<unsigned char> bark(int size, int variant) {
    std::vector<unsigned char> tex((size_t)size * size * 3);
    const int vi = ((variant % 4) + 4) % 4;
    const int seed = 17 + vi * 53;

    // 春/夏/秋/冬 四套树皮深浅色：冬季保留冷深褐灰底色，朝上面由 shader 积雪拉开层次
    static const float kDark[4][3]  = {{0.10f,0.07f,0.05f}, {0.09f,0.07f,0.05f},
                                       {0.13f,0.08f,0.05f}, {0.08f,0.075f,0.075f}};
    static const float kLight[4][3] = {{0.66f,0.54f,0.42f}, {0.58f,0.47f,0.36f},
                                       {0.64f,0.44f,0.30f}, {0.42f,0.39f,0.37f}};

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = (float)x / size, v = (float)y / size;
            const float h = barkHeight(u, v, seed);

            const float* dark  = kDark[vi];
            const float* light = kLight[vi];
            float c[3];
            for (int i = 0; i < 3; ++i) c[i] = dark[i] + (light[i] - dark[i]) * h;

            // 皮孔：高频噪声里的极深小斑点，让树皮像"长出来的"
            const float fleck      = periodicNoise(u * 128.0f, v * 128.0f, 128, seed + 41);
            const float fleckShade = 1.0f - 0.55f * smoothStep(
                std::clamp((fleck - 0.86f) / 0.10f, 0.0f, 1.0f));

            // 竖向浅条纹：沿生长方向颜色略有明暗过渡
            const float stria = 0.92f + 0.16f * tileFbm(u * 4.0f, v * 1.5f, 4, 2, seed + 53);

            for (int i = 0; i < 3; ++i) {
                const float c2 = std::clamp(c[i] * fleckShade * stria, 0.0f, 1.0f);
                tex[((size_t)y * size + x) * 3 + i] = (unsigned char)(c2 * 255.0f);
            }
        }
    }
    return tex;
}

// 树皮切线空间法线贴图：与 bark() 共用 barkHeight 高度场，
// 数值微分求坡度，RGB 编码为：R=沿切向(u)倾斜、G=沿副法向(v)倾斜、B=向上。
std::vector<unsigned char> barkNormal(int size, int variant) {
    std::vector<unsigned char> tex((size_t)size * size * 3);
    const int vi = ((variant % 4) + 4) % 4;
    const int seed = 17 + vi * 53;
    const float strength = 2.2f;               // 凹凸强度（0 = 纯平）

    const float du = 1.0f / size, dv = 1.0f / size;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = (float)x / size, v = (float)y / size;
            const float hL = barkHeight(u - du, v, seed);   // 左
            const float hR = barkHeight(u + du, v, seed);   // 右
            const float hD = barkHeight(u, v - dv, seed);   // 下
            const float hU = barkHeight(u, v + dv, seed);   // 上

            const float gx = (hR - hL) / (2.0f * du);       // 横向坡度
            const float gy = (hU - hD) / (2.0f * dv);       // 纵向坡度
            const glm::vec3 n = glm::normalize(glm::vec3(-gx * strength, -gy * strength, 1.0f));

            const size_t p = ((size_t)y * size + x) * 3;
            tex[p + 0] = (unsigned char)((n.x * 0.5f + 0.5f) * 255.0f);
            tex[p + 1] = (unsigned char)((n.y * 0.5f + 0.5f) * 255.0f);
            tex[p + 2] = (unsigned char)((n.z * 0.5f + 0.5f) * 255.0f);
        }
    }
    return tex;
}

// ---------------------------------------------------------------------------
// 复合多叶小枝卡片（5 片自然锯齿阔叶 + 细枝柄）：
//   - 单张卡片包含 5 片大小/朝向/明暗错落的阔叶，不增加顶点数即可让树冠密度提升数倍
//   - 透明背景预填充季节基础叶色（alpha=0），彻底消除 mipmap 边缘黑边
//   - 顶生主叶覆盖 (0.5, 0.5) 中心区，保证灌木着色器对贴图中心的叶色采样依旧饱满
std::vector<unsigned char> leaf(int size, int variant) {
    std::vector<unsigned char> tex((size_t)size * size * 4, 0);
    const int vi = ((variant % 4) + 4) % 4;
    const int seed = 91 + vi * 37;

    // 春嫩绿 / 夏深绿 / 秋橙红金 / 冬枯褐
    static const float kBase[4][3] = {{0.42f, 0.68f, 0.24f}, {0.20f, 0.48f, 0.14f},
                                      {0.84f, 0.42f, 0.09f}, {0.52f, 0.32f, 0.16f}};
    static const float kStem[4][3] = {{0.30f, 0.36f, 0.16f}, {0.22f, 0.28f, 0.12f},
                                      {0.38f, 0.22f, 0.10f}, {0.30f, 0.22f, 0.14f}};

    // 预填透明背景的 RGB 为季节叶色，防止三线性过滤与 mipmap 产生黑边
    const unsigned char padR = (unsigned char)(std::clamp(kBase[vi][0] * 0.88f, 0.0f, 1.0f) * 255.0f);
    const unsigned char padG = (unsigned char)(std::clamp(kBase[vi][1] * 0.88f, 0.0f, 1.0f) * 255.0f);
    const unsigned char padB = (unsigned char)(std::clamp(kBase[vi][2] * 0.88f, 0.0f, 1.0f) * 255.0f);
    for (size_t i = 0; i < (size_t)size * size; ++i) {
        tex[i * 4 + 0] = padR;
        tex[i * 4 + 1] = padG;
        tex[i * 4 + 2] = padB;
        tex[i * 4 + 3] = 0;
    }

    struct Leaflet {
        float bx, by;     // 叶基坐标（nx, ny ∈ [-1, 1]）
        float angleRad;   // 朝向角（0 = +ny 正上，正=右偏，负=左偏）
        float length;     // 叶片长度
        float halfWidth;  // 叶片最大半宽
        float shade;      // 逐叶明暗与微色差（打破单调）
        float warmShift;  // 暖色偏移
        int   lseed;
    };
    const Leaflet leaflets[5] = {
        {-0.03f, -0.52f, -1.10f, 0.68f, 0.24f, 0.84f, -0.04f, seed + 11},
        { 0.03f, -0.45f,  1.06f, 0.70f, 0.25f, 0.90f,  0.02f, seed + 23},
        {-0.03f, -0.10f, -0.78f, 0.84f, 0.29f, 0.97f, -0.02f, seed + 37},
        { 0.03f, -0.04f,  0.74f, 0.82f, 0.28f, 1.05f,  0.04f, seed + 53},
        { 0.00f, -0.14f,  0.03f, 1.06f, 0.34f, 1.09f,  0.03f, seed + 71},  // 顶生主叶覆盖中央
    };

    const float aa = 2.6f / (float)size;   // 约 1.3 像素柔和抗锯齿

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float nx = ((float)x + 0.5f) / size * 2.0f - 1.0f;
            const float ny = ((float)y + 0.5f) / size * 2.0f - 1.0f;

            float outR = kBase[vi][0] * 0.88f;
            float outG = kBase[vi][1] * 0.88f;
            float outB = kBase[vi][2] * 0.88f;
            float outA = 0.0f;

            // ① 中心小枝柄（从底部 y=-0.95 延伸至 y=+0.15）
            if (ny >= -0.95f && ny <= 0.16f) {
                const float stemT = std::clamp((ny + 0.95f) / 1.11f, 0.0f, 1.0f);
                const float stemX = 0.022f * std::sin(ny * 3.8f);
                const float stemHalfW = 0.024f * (1.0f - 0.55f * stemT);
                const float sd = std::fabs(nx - stemX) - stemHalfW;
                if (sd < aa) {
                    const float sa = std::clamp((aa - sd) / (2.0f * aa), 0.0f, 1.0f);
                    const float shade = 0.82f + 0.22f * (1.0f - std::fabs(nx - stemX) / std::max(stemHalfW, 1e-4f));
                    outR = kStem[vi][0] * shade;
                    outG = kStem[vi][1] * shade;
                    outB = kStem[vi][2] * shade;
                    outA = sa;
                }
            }

            // ② 5 片自然锯齿阔叶（按由下到上顺序叠绘，交叠处带柔和遮蔽）
            for (int li = 0; li < 5; ++li) {
                const Leaflet& lf = leaflets[li];
                const float dx = nx - lf.bx;
                const float dy = ny - lf.by;
                const float ca = std::cos(lf.angleRad);
                const float sa = std::sin(lf.angleRad);
                // 旋转至叶片局部坐标：along ∈ [0, length]（叶柄→叶尖），across 垂直于主脉
                const float along  =  dx * sa + dy * ca;
                const float across =  dx * ca - dy * sa;
                const float t = along / lf.length;
                if (t < -0.05f || t > 1.05f) continue;

                // 细叶柄连接小枝
                if (t < 0.08f && t >= -0.04f) {
                    const float pw = 0.014f;
                    const float pd = std::fabs(across) - pw;
                    if (pd < aa) {
                        const float pa = std::clamp((aa - pd) / (2.0f * aa), 0.0f, 1.0f);
                        outR = outR * (1.0f - pa) + kStem[vi][0] * 0.95f * pa;
                        outG = outG * (1.0f - pa) + kStem[vi][1] * 0.95f * pa;
                        outB = outB * (1.0f - pa) + kStem[vi][2] * 0.95f * pa;
                        outA = std::max(outA, pa);
                    }
                }
                if (t <= 0.0f || t >= 1.0f) continue;

                // 阔叶轮廓：肩部圆润、叶尖自然收尖 + 边缘细锯齿
                const float sinShape = std::sin(3.14159265f * std::pow(t, 0.76f));
                const float serration = 1.0f + 0.055f * std::sin(t * 26.0f + (float)li * 1.1f) * sinShape;
                const float maxW = lf.halfWidth * std::pow(std::max(sinShape, 0.0f), 0.72f) * serration;
                const float edgeDist = std::fabs(across) - maxW;

                // 重叠暗影：上层叶片对已绘制的下层叶片投出微弱接触暗边
                if (outA > 0.01f && edgeDist < 0.035f && edgeDist > 0.0f) {
                    const float dropAO = 1.0f - 0.22f * (1.0f - edgeDist / 0.035f);
                    outR *= dropAO;
                    outG *= dropAO;
                    outB *= dropAO;
                }
                if (edgeDist >= aa) continue;

                const float la = std::clamp((aa - edgeDist) / (2.0f * aa), 0.0f, 1.0f);
                const float uCross = std::fabs(across) / std::max(maxW, 1e-4f);

                // 主脉 + 羽状侧脉
                const float midrib = std::exp(-std::fabs(across) * 32.0f) * (1.0f - 0.55f * t);
                const float chevPhase = (t - uCross * 0.28f) * 6.5f;
                const float chevDist = std::fabs(chevPhase - std::floor(chevPhase) - 0.5f);
                const float latVein = std::exp(-chevDist * 22.0f)
                                    * (1.0f - smoothStep(std::clamp((uCross - 0.85f) / 0.15f, 0.0f, 1.0f)))
                                    * smoothStep(std::clamp(t / 0.15f, 0.0f, 1.0f)) * 0.45f;
                const float vein = std::min(midrib + latVein, 1.0f);

                // 叶面质感：有机斑驳 + 叶基深叶尖亮 + 主脉左右微立体折面明暗
                const float mottle = tileFbm(nx * 3.5f + 4.0f, ny * 3.5f + 4.0f, 4, 3, lf.lseed);
                const float foldShade = (across >= 0.0f) ? 1.04f : 0.94f;
                const float tipLight = 0.84f + 0.26f * t;
                const float shade = lf.shade * foldShade * tipLight * (0.86f + 0.28f * mottle);

                float r = kBase[vi][0] * shade * (1.0f + lf.warmShift);
                float g = kBase[vi][1] * shade * (1.0f + 0.4f * lf.warmShift);
                float b = kBase[vi][2] * shade * (1.0f - lf.warmShift);

                // 叶脉略深（或偏黄绿），叶缘略透亮
                r *= 1.0f - 0.26f * vein;
                g *= 1.0f - 0.20f * vein;
                b *= 1.0f - 0.28f * vein;
                const float rim = 0.94f + 0.14f * uCross;
                r *= rim; g *= rim; b *= rim;

                // 叠绘到当前像素
                outR = outR * (1.0f - la) + r * la;
                outG = outG * (1.0f - la) + g * la;
                outB = outB * (1.0f - la) + b * la;
                outA = outA + la * (1.0f - outA);
            }

            const size_t p = ((size_t)y * size + x) * 4;
            tex[p + 0] = (unsigned char)(std::clamp(outR, 0.0f, 1.0f) * 255.0f);
            tex[p + 1] = (unsigned char)(std::clamp(outG, 0.0f, 1.0f) * 255.0f);
            tex[p + 2] = (unsigned char)(std::clamp(outB, 0.0f, 1.0f) * 255.0f);
            tex[p + 3] = (unsigned char)(std::clamp(outA, 0.0f, 1.0f) * 255.0f);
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
    (void)sunDirection;   // 日轮/云受光已移到 skybox.frag 实时计算，cubemap 只存天空渐变
    std::array<std::vector<unsigned char>, 6> faces;

    // 大气配色：天顶深蓝 -> 地平线泛白偏暖（薄雾散射），地面以下冷灰绿
    const float zenith[3]  = {0.10f, 0.28f, 0.62f};
    const float horizon[3] = {0.86f, 0.90f, 0.94f};
    const float below[3]   = {0.30f, 0.36f, 0.30f};

    for (int f = 0; f < 6; ++f) {
        std::vector<unsigned char>& tex = faces[f];
        tex.resize((size_t)size * size * 4);   // RGB + A（A = 云量，供 skybox.frag 区分云/天空）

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

                const float h  = dir.y;

                float c[3];
                float cloudMask = 0.0f;
                if (h >= 0.0f) {
                    const float t = std::pow(std::clamp(h, 0.0f, 1.0f), 0.5f);
                    for (int i = 0; i < 3; ++i)
                        c[i] = horizon[i] + (zenith[i] - horizon[i]) * t;

                    // 地平线薄雾：贴地一层被大气照亮的暖白，视觉上更通透
                    const float haze = std::pow(std::clamp(1.0f - h * 3.0f, 0.0f, 1.0f), 1.5f);
                    for (int i = 0; i < 3; ++i) c[i] += (0.98f - c[i]) * haze * 0.30f;

                    // 云：大团云 + 碎云两层，靠近地平线逐渐变淡
                    const float phi   = std::atan2(dir.x, dir.z);
                    const float theta = std::acos(std::clamp(h, -1.0f, 1.0f));
                    const float main  = tileFbm((phi / 6.2831853f + 0.5f) * 7.0f, theta * 5.0f, 7, 4, 77, 0.55f);
                    const float fine  = tileFbm((phi / 6.2831853f + 0.5f) * 14.0f, theta * 10.0f, 14, 3, 133, 0.50f);
                    const float cloud = 0.72f * std::clamp((main - 0.50f) / 0.30f, 0.0f, 1.0f)
                                      + 0.28f * std::clamp((fine - 0.58f) / 0.24f, 0.0f, 1.0f);
                    // 云量写入 Alpha，云的受光/背光颜色交给 skybox.frag 按太阳方向合成；
                    // RGB 只保留天空渐变，这样日轮周围的云可以被“烧穿”而不会留下白底。
                    const float horizonFade = std::clamp((h - 0.04f) / 0.26f, 0.0f, 1.0f);
                    cloudMask = cloud * horizonFade;
                } else {
                    const float t = std::pow(std::clamp(-h, 0.0f, 1.0f), 0.7f);
                    for (int i = 0; i < 3; ++i)
                        c[i] = horizon[i] + (below[i] - horizon[i]) * t;
                }

                // 日轮不烘焙进 cubemap：由 skybox.frag 按固定太阳方向实时计算，
                // 避免与 shader 日轮叠成“双太阳”，也方便单独调核心/光晕。
                const size_t base = ((size_t)y * size + x) * 4;
                for (int i = 0; i < 3; ++i)
                    tex[base + i] = (unsigned char)(std::clamp(c[i], 0.0f, 1.0f) * 255.0f);
                tex[base + 3] = (unsigned char)(std::clamp(cloudMask, 0.0f, 1.0f) * 255.0f);
            }
        }
    }
    return faces;
}
} // namespace proc







