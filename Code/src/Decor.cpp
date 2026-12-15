#include "Decor.h"
#include "Ground.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <unordered_map>
#include <vector>

// ---------------------------------------------------------------------------
//  环境点缀的几何生成与撒点
//  说明：
//   - 所有网格都是"局部单位空间"建模（石头半径≈1、灌木高≈0.9、野花高=1），
//     世界尺寸交给实例缩放，方便同一网格复用到不同大小的石头/花丛。
//   - 顶点法线的"长度"被借用来烘焙 AO（1 = 无遮蔽）：片元里 normalize 取方向、
//     length 取遮蔽强度，这样不用额外的顶点属性通道。
// ---------------------------------------------------------------------------
namespace {
constexpr float kPi = 3.14159265f;
constexpr int   kRockVariants  = 3;
constexpr int   kShrubVariants = 2;
constexpr int   kStride        = 10;      // 每实例 float 数

// 实例布局：loc3 位置 vec3、loc4 缩放+朝向 vec4、loc5 种子/摇摆/色调 vec3
const std::vector<InstanceAttrib> kInstanceLayout = {{3, 3}, {4, 4}, {5, 3}};

// ---------------------------------------------------------------------------
//  哈希 + 3D value noise：石头轮廓变形用（与 ProcTex 的整数哈希风格一致）
// ---------------------------------------------------------------------------
inline uint32_t mixBits(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

inline float hash3i(int x, int y, int z, uint32_t seed) {
    const uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u +
                       (uint32_t)z * 2147483647u + seed * 1442695041u;
    return (float)(mixBits(h) & 0x00ffffffu) / 16777215.0f;
}

float valueNoise(const glm::vec3& p, uint32_t seed) {
    const glm::vec3 i = glm::floor(p);
    glm::vec3 f = p - i;
    f = f * f * (3.0f - 2.0f * f);                 // smoothstep 插值权重
    const int x = (int)i.x, y = (int)i.y, z = (int)i.z;

    const float c000 = hash3i(x,     y,     z,     seed);
    const float c100 = hash3i(x + 1, y,     z,     seed);
    const float c010 = hash3i(x,     y + 1, z,     seed);
    const float c110 = hash3i(x + 1, y + 1, z,     seed);
    const float c001 = hash3i(x,     y,     z + 1, seed);
    const float c101 = hash3i(x + 1, y,     z + 1, seed);
    const float c011 = hash3i(x,     y + 1, z + 1, seed);
    const float c111 = hash3i(x + 1, y + 1, z + 1, seed);

    const float x00 = glm::mix(c000, c100, f.x);
    const float x10 = glm::mix(c010, c110, f.x);
    const float x01 = glm::mix(c001, c101, f.x);
    const float x11 = glm::mix(c011, c111, f.x);
    return glm::mix(glm::mix(x00, x10, f.y), glm::mix(x01, x11, f.y), f.z);
}

float fbm3(const glm::vec3& p, uint32_t seed, int octaves) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    glm::vec3 q = p;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * valueNoise(q, seed + (uint32_t)o * 131u);
        norm += amp;
        q *= 2.03f;
        amp *= 0.5f;
    }
    return sum / std::max(norm, 1e-6f);
}

// ---------------------------------------------------------------------------
//  低模球（二十面体细分）：石头轮廓的基础网格
// ---------------------------------------------------------------------------
void makeIcosphere(int level, std::vector<glm::vec3>& pos, std::vector<uint32_t>& idx) {
    const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
    pos = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0},
           {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t},
           {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    for (auto& p : pos) p = glm::normalize(p);

    idx = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11,
           1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
           3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9,
           4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};

    std::unordered_map<uint64_t, uint32_t> cache;
    for (int l = 0; l < level; ++l) {
        cache.clear();
        std::vector<uint32_t> next;
        next.reserve(idx.size() * 4);

        // 每条边的中点归一化回球面；缓存保证相邻三角形复用同一顶点
        auto mid = [&](uint32_t a, uint32_t b) -> uint32_t {
            const uint64_t key = ((uint64_t)std::min(a, b) << 32) | (uint64_t)std::max(a, b);
            const auto it = cache.find(key);
            if (it != cache.end()) return it->second;
            pos.push_back(glm::normalize(pos[a] + pos[b]));
            const uint32_t id = (uint32_t)pos.size() - 1;
            cache.emplace(key, id);
            return id;
        };

        for (size_t i = 0; i + 2 < idx.size(); i += 3) {
            const uint32_t a = idx[i], b = idx[i + 1], c = idx[i + 2];
            const uint32_t ab = mid(a, b), bc = mid(b, c), ca = mid(c, a);
            next.insert(next.end(), {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca});
        }
        idx.swap(next);
    }
}

// 保证三角形朝外（对比三角形法线与径向），避免背面剔除把石头画成"内壁"
void fixWinding(const std::vector<glm::vec3>& pos, std::vector<uint32_t>& idx) {
    glm::vec3 center(0.0f);
    for (const auto& p : pos) center += p;
    if (!pos.empty()) center /= (float)pos.size();

    float agree = 0.0f;
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const glm::vec3& a = pos[idx[i]];
        const glm::vec3& b = pos[idx[i + 1]];
        const glm::vec3& c = pos[idx[i + 2]];
        agree += glm::dot(glm::cross(b - a, c - a), a - center);
    }
    if (agree < 0.0f) {
        for (size_t i = 0; i + 2 < idx.size(); i += 3) std::swap(idx[i + 1], idx[i + 2]);
    }
}

void computeNormals(const std::vector<glm::vec3>& pos, const std::vector<uint32_t>& idx,
                    std::vector<glm::vec3>& normals) {
    normals.assign(pos.size(), glm::vec3(0.0f));
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const glm::vec3& a = pos[idx[i]];
        const glm::vec3& b = pos[idx[i + 1]];
        const glm::vec3& c = pos[idx[i + 2]];
        const glm::vec3 n = glm::cross(b - a, c - a);
        normals[idx[i]]     += n;
        normals[idx[i + 1]] += n;
        normals[idx[i + 2]] += n;
    }
    for (auto& n : normals)
        n = (glm::length(n) > 1e-8f) ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f);
}

// ---------------------------------------------------------------------------
//  薄片四边形（叶片/花瓣/茎）：中心 + 两条半轴，normal 显式给出
//  part 写进 uv.y 供片元区分部件；ao 乘进法线长度
// ---------------------------------------------------------------------------
void addQuad(std::vector<Vertex>& verts, std::vector<uint32_t>& idx,
             const glm::vec3& center, const glm::vec3& uAxis, const glm::vec3& vAxis,
             const glm::vec3& normal, float ao, float part, float rnd) {
    const uint32_t base = (uint32_t)verts.size();
    const glm::vec3 n = normal * ao;
    const glm::vec3 p0 = center - uAxis - vAxis;
    const glm::vec3 p1 = center + uAxis - vAxis;
    const glm::vec3 p2 = center + uAxis + vAxis;
    const glm::vec3 p3 = center - uAxis + vAxis;
    verts.push_back({p0, n, {0.0f, part}});
    verts.push_back({p1, n, {1.0f, part}});
    verts.push_back({p2, n, {1.0f, part}});
    verts.push_back({p3, n, {0.0f, part}});
    (void)rnd;
    idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

// 用多个切面限制岩石外轮廓，再叠加小尺度风化，避免径向噪声产生尖刺。
void buildRockMesh(Mesh& mesh, uint32_t seed, float height, float bevel, float slope) {
    std::vector<glm::vec3> pos;
    std::vector<uint32_t> idx;
    makeIcosphere(3, pos, idx);
    for (auto& d : pos) {
        // 平滑求交：bevel 越大，切面之间的过渡越圆润。
        float bound = 1.0f;
        auto cut = [&](float plane) {
            const float h = std::max(0.0f, bevel - std::abs(bound - plane));
            bound = std::max(bound, plane) + h * h / (4.0f * bevel);
        };
        cut((d.y + slope * d.x - 0.13f * d.z) / 0.78f);
        cut((d.x + 0.21f * d.y + 0.17f * d.z) / 0.85f);
        cut((-d.x + 0.34f * d.y - 0.21f * d.z) / 0.90f);
        cut(std::abs(d.z + 0.24f * d.x) / 0.83f);
        const float wear = fbm3(d * 2.7f, seed, 3) - 0.5f;
        d *= (1.0f + 0.16f * wear) / bound;
        d.y = d.y * height + 0.10f;
    }

    fixWinding(pos, idx);

    std::vector<glm::vec3> smooth;
    computeNormals(pos, idx, smooth);
    std::vector<Vertex> verts;
    verts.reserve(idx.size());
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const glm::vec3& a = pos[idx[i]];
        const glm::vec3& b = pos[idx[i + 1]];
        const glm::vec3& c = pos[idx[i + 2]];
        const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));

        auto corner = [&](uint32_t id) {
            const auto& p = pos[id];
            const glm::vec3 normal = glm::normalize(glm::mix(n, smooth[id], 0.74f));
            const float h  = glm::clamp(p.y * 0.5f + 0.5f, 0.0f, 1.0f);
            const float ao = 0.45f + 0.55f * glm::smoothstep(0.05f, 0.80f, h);
            return Vertex{p, normal * ao, {0.0f, h}};
        };
        for (int j = 0; j < 3; ++j) verts.push_back(corner(idx[i + j]));
    }
    std::vector<uint32_t> flatIdx(verts.size());
    for (size_t i = 0; i < flatIdx.size(); ++i) flatIdx[i] = (uint32_t)i;
    mesh.upload(verts, flatIdx);
}

// ---------------------------------------------------------------------------
// 灌木从根部抽出多根弯枝，侧梢上成对长叶。叶缘和中脉直接由网格塑形。
void buildShrubMesh(Mesh& mesh, uint32_t seed, int shoots, float height) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> random(0.0f, 1.0f);
    auto rnd = [&]() { return random(rng); };
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    const glm::vec3 up(0, 1, 0);
    auto stem = [&](glm::vec3 a, glm::vec3 b, float width) {
        const glm::vec3 axis = glm::normalize(b - a);
        const glm::vec3 u = glm::normalize(glm::cross(axis, up));
        const glm::vec3 v = glm::cross(axis, u);
        const glm::vec3 mid = (a + b) * 0.5f, half = (b - a) * 0.5f;
        addQuad(verts, idx, mid, width*u, half, -v, 0.8f, 1.5f, 0);
        addQuad(verts, idx, mid, width*v, half,  u, 0.8f, 1.5f, 0);
    };
    auto leaf = [&](glm::vec3 base, glm::vec3 dir, float len, float light) {
        const glm::vec3 side = glm::normalize(glm::cross(dir, up));
        const glm::vec3 n = glm::normalize(glm::cross(side, dir));
        const uint32_t start = (uint32_t)verts.size();
        for (int k = 0; k <= 4; ++k) {
            const float t = 0.25f * k;
            const float w = (k == 0 || k == 4) ? 0.0f : 0.32f * std::sin(kPi * t);
            const glm::vec3 p = base + len * (t * dir + (0.42f*t - 0.51f*t*t)*up);
            for (int j = -1; j <= 1; ++j) {
                const glm::vec3 normal = glm::normalize(n + 0.32f*j*side + (t-0.5f)*dir);
                verts.push_back({p + len*w*(float(j)*side - (j ? 0.25f : 0.0f)*n),
                                 normal * light, {0.5f + 0.5f*j, 0.99f*t}});
            }
            if (!k) continue;
            for (uint32_t j = 0; j < 2; ++j) {
                const uint32_t a = start + 3*(k-1) + j;
                if (k > 1) idx.insert(idx.end(), {a,a+1,a+3});
                if (k < 4) idx.insert(idx.end(), {a+1,a+4,a+3});
            }
        }
    };
    for (int i = 0; i < shoots; ++i) {
        const float angle = i * 2.39996f + 0.35f * rnd();
        const glm::vec3 radial(std::cos(angle), 0, std::sin(angle));
        const glm::vec3 side = glm::cross(radial, up);
        const float reach = 0.13f + 0.62f * i / (shoots-1);
        const float rise = height * (1.0f - 0.77f*reach) * (0.78f + 0.35f*rnd());
        glm::vec3 a = radial * 0.055f;
        for (int k = 1; k <= 6; ++k) {
            const float t = k / 6.0f;
            const glm::vec3 b = radial * (0.055f + reach*t*(1.35f-0.35f*t))
                              + up * (rise*t) + side * (0.05f*(rnd()-0.5f));
            stem(a,b,0.011f - 0.008f*t);
            a = b;
            const glm::vec3 outward = glm::normalize(radial*0.62f + side*(k%2 ? 1.f : -1.f));
            const glm::vec3 twig = outward * (0.22f - 0.12f*t) + up*(0.05f + 0.09f*rnd());
            stem(b,b+twig,0.0035f);
            for (int pair = 0; pair < 3; ++pair) {
                const glm::vec3 origin = b + twig * ((pair+1)/3.0f);
                for (float sign : {-1.f,1.f}) {
                    const glm::vec3 dir = glm::normalize(outward * (0.45f + 0.25f*pair)
                        + sign*glm::cross(outward,up) + up*(0.12f+0.96f*rnd()));
                    leaf(origin, dir, 0.105f + 0.071f*rnd(), 0.56f + 0.34f*t + 0.10f*rnd());
                }
            }
            leaf(b+twig, glm::normalize(twig), 0.13f, 0.68f + 0.32f*t);
        }
    }
    mesh.upload(verts, idx);
}

// ---------------------------------------------------------------------------
//  野花网格：十字细茎 + 两片底叶 + 六瓣花冠 + 六边形花心
//  局部高度 0~1（实例 y 缩放 = 实际株高），单面薄片由渲染端关掉背面剔除
// ---------------------------------------------------------------------------
void buildFlowerMesh(Mesh& mesh) {
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;

    // ① 茎：两片十字交叉的细长四边形（任意角度都看得到，不会"消失"）
    for (int k = 0; k < 2; ++k) {
        const float a = (float)k * kPi * 0.5f;
        const glm::vec3 side(std::cos(a), 0.0f, std::sin(a));
        addQuad(verts, idx, glm::vec3(0.0f, 0.5f, 0.0f), side * 0.009f,
                glm::vec3(0.0f, 0.5f, 0.0f),
                glm::vec3(-std::sin(a), 0.0f, std::cos(a)), 1.0f, 0.0f, 0.35f);
    }

    // ② 底叶：两片贴地斜向外的小叶片（part=0）
    for (int k = 0; k < 2; ++k) {
        const float a = 0.9f + (float)k * 2.2f;
        const glm::vec3 dir(std::cos(a), 0.0f, std::sin(a));
        const glm::vec3 side(-std::sin(a), 0.0f, std::cos(a));
        addQuad(verts, idx, dir * 0.040f + glm::vec3(0.0f, 0.14f, 0.0f),
                dir * 0.045f, side * 0.011f, glm::vec3(0.0f, 1.0f, 0.0f), 0.85f, 0.0f, 0.55f);
    }

    // ③ 花冠：6 片花瓣从花心向外张开、外缘略上翘（part=1）
    const int petals = 6;
    for (int k = 0; k < petals; ++k) {
        const float a = 2.0f * kPi * (float)k / (float)petals + 0.15f;
        const glm::vec3 d(std::cos(a), 0.0f, std::sin(a));
        const glm::vec3 s(-std::sin(a), 0.0f, std::cos(a));
        const glm::vec3 inner = d * 0.016f + glm::vec3(0.0f, 0.985f, 0.0f);
        const glm::vec3 outer = d * 0.150f + glm::vec3(0.0f, 1.030f, 0.0f);
        const glm::vec3 nrm = glm::normalize(glm::cross(s, outer - inner));

        const uint32_t base = (uint32_t)verts.size();
        verts.push_back({inner - s * 0.018f, nrm, {0.0f, 1.0f}});
        verts.push_back({inner + s * 0.018f, nrm, {1.0f, 1.0f}});
        verts.push_back({outer + s * 0.030f, nrm, {1.0f, 1.0f}});
        verts.push_back({outer - s * 0.030f, nrm, {0.0f, 1.0f}});
        idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }

    // ④ 花心：小六边形（part=2，片元里画成暖黄色）
    const uint32_t centerBase = (uint32_t)verts.size();
    verts.push_back({glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), {0.5f, 2.0f}});
    for (int k = 0; k <= 6; ++k) {
        const float a = 2.0f * kPi * (float)k / 6.0f;
        verts.push_back({glm::vec3(std::cos(a) * 0.024f, 0.995f, std::sin(a) * 0.024f),
                         glm::vec3(0.0f, 1.0f, 0.0f), {0.5f, 2.0f}});
    }
    for (int k = 0; k < 6; ++k) {
        idx.insert(idx.end(), {centerBase, centerBase + 1 + (uint32_t)k, centerBase + 2 + (uint32_t)k});
    }

    mesh.upload(verts, idx);
}

// ---------------------------------------------------------------------------
//  撒点辅助：环形区随机、占位检查、实例数据打包
// ---------------------------------------------------------------------------
struct Footprint {
    glm::vec2 p;
    float     r;
};

glm::vec2 randomInAnnulus(float inner, float outer, std::mt19937& rng) {
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);
    const float a = 2.0f * kPi * u01(rng);
    // 面积加权：半径按 sqrt 采样，避免全部挤在内圈
    const float r = std::sqrt(inner * inner + u01(rng) * (outer * outer - inner * inner));
    return {std::cos(a) * r, std::sin(a) * r};
}

bool clearOf(const std::vector<Footprint>& occupied, const glm::vec2& p, float r) {
    for (const auto& f : occupied) {
        const glm::vec2 d = f.p - p;
        const float minD = f.r + r;
        if (glm::dot(d, d) < minD * minD) return false;
    }
    return true;
}

void pushInstance(std::vector<float>& out, const glm::vec3& pos, const glm::vec3& scale,
                  float yaw, float seed, float sway, float tint) {
    out.push_back(pos.x);   out.push_back(pos.y);   out.push_back(pos.z);
    out.push_back(scale.x); out.push_back(scale.y); out.push_back(scale.z);
    out.push_back(yaw);
    out.push_back(seed);    out.push_back(sway);    out.push_back(tint);
}

// ---------------------------------------------------------------------------
//  接地阴影贴片：一次性把每个石头/灌木的软阴影四边形烘进同一张网格
//    - 太阳仰角约 51°，石头只有 0.4 m 高、影子长度才 0.3 m，几何投影整块
//      藏在石头底下（屏幕上看不见），所以按太阳方位把贴片"拽"出来一点、沿光向拉长
//    - 顶点里：uv = 贴片局部坐标 [-1,1]²，法线长度 = 浓度（沿用烘焙 AO 的通道技巧）
// ---------------------------------------------------------------------------
void appendShadowQuad(std::vector<Vertex>& verts, std::vector<uint32_t>& idx,
                      const glm::vec3& pos, const glm::vec3& scale,
                      bool isRock, const glm::vec3& sunDir, float strength, float terrainRelief) {
    const glm::vec2 lightXZ(sunDir.x, sunDir.z);
    const glm::vec2 dir = (glm::length(lightXZ) > 1e-4f) ? -glm::normalize(lightXZ)
                                                         : glm::vec2(1.0f, 0.0f);
    const glm::vec2 side(-dir.y, dir.x);

    // 太阳越低影子越长（cot 仰角），限制上限，避免贴片拉得离谱
    const float cotElev = glm::clamp(glm::length(lightXZ) / std::max(sunDir.y, 0.15f), 0.0f, 2.6f);
    // 贴片要明显大于物体脚印：物体把中间挡掉后，只有露在轮廓外的一圈"根部暗部"看得见，
    // 那一圈才是"站在地上"的关键；再沿光向整体挪一点，让影子偏向背光侧
    const float footprint = isRock ? std::max(scale.x, scale.z) * 1.28f : scale.x * 0.83f;
    const float height    = isRock ? scale.y * 1.00f : scale.y * 0.95f;
    const float offset    = (isRock ? 0.18f : 0.14f) * cotElev * height;   // 沿光向"拽"出来的距离
    const float stretch   = 1.0f + 0.30f * cotElev;

    const glm::vec2 center(pos.x, pos.z);
    const glm::vec2 ax = side * footprint;                    // 贴片横向半轴
    const glm::vec2 ay = dir * (footprint * stretch);          // 贴片纵向半轴（沿光向拉长）
    const glm::vec2 c  = center + dir * offset;

    const glm::vec3 n(0.0f, strength, 0.0f);                  // 长度 = 浓度
    auto corner = [&](const glm::vec2& p2, const glm::vec2& uv) {
        const float y = Ground::heightAt(p2.x, p2.y, terrainRelief) + 0.032f;
        verts.push_back({{p2.x, y, p2.y}, n, uv});
    };

    const uint32_t base = (uint32_t)verts.size();
    corner(c - ax - ay, {-1.0f, -1.0f});
    corner(c + ax - ay, { 1.0f, -1.0f});
    corner(c + ax + ay, { 1.0f,  1.0f});
    corner(c - ax + ay, {-1.0f,  1.0f});
    idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}
} // namespace

// ---------------------------------------------------------------------------
void Decor::build(const DecorParams& p) {
    // 网格只在第一次构建：之后调参只重传实例数据，拖动滑块不会卡
    if (!meshesReady_) {
        buildRockMesh(rockMeshes_[0], 17u,  0.60f, 0.16f,  0.18f);
        buildRockMesh(rockMeshes_[1], 53u,  0.92f, 0.55f, -0.08f);
        buildRockMesh(rockMeshes_[2], 111u, 0.88f, 0.09f, -0.43f);
        buildShrubMesh(shrubMeshes_[0], 29u, 16, 0.90f);   // 密叶
        buildShrubMesh(shrubMeshes_[1], 91u, 12, 0.66f);   // 疏叶
        buildFlowerMesh(flowerMesh_);
        meshesReady_ = true;
    }

    rockCount_ = shrubCount_ = flowerCount_ = 0;
    rockInst_.fill(0);
    shrubInst_.fill(0);
    flowerInst_ = 0;
    grassAnchors_.clear();
    if (p.rocks <= 0 && p.shrubs <= 0 && p.flowers <= 0) return;

    std::mt19937 rng(p.seed | 1u);              // 种子 0 也给出稳定结果
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);
    auto rnd = [&](float a, float b) { return a + (b - a) * u01(rng); };

    const float inner = std::max(p.soilRadius + 0.30f, 1.4f);   // 土壤圈外才开始长
    const float outer = std::max(p.radius, inner + 1.2f);
    const float rockScale = std::max(p.rockScale, 0.1f);

    std::vector<Footprint> occupied;
    std::vector<std::vector<float>> rockData(kRockVariants);
    std::vector<std::vector<float>> shrubData(kShrubVariants);
    std::vector<float> flowerData;

    // ---- ① 石头：成堆分布（每堆 1~4 颗），近处更密，尺寸差异大 ----
    int rocksLeft = std::max(0, p.rocks);
    for (int tries = 0; rocksLeft > 0 && tries < 4000; ++tries) {
        const glm::vec2 c = randomInAnnulus(inner + 0.30f, outer, rng);
        const int group = 1 + (int)(u01(rng) * 4.0f);
        for (int i = 0; i < group && rocksLeft > 0; ++i) {
            const float ang = rnd(0.0f, 2.0f * kPi);
            const float off = std::sqrt(u01(rng)) * rnd(0.15f, 0.85f) * rockScale;
            const glm::vec2 q = c + glm::vec2(std::cos(ang), std::sin(ang)) * off;
            const float qd = glm::length(q);
            if (qd < inner || qd > outer) continue;

            const float s = (i == 0 ? rnd(0.16f, 0.32f) : rnd(0.045f, 0.14f)) * rockScale;
            const float foot = s * 1.15f;
            if (!clearOf(occupied, q, foot * 0.70f)) continue;

            // 三个方向独立随机：有的矮胖、有的扁长，防止一眼看出是同一个模型
            const glm::vec3 scale(s * rnd(0.85f, 1.35f), s * rnd(0.55f, 1.00f), s * rnd(0.85f, 1.35f));
            const float yaw = rnd(0.0f, 2.0f * kPi);
            const int variant = std::min(kRockVariants - 1, (int)(u01(rng) * (float)kRockVariants));
            const float groundY = Ground::heightAt(q.x, q.y, p.terrainRelief);
            pushInstance(rockData[variant], glm::vec3(q.x, groundY - 0.16f * s, q.y), scale,
                         yaw, u01(rng), 0.0f, u01(rng));

            occupied.push_back({q, foot * 0.95f});
            grassAnchors_.push_back({q, foot * 0.92f, 0});
            ++rockCount_;
            --rocksLeft;
        }
    }

    // ---- ② 灌木：几丛扎堆（自然群落感），彼此留出间距 ----
    int shrubsLeft = std::max(0, p.shrubs);
    for (int tries = 0; shrubsLeft > 0 && tries < 3000; ++tries) {
        const glm::vec2 c = randomInAnnulus(inner + 0.70f, std::max(outer - 0.4f, inner + 0.8f), rng);
        const int group = 1 + (int)(u01(rng) * 3.0f);
        for (int i = 0; i < group && shrubsLeft > 0; ++i) {
            const glm::vec2 q = c + glm::vec2(rnd(-1.6f, 1.6f), rnd(-1.6f, 1.6f));
            const float qd = glm::length(q);
            if (qd < inner || qd > outer) continue;
            if (!clearOf(occupied, q, 0.65f)) continue;

            const float sxz = rnd(0.40f, 0.78f);
            const float sy  = sxz * rnd(0.62f, 1.12f);
            const int variant = (u01(rng) < 0.55f) ? 0 : 1;
            const float groundY = Ground::heightAt(q.x, q.y, p.terrainRelief);
            pushInstance(shrubData[variant], glm::vec3(q.x, groundY - 0.04f, q.y),
                         glm::vec3(sxz, sy, sxz * rnd(0.68f, 1.0f)), rnd(0.0f, 2.0f * kPi),
                         u01(rng), 0.35f, u01(rng));   // 灌木摆幅比野花小

            occupied.push_back({q, 0.55f});
            grassAnchors_.push_back({q, sxz * 0.65f, 1});
            ++shrubCount_;
            --shrubsLeft;
        }
    }

    // ---- ③ 野花：成片生长（每片 8~17 株），避开石头与灌木 ----
    int flowersLeft = std::max(0, p.flowers);
    for (int tries = 0; flowersLeft > 0 && tries < 6000; ++tries) {
        const glm::vec2 c = randomInAnnulus(inner + 0.15f, outer, rng);
        const int group = 8 + (int)(u01(rng) * 10.0f);
        for (int i = 0; i < group && flowersLeft > 0; ++i) {
            const glm::vec2 q = c + glm::vec2(rnd(-1.3f, 1.3f), rnd(-1.3f, 1.3f));
            const float qd = glm::length(q);
            if (qd < inner || qd > outer) continue;
            if (!clearOf(occupied, q, 0.09f)) continue;

            const float h = rnd(0.18f, 0.38f);            // 株高 18~38 cm
            const float w = h * rnd(0.80f, 1.15f);
            const float groundY = Ground::heightAt(q.x, q.y, p.terrainRelief);
            pushInstance(flowerData, glm::vec3(q.x, groundY - 0.01f, q.y),
                         glm::vec3(w, h, w), rnd(0.0f, 2.0f * kPi),
                         u01(rng), 1.0f, u01(rng));      // sway=1：野花最软

            occupied.push_back({q, 0.09f});
            grassAnchors_.push_back({q, 0.03f, 2});
            ++flowerCount_;
            --flowersLeft;
        }
    }

    // ---- 上传实例数据（空数据也合法：draw 会跳过 count<=0 的调用） ----
    for (int i = 0; i < kRockVariants; ++i) {
        rockInst_[i] = (int)(rockData[i].size() / kStride);
        rockMeshes_[i].uploadInstances(rockData[i], kInstanceLayout, rockInst_[i]);
    }
    for (int i = 0; i < kShrubVariants; ++i) {
        shrubInst_[i] = (int)(shrubData[i].size() / kStride);
        shrubMeshes_[i].uploadInstances(shrubData[i], kInstanceLayout, shrubInst_[i]);
    }
    flowerInst_ = (int)(flowerData.size() / kStride);
    flowerMesh_.uploadInstances(flowerData, kInstanceLayout, flowerInst_);

    // ---- 接地阴影贴片：把每颗石头/灌木的软阴影四边形烘成一张静态网格（一次 draw 画完） ----
    std::vector<Vertex> shadowVerts;
    std::vector<uint32_t> shadowIdx;
    shadowVerts.reserve((size_t)(rockCount_ + shrubCount_) * 4);
    shadowIdx.reserve((size_t)(rockCount_ + shrubCount_) * 6);
    for (const auto& rockVariant : rockData) {
        for (size_t i = 0; i + kStride <= rockVariant.size(); i += kStride) {
            const glm::vec3 pos(rockVariant[i], rockVariant[i + 1], rockVariant[i + 2]);
            const glm::vec3 scl(rockVariant[i + 3], rockVariant[i + 4], rockVariant[i + 5]);
            appendShadowQuad(shadowVerts, shadowIdx, pos, scl, true, shadowSun_, 1.00f, p.terrainRelief);
        }
    }
    for (const auto& shrubVariant : shrubData) {
        for (size_t i = 0; i + kStride <= shrubVariant.size(); i += kStride) {
            const glm::vec3 pos(shrubVariant[i], shrubVariant[i + 1], shrubVariant[i + 2]);
            const glm::vec3 scl(shrubVariant[i + 3], shrubVariant[i + 4], shrubVariant[i + 5]);
            appendShadowQuad(shadowVerts, shadowIdx, pos, scl, false, shadowSun_, 0.46f, p.terrainRelief);
        }
    }
    shadowMesh_.upload(shadowVerts, shadowIdx);
}

void Decor::drawRocks() const {
    for (int i = 0; i < kRockVariants; ++i)
        if (rockInst_[i] > 0) rockMeshes_[i].drawInstanced(rockInst_[i]);
}

void Decor::drawShrubs() const {
    for (int i = 0; i < kShrubVariants; ++i)
        if (shrubInst_[i] > 0) shrubMeshes_[i].drawInstanced(shrubInst_[i]);
}

void Decor::drawFlowers() const {
    if (flowerInst_ > 0) flowerMesh_.drawInstanced(flowerInst_);
}

void Decor::drawShadows() const {
    shadowMesh_.draw();
}
