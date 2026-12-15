#include "Tree.h"
#include <algorithm>
#include "TreeGeometry.h"
#include <cmath>
#include <vector>


namespace {
// 在关节处补一个低模小球：两个圆盘朝向不同时，用球体把楔形缝填上
void appendSphere(std::vector<Vertex>& verts, std::vector<uint32_t>& idx,
                  const glm::vec3& c, float r, int rings, int segs) {
    const uint32_t base = (uint32_t)verts.size();
    for (int i = 0; i <= rings; ++i) {
        const float phi = 3.14159265f * (float)i / rings;
        for (int j = 0; j <= segs; ++j) {
            const float theta = 6.2831853f * (float)j / segs;
            const glm::vec3 n(std::sin(phi) * std::cos(theta), std::cos(phi),
                              std::sin(phi) * std::sin(theta));
            Vertex v;
            v.position = c + n * r;
            v.normal = n;
            v.uv = glm::vec2((float)j / segs, (float)i / rings);
            verts.push_back(v);
        }
    }
    for (int i = 0; i < rings; ++i) {
        for (int j = 0; j < segs; ++j) {
            const uint32_t a = base + (uint32_t)i * (segs + 1) + j;
            const uint32_t b = a + (uint32_t)segs + 1;
            idx.push_back(a);     idx.push_back(a + 1); idx.push_back(b);
            idx.push_back(a + 1); idx.push_back(b + 1); idx.push_back(b);
        }
    }
}
} // namespace
// ---------------------------------------------------------------------------
void Tree::rebuild(const LSystemParams& p) {
    lsys_.buildRules(p);
    skel_ = lsys_.interpret(p, lsys_.expand(p));
    grammar_ = lsys_.grammarText();

    const bool refined=p.improvedSkeleton && p.branchHierarchy && p.distributedLeaves && p.refinedMesh;
    buildTrunk(skel_.branches, 12, refined, p.rootFlare, p.seed);   // 12 面圆柱：比原来 8 面更平滑
    buildLeaves(skel_.leaves, refined);

    // 缓存树冠中心与半径：供球面法线/冠心 AO 与风场暴露度复用，避免每帧重复遍历全部叶位
    crownCenter_   = skel_.center();
    crownRadius_   = std::max(skel_.radius() * 0.65f, 0.5f);
    crownRadiusXZ_ = 0.5f;
    if (!skel_.leaves.empty()) {
        glm::vec3 sum(0.0f);
        for (const auto& s : skel_.leaves) sum += s.position;
        crownCenter_ = sum / (float)skel_.leaves.size();
        float max3D = 0.5f, maxXZ = 0.5f;
        for (const auto& s : skel_.leaves) {
            max3D = std::max(max3D, glm::length(s.position - crownCenter_));
            maxXZ = std::max(maxXZ, glm::length(glm::vec2(s.position.x, s.position.z)));
        }
        crownRadius_   = max3D;
        crownRadiusXZ_ = maxXZ;
    }
}

// ---------------------------------------------------------------------------
//  每段枝干生成一个圆柱管，全部合并到一个 Mesh
// ---------------------------------------------------------------------------
void Tree::buildTrunk(const std::vector<Segment>& segs, int sides, bool refined, float rootFlare, unsigned seed) {
    if(refined) {
        const auto mesh=buildBranchGeometry(segs,rootFlare,seed);
        trunkMesh_.upload(mesh.vertices,mesh.indices);
        return;
    }
    std::vector<Vertex>  verts;
    std::vector<uint32_t> idx;
    verts.reserve(segs.size() * sides * 2);
    idx.reserve(segs.size() * sides * 6);

    const float twoPi = 6.2831853071795864f;

    for (const auto& s : segs) {
        const glm::vec3 dir = glm::normalize(s.b - s.a);

        // 用 Segment 自带的 ref 构造稳定标架，否则纹理/法线会沿枝条拧麻花
        glm::vec3 ref = s.ref - dir * glm::dot(s.ref, dir);
        if (glm::length(ref) < 1e-4f) {
            ref = std::fabs(dir.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            ref = ref - dir * glm::dot(ref, dir);
        }
        ref = glm::normalize(ref);
        const glm::vec3 binormal = glm::normalize(glm::cross(dir, ref));

        const uint32_t base = (uint32_t)verts.size();

        for (int i = 0; i <= sides; ++i) {
            const float t   = (float)i / sides;
            const float ang = t * twoPi;
            const glm::vec3 n = std::cos(ang) * ref + std::sin(ang) * binormal;

            Vertex va;
            va.position = s.a + n * s.r0;
            va.normal   = n;
            va.uv       = glm::vec2(t, s.v0);
            verts.push_back(va);

            Vertex vb;
            vb.position = s.b + n * s.r1;
            vb.normal   = n;
            vb.uv       = glm::vec2(t, s.v1);
            verts.push_back(vb);
        }

        // 关节补球（半径略大 2%，保证严丝合缝）
        appendSphere(verts, idx, s.a, s.r0 * 1.02f, 5, 8);

        for (int i = 0; i < sides; ++i) {
            const uint32_t a0 = base + (uint32_t)i * 2;
            const uint32_t b0 = a0 + 1;
            const uint32_t a1 = a0 + 2;
            const uint32_t b1 = a0 + 3;
            // 逆时针朝外，配合背面剔除才不会看到管子内壁
            idx.push_back(a0); idx.push_back(a1); idx.push_back(b0);
            idx.push_back(a1); idx.push_back(b1); idx.push_back(b0);
        }
    }
    trunkMesh_.upload(verts, idx);
}

// ---------------------------------------------------------------------------
//  叶子：基础几何是十字交叉的两片四边形，位置/朝向走实例属性
// ---------------------------------------------------------------------------
void Tree::buildLeaves(const std::vector<LeafSite>& leaves, bool refined) {
    const float w = 0.5f;
    std::vector<Vertex>  verts;
    std::vector<uint32_t> idx;

    auto push = [&](float x, float y, float z, float u, float v) {
        Vertex vt;
        vt.position = glm::vec3(x, y, z);
        vt.normal   = glm::vec3(0.0f, 0.0f, 1.0f);
        vt.uv       = glm::vec2(u, v);
        verts.push_back(vt);
    };

    // 单片四边形（掌状叶本身有明确正面，不需要十字补齐）
    push(-w, 0.0f, 0.0f, 0.0f, 0.0f);  push(w, 0.0f, 0.0f, 1.0f, 0.0f);
    push(w, 1.0f, 0.0f, 1.0f, 1.0f);   push(-w, 1.0f, 0.0f, 0.0f, 1.0f);

    idx = {0,1,2, 0,2,3};
    if(refined) {
        const auto mesh=buildCurvedLeafGeometry();
        leafMesh_.upload(mesh.vertices,mesh.indices);
    } else leafMesh_.upload(verts, idx);

    std::vector<float> data;
    data.reserve(leaves.size() * 12);
    for (size_t i = 0; i < leaves.size(); ++i) {
        const auto& l = leaves[i];
        const float rot = l.rotation >= 0.0f ? l.rotation : (float)((i * 2654435761u) % 6283u) * 0.001f;

        data.push_back(l.position.x); data.push_back(l.position.y); data.push_back(l.position.z);
        data.push_back(l.normal.x);   data.push_back(l.normal.y);   data.push_back(l.normal.z);
        data.push_back(l.tangent.x);  data.push_back(l.tangent.y);  data.push_back(l.tangent.z);
        data.push_back(l.size);
        data.push_back(rot);
        data.push_back(l.cut);
    }

    const std::vector<InstanceAttrib> attribs = {{3,3},{4,3},{5,3},{6,1},{7,1},{8,1}};
    leafMesh_.uploadInstances(data, attribs, (int)leaves.size());
}

void Tree::drawTrunk() const  { trunkMesh_.draw(); }
void Tree::drawLeaves() const { leafMesh_.drawInstanced(leafCount()); }
