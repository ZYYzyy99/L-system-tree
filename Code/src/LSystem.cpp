#include "LSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <sstream>

namespace {
constexpr float  kPi = 3.14159265358979f;
constexpr size_t kMaxProgramLength = 4000000;   // 字符串爆炸保护

// 罗德里格斯旋转：把 v 绕单位轴 axis 转 rad 弧度
glm::vec3 rotateAround(const glm::vec3& v, const glm::vec3& axis, float rad) {
    const float c = std::cos(rad), s = std::sin(rad);
    return v * c + glm::cross(axis, v) * s + axis * glm::dot(axis, v) * (1.0f - c);
}

// 海龟状态：位置 + 三个正交方向 + 尺寸
struct Turtle {
    glm::vec3 pos{0.0f};
    glm::vec3 H{0.0f, 1.0f, 0.0f};   // heading 前进方向
    glm::vec3 L{-1.0f, 0.0f, 0.0f};  // left
    glm::vec3 U{0.0f, 0.0f, 1.0f};   // up
    float length = 1.0f;
    float radius = 0.1f;
    float texV   = 0.0f;   // 沿枝条累积的长度，用于贴图 v 坐标
    int   depth  = 0;
};

// 转完再正交化，防止几十次旋转后三轴不垂直、树长歪
void orthonormalize(Turtle& t) {
    t.H = glm::normalize(t.H);
    t.L = glm::normalize(glm::cross(t.U, t.H));
    t.U = glm::normalize(glm::cross(t.H, t.L));
}

// 向光性：让 H 稍微往 +Y 偏，树才会往上长
void applyTropism(Turtle& t, float tropism) {
    if (tropism <= 0.0f) return;
    t.H = glm::normalize(t.H + glm::vec3(0.0f, 1.0f, 0.0f) * tropism);
    t.L = glm::normalize(glm::cross(t.U, t.H));
    t.U = glm::normalize(glm::cross(t.H, t.L));
}
} // namespace

// ---------------------------------------------------------------------------
void Skeleton::computeBounds() {
    boundsMin = glm::vec3(std::numeric_limits<float>::max());
    boundsMax = glm::vec3(std::numeric_limits<float>::lowest());
    for (const auto& s : branches) {
        boundsMin = glm::min(boundsMin, glm::min(s.a, s.b));
        boundsMax = glm::max(boundsMax, glm::max(s.a, s.b));
    }
    for (const auto& l : leaves) {
        boundsMin = glm::min(boundsMin, l.position);
        boundsMax = glm::max(boundsMax, l.position);
    }
    if (branches.empty() && leaves.empty()) {
        boundsMin = glm::vec3(0.0f);
        boundsMax = glm::vec3(1.0f);
    }
}

float Skeleton::radius() const {
    const glm::vec3 c = center();
    float r = 0.0f;
    for (const auto& s : branches) r = std::max(r, glm::distance(c, s.b));
    for (const auto& l : leaves)   r = std::max(r, glm::distance(c, l.position));
    return std::max(r, 1.0f);
}

// ---------------------------------------------------------------------------
//  随机生成文法：从模板池里挑 3 条作为 A 的候选产生式
// ---------------------------------------------------------------------------
void LSystem::buildRules(const LSystemParams& p) {
    std::mt19937 rng(p.seed);
    rules_.clear();
    axiom_ = "A";

    std::vector<std::string> pool = {
        "F[&A][^A]",      "F[+A][-A]",       "F[&A][^A][/A]",
        "F[+A][-A]F[&A]", "FF[&A][^A]",      "F[&+A][^-A]",
        "F[&A]F[^A]",     "F[^A][&A][+A]",   "F[\\A][/A][&A]",
        "F[&A][^A][+A][-A]",
    };
    std::shuffle(pool.begin(), pool.end(), rng);
    for (int i = 0; i < 3; ++i) rules_['A'].push_back(pool[i]);

    std::ostringstream oss;
    oss << "axiom: " << axiom_ << "\n";
    for (const auto& kv : rules_) {
        oss << kv.first << " ->";
        for (size_t i = 0; i < kv.second.size(); ++i)
            oss << (i ? " | " : " ") << kv.second[i];
        oss << "   (stochastic)\n";
    }
    grammarText_ = oss.str();
}

// ---------------------------------------------------------------------------
//  字符串重写：并行替换，不能原地改
// ---------------------------------------------------------------------------
std::string LSystem::expand(const LSystemParams& p) const {
    std::string cur = axiom_;

    for (int it = 0; it < p.iterations; ++it) {
        std::string next;
        next.reserve(cur.size() * 3);
        std::mt19937 rng(p.seed * 7919u + static_cast<unsigned>(it) * 104729u);

        for (char c : cur) {
            auto found = rules_.find(c);
            if (found != rules_.end() && !found->second.empty()) {
                const auto& alts = found->second;
                next += alts[rng() % alts.size()];   // 随机挑一条候选
            } else {
                next.push_back(c);
            }
            if (next.size() > kMaxProgramLength) {
                std::fprintf(stderr, "[LSystem] program too long, truncated\n");
                return next;
            }
        }
        cur.swap(next);
    }

    // 迭代结束：剩余的 A 全部变成叶簇
    for (char& c : cur)
        if (c == 'A') c = 'L';

    return cur;
}

// ---------------------------------------------------------------------------
//  海龟解释：字符串 -> 线段 + 叶子
// ---------------------------------------------------------------------------
Skeleton LSystem::interpret(const LSystemParams& p, const std::string& program) const {
    Skeleton skel;
    skel.branches.reserve(program.size() / 4 + 16);
    skel.leaves.reserve(program.size() / 8 + 16);

    std::mt19937 rng(p.seed * 37u + 12345u);
    std::uniform_real_distribution<float> uni(0.0f, 1.0f);

    Turtle t;
    t.length = p.trunkLength;
    t.radius = p.trunkRadius;

    std::vector<Turtle> stack;

    for (char c : program) {
        const float jitter = (uni(rng) * 2.0f - 1.0f) * p.angleDeg * 0.2f;
        const float ang = glm::radians(p.angleDeg) + glm::radians(jitter);

        switch (c) {
        case 'F': {
            orthonormalize(t);
            const glm::vec3 end = t.pos + t.H * t.length;

            Segment s;
            s.a = t.pos;
            s.b = end;
            s.ref = t.L;
            s.r0 = std::max(t.radius, 0.002f);
            s.r1 = std::max(t.radius * p.radiusScale, 0.0015f);
            s.depth = t.depth;
            s.v0 = t.texV;
            s.v1 = t.texV + t.length;
            skel.branches.push_back(s);

            t.pos = end;
            t.radius = s.r1;
            t.length *= p.lengthScale;
            t.texV = s.v1;
            break;
        }
        case 'f':
            orthonormalize(t);
            t.pos += t.H * t.length;
            t.length *= p.lengthScale;
            break;

        case '+': orthonormalize(t); t.H = rotateAround(t.H, t.U, +ang); t.L = rotateAround(t.L, t.U, +ang); t.U = rotateAround(t.U, t.U, +ang); applyTropism(t, p.tropism); break;
        case '-': orthonormalize(t); t.H = rotateAround(t.H, t.U, -ang); t.L = rotateAround(t.L, t.U, -ang); t.U = rotateAround(t.U, t.U, -ang); applyTropism(t, p.tropism); break;
        case '&': orthonormalize(t); t.H = rotateAround(t.H, t.L, +ang); t.U = rotateAround(t.U, t.L, +ang); applyTropism(t, p.tropism); break;
        case '^': orthonormalize(t); t.H = rotateAround(t.H, t.L, -ang); t.U = rotateAround(t.U, t.L, -ang); applyTropism(t, p.tropism); break;
        case '\\': orthonormalize(t); t.L = rotateAround(t.L, t.H, +ang); t.U = rotateAround(t.U, t.H, +ang); break;
        case '/': orthonormalize(t); t.L = rotateAround(t.L, t.H, -ang); t.U = rotateAround(t.U, t.H, -ang); break;

        case '[':
            stack.push_back(t);
            t.depth += 1;
            break;

        case ']':
            if (!stack.empty()) {
                t = stack.back();
                stack.pop_back();
            }
            break;

        case 'L': {
            orthonormalize(t);
            // 6 片叶子绕枝条一圈（黄金角错开），像叶簇一样张开
            for (int k = 0; k < 6; ++k) {
                const float a2 = 6.2831853f * (float)k / 6.0f + uni(rng) * 0.45f;
                const glm::vec3 tangent = glm::normalize(std::cos(a2) * t.L + std::sin(a2) * t.U);

                glm::vec3 n = t.H * 0.45f + glm::vec3(0.0f, 1.0f, 0.0f) * 0.90f +
                              tangent * ((uni(rng) - 0.5f) * 0.8f);
                if (glm::length(n) < 1e-4f) n = glm::vec3(0.0f, 1.0f, 0.0f);

                LeafSite leaf;
                leaf.position = t.pos + tangent * (0.02f + 0.10f * uni(rng));
                leaf.normal   = glm::normalize(n);
                leaf.tangent  = tangent;
                leaf.size     = p.leafSize * (0.60f + 0.60f * uni(rng));
                leaf.cut      = uni(rng);
                skel.leaves.push_back(leaf);
            }
            break;
        }
        default:
            break;
        }
    }

    // ---- 沿外围枝条再散布叶子：形成"从枝头发散一片片"的层次 ----
    int maxDepth = 0;
    for (const auto& b : skel.branches) maxDepth = std::max(maxDepth, b.depth);

    for (const auto& b : skel.branches) {
        const int rel = maxDepth - b.depth;
        if (rel > 2) continue;                     // 只看最外层两级枝条

        const glm::vec3 dir = glm::normalize(b.b - b.a);
        glm::vec3 ref = b.ref - dir * glm::dot(b.ref, dir);
        if (glm::length(ref) < 1e-4f) continue;
        ref = glm::normalize(ref);
        const glm::vec3 bin = glm::normalize(glm::cross(dir, ref));

        const int n = (rel == 0) ? 11 : 4;
        for (int k = 0; k < n; ++k) {
            const float tt = 0.25f + 0.75f * uni(rng);
            const glm::vec3 pos = b.a + (b.b - b.a) * tt;

            const float a2 = uni(rng) * 2.0f * kPi;
            const glm::vec3 tangent = glm::normalize(std::cos(a2) * ref + std::sin(a2) * bin);
            glm::vec3 nrm = tangent * 0.85f + glm::vec3(0.0f, 1.0f, 0.0f) * 0.55f + dir * 0.15f;
            if (glm::length(nrm) < 1e-4f) nrm = glm::vec3(0.0f, 1.0f, 0.0f);

            LeafSite leaf;
            leaf.position = pos + tangent * 0.04f;
            leaf.normal   = glm::normalize(nrm);
            leaf.tangent  = tangent;
            leaf.size     = p.leafSize * (0.55f + 0.60f * uni(rng));
            leaf.cut      = uni(rng);
            skel.leaves.push_back(leaf);
        }
    }

    skel.computeBounds();
    return skel;
}

// ---------------------------------------------------------------------------
Skeleton LSystem::generate(const LSystemParams& p) {
    buildRules(p);
    return interpret(p, expand(p));
}




