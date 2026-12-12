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
    int   axisSegments = 0;
    int   parent = -1;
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

    if (p.sakura) {
        // 每层错开三根主枝，短主轴和横向分叉形成宽冠。
        axiom_ = "FA";
        rules_['A'] = {"[&B]|[&B]|[&B]F|A"};
        rules_['B'] = {"F[+B][-B]", "F[&B][+B][-B]", "F[+B]F[-B]"};
        grammarText_ = "axiom: FA\nA -> [&B]|[&B]|[&B]F|A\n"
                       "B -> F[+B][-B] | F[&B][+B][-B] | F[+B]F[-B]\n";
        return;
    }
    if (p.improvedSkeleton) {
        // A 保留主轴，在不同高度发出侧枝；B 递归产生侧枝骨架。
        // | 绕前进轴转黄金角，使各层主枝错开，而非挤在同一平面。
        axiom_ = "FA";
        rules_['A'] = {"[&B]F|A"};
        rules_['B'] = {"F[+B][-B]", "F[&B][+B][-B]", "F[+B]F[-B]"};
        grammarText_ = "axiom: FA\nA -> [&B]F|A\n"
                       "B -> F[+B][-B] | F[&B][+B][-B] | F[+B]F[-B] (stochastic)\n"
                       "|: golden-angle roll\n";
        return;
    }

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
        if (c == 'A' || (p.improvedSkeleton && c == 'B')) c = 'L';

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
    const bool hierarchy = p.improvedSkeleton && p.branchHierarchy;
    t.length = p.improvedSkeleton ? p.firstBranchHeight : p.trunkLength;
    // 所有段半径都从 baseRadius 逐级推导，乘 trunkThickness 即可全局控制树干粗细
    const float baseRadius = p.trunkRadius * (hierarchy ? p.trunkStrength : 1.0f) * p.trunkThickness;
    t.radius = baseRadius;
    bool firstSegment = true;

    std::vector<Turtle> stack;

    for (char c : program) {
        const float jitter = (uni(rng) * 2.0f - 1.0f) * p.angleDeg * 0.2f;
        const float spread = p.improvedSkeleton && t.depth == 1 ? p.crownSpread : 1.0f;
        const float ang = (glm::radians(p.angleDeg) + glm::radians(jitter)) * spread;

        switch (c) {
        case 'F': {
            orthonormalize(t);
            if (p.sakura && t.depth > 0) {
                // 压低高处的枝条，限制低枝向下钻入地面。
                t.H.y = std::clamp(t.H.y, t.pos.y < 1.2f ? 0.18f : -0.17f,
                                   t.pos.y > 3.8f ? 0.28f : 0.82f);
                orthonormalize(t);
            }
            const glm::vec3 end = t.pos + t.H * t.length;

            Segment s;
            s.a = t.pos;
            s.b = end;
            s.ref = t.L;
            s.r0 = std::max(t.radius, 0.002f);
            s.r1 = std::max(t.radius * p.radiusScale, 0.0015f);
            if (hierarchy) {
                if (t.depth == 0) {
                    // 主干按轴向进度连续收尖，避免每遇到 F 都骤减到细枝尺寸。
                    const float progress = static_cast<float>(++t.axisSegments) /
                                           static_cast<float>(p.iterations + 1);
                    s.r1 = std::max(baseRadius * std::pow(std::max(1.0f - progress, 0.0f), 0.85f), 0.0015f);
                } else {
                    s.r1 = std::max(t.radius * p.segmentTaper, 0.0015f);
                }
            }
            s.depth = t.depth;
            s.parent = t.parent;
            s.v0 = t.texV;
            s.v1 = t.texV + t.length;
            skel.branches.push_back(s);
            t.parent = static_cast<int>(skel.branches.size()) - 1;

            t.pos = end;
            t.radius = s.r1;
            t.length *= hierarchy && t.depth > 0 ? p.branchInternodeScale : p.lengthScale;
            if (p.improvedSkeleton && firstSegment) {
                // 裸干高度独立于冠内枝段长度，降低分枝点不压缩整棵树。
                t.length = p.trunkLength * (p.sakura ? 0.48f : 0.60f);
            }
            firstSegment = false;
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
        case '|': {
            const float roll = glm::radians(137.50776f + (uni(rng) - 0.5f) * 16.0f);
            t.L = rotateAround(t.L, t.H, roll);
            t.U = rotateAround(t.U, t.H, roll);
            orthonormalize(t);
            break;
        }

        case '[':
            stack.push_back(t);
            t.depth += 1;
            if (hierarchy) {
                // 分叉的尺度缩放与同一枝条的延伸缩放分开。
                t.radius = std::max(t.radius * p.childRadiusScale, 0.002f);
                t.length *= t.depth == 1 ? p.primaryLengthScale : p.childLengthScale;
                if (p.sakura && t.depth == 1) t.length *= 1.28f;
            }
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

    if (hierarchy && p.distributedLeaves) {
        // 保留上方解释过程的随机数消耗，避免调叶量时连骨架也发生变化。
        // 新分布使用独立随机流，按每根细枝自己的到梢距离选择着叶区域。
        std::vector<int> tipDistance(skel.branches.size(), 0);
        std::vector<int> childCount(skel.branches.size(), 0);
        for (const auto& b : skel.branches) if (b.parent >= 0) ++childCount[b.parent];
        for (size_t i = 0; i < childCount.size(); ++i)
            if (childCount[i] > 0) tipDistance[i] = 1000000;
        for (int i = static_cast<int>(skel.branches.size()) - 1; i >= 0; --i) {
            const int parent = skel.branches[i].parent;
            if (parent >= 0) tipDistance[parent] = std::min(tipDistance[parent], tipDistance[i] + 1);
        }
        skel.leaves.clear();
        std::mt19937 leafRng(p.seed ^ 0x9e3779b9u);
        auto random = [&]() { return uni(leafRng); };
        constexpr size_t maxLeaves = 120000;
        for (size_t i = 0; i < skel.branches.size() && skel.leaves.size() < maxLeaves; ++i) {
            const auto& b = skel.branches[i];
            const bool cherryTip = p.sakura && b.depth > 0 && tipDistance[i] == 0;
            const float maxRadius = p.leafBearingRadius * (p.sakura ? p.trunkThickness : 1.0f);
            if (!cherryTip && (tipDistance[i] > 3 || (b.r0 + b.r1) * 0.5f > maxRadius)) continue;
            const float length = glm::length(b.b - b.a);
            const glm::vec3 dir = (b.b - b.a) / length;
            const glm::vec3 ref = glm::normalize(b.ref - dir * glm::dot(b.ref, dir));
            const glm::vec3 bin = glm::normalize(glm::cross(dir, ref));
            const int count = std::clamp(static_cast<int>(std::ceil(length * p.leavesPerMeter)), 3, 64);
            const float phase = random() * 2.0f * kPi;
            for (int k = 0; k < count && skel.leaves.size() < maxLeaves; ++k) {
                const float tLeaf = 0.05f + 0.90f * (k + random()) / count;
                const float angle = phase + k * glm::radians(137.50776f) + (random() - 0.5f) * 0.35f;
                const glm::vec3 radial = std::cos(angle) * ref + std::sin(angle) * bin;
                const glm::vec3 up = glm::normalize(radial * 0.85f + glm::vec3(0,1,0) * 0.40f + dir * 0.12f);
                glm::vec3 normal = glm::vec3(0,1,0) + radial * 0.25f;
                normal -= up * glm::dot(normal, up);
                if (glm::length(normal) < 1e-4f) normal = glm::cross(up, ref);
                LeafSite leaf;
                const float radius = b.r0 * (1.0f - tLeaf) + b.r1 * tLeaf;
                leaf.attachment = b.a + (b.b - b.a) * tLeaf;
                leaf.position = leaf.attachment + radial * (radius + 0.018f + random() * 0.035f);
                leaf.normal = glm::normalize(normal);
                leaf.tangent = glm::normalize(glm::cross(up, leaf.normal));
                leaf.size = p.leafSize * (0.70f + 0.50f * random());
                leaf.cut = random();
                leaf.rotation = random() * 0.50f; // 小幅旋转，保留叶柄从枝条向外展开的方向
                skel.leaves.push_back(leaf);
            }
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
