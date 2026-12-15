#include "TreeGeometry.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
constexpr float pi=3.14159265358979323846f;
glm::vec3 projectedRef(glm::vec3 ref,const glm::vec3& axis) {
    ref-=axis*glm::dot(ref,axis);
    if(glm::length(ref)<1e-5f) {
        ref=std::fabs(axis.y)<0.9f ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
        ref-=axis*glm::dot(ref,axis);
    }
    return glm::normalize(ref);
}
void addJoint(TreeGeometry& mesh,const glm::vec3& center,float radius,
              const glm::vec3& axis,const glm::vec3& ref,float texV) {
    constexpr int rings=6,sides=12;
    const uint32_t start=static_cast<uint32_t>(mesh.vertices.size());
    const glm::vec3 bin=glm::normalize(glm::cross(axis,ref));
    mesh.vertices.push_back({center+axis*radius,axis,{0.5f,texV+radius}});
    for(int ring=1;ring<rings;++ring) {
        const float phi=pi*ring/rings;
        for(int j=0;j<=sides;++j) {
            const float theta=2*pi*j/sides;
            const glm::vec3 n=axis*std::cos(phi)+std::sin(phi)*(ref*std::cos(theta)-bin*std::sin(theta));
            mesh.vertices.push_back({center+n*radius,n,{1.0f-static_cast<float>(j)/sides,texV+radius*std::cos(phi)}});
        }
    }
    const uint32_t bottom=static_cast<uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({center-axis*radius,-axis,{0.5f,texV-radius}});
    for(int j=0;j<sides;++j) {
        mesh.indices.insert(mesh.indices.end(),{start,start+2u+j,start+1u+j});
        const uint32_t last=start+1+(rings-2)*(sides+1)+j;
        mesh.indices.insert(mesh.indices.end(),{bottom,last,last+1});
    }
    for(int ring=0;ring<rings-2;++ring) for(int j=0;j<sides;++j) {
        const uint32_t a=start+1+ring*(sides+1)+j,b=a+sides+1;
        mesh.indices.insert(mesh.indices.end(),{a,a+1,b,a+1,b+1,b});
    }
}

// 以地面为基准生成半椭圆截面。两侧和末端埋入土中，根脊从主干向外逐渐降低。
struct Root {
    glm::vec3 start, direction;
    float length, width, height, bend, phase;

    glm::vec3 side() const { return glm::vec3(-direction.z, 0, direction.x); }

    glm::vec3 center(float t) const {
        float offset = bend*t*(std::sin(5.0f*t+phase) + 0.32f*std::sin(11.0f*t+phase));
        return start + direction*(length*t) + side()*offset;
    }
};

void addRoot(TreeGeometry& mesh, const Root& root, bool lateral) {
    const int steps = lateral ? 12 : 24;
    constexpr int sides = 12;
    const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
    const glm::vec3 up(0,1,0);
    for (int i=0; i<=steps; ++i) {
        float t = float(i)/steps;
        float taper = std::pow(1.0f-t, 1.35f);
        float width = root.width*(0.12f+0.88f*taper);
        float ridge = root.height*(lateral ? taper : std::exp(-5.8f*t));
        ridge += root.width*(0.29f + 0.15f*std::sin(13*t+root.phase))*taper;
        float depth = root.width*(0.09f+0.20f*glm::smoothstep(0.46f,0.96f,t));
        for (int j=0; j<=sides; ++j) {
            float u = float(j)/sides;
            float angle = pi*(u-0.5f);
            glm::vec3 pos = root.center(t) + root.side()*(width*std::sin(angle))
                          + up*((ridge+0.09f*root.width)*std::cos(angle)-depth);
            mesh.vertices.push_back({pos, up, {u*root.width*2.2f, -root.length*t}});
        }
    }
    // 按实际曲面求法线，使转弯和收尖处的明暗随根脊变化。
    constexpr int row = sides+1;
    for (int i=0; i<=steps; ++i) {
        for (int j=0; j<=sides; ++j) {
            const uint32_t a = base+i*row+j;
            auto& v = mesh.vertices;
            glm::vec3 along = v[i<steps ? a+row : a].position - v[i ? a-row : a].position;
            glm::vec3 across = v[j<sides ? a+1 : a].position - v[j ? a-1 : a].position;
            v[a].normal = glm::normalize(glm::cross(across,along));
            if (i<steps && j<sides) {
                const uint32_t b = a+row;
                mesh.indices.insert(mesh.indices.end(), {a,a+1,b,a+1,b+1,b});
            }
        }
    }
}

void addRoots(TreeGeometry& mesh, const Segment& trunk, unsigned seed) {
    std::mt19937 rng(seed ^ 0x86ba137u);
    auto random = [&]() { return std::generate_canonical<float,24>(rng); };
    const float radius = trunk.r0;
    const float rotation = random()*2*pi;
    const int count = 6 + int(random()*3);
    for (int i=0; i<count; ++i) {
        const float angle = rotation + 2*pi*(i+0.52f*random())/count;
        const glm::vec3 dir(std::cos(angle),0,std::sin(angle));
        const float length = radius*(4.2f+3.5f*random());
        const float width = radius*(0.52f+0.28f*random());
        const float height = std::min(radius*(2.7f+1.2f*random()), 0.88f*glm::length(trunk.b-trunk.a));
        Root root{trunk.a+dir*(0.35f*radius), dir, length, width, height,
                  length*(0.09f+0.09f*random()), 2*pi*random()};
        addRoot(mesh,root,false);
        if (random()<0.78f) {
            float t = 0.26f + 0.12f*random();
            float sign = random()<0.5f ? -1.0f : 1.0f;
            glm::vec3 fork = glm::normalize(dir + sign*(0.52f+0.66f*random())*root.side());
            Root child{root.center(t),fork,length*(0.32f+0.25f*random()),width*0.31f,
                       width*0.24f,length*0.057f,2*pi*random()};
            addRoot(mesh,child,true);
        }
    }
}
} // namespace

TreeGeometry buildBranchGeometry(const std::vector<Segment>& branches,float rootFlare,unsigned seed) {
    TreeGeometry mesh;
    const size_t count=branches.size();
    std::vector<std::vector<int>> children(count);
    std::vector<int> continuation(count,-1);
    std::vector<glm::vec3> direction(count),endRef(count),endAxis(count);
    std::vector<float> length(count),slope(count);
    for(size_t i=0;i<count;++i) {
        length[i]=glm::length(branches[i].b-branches[i].a);
        direction[i]=(branches[i].b-branches[i].a)/length[i];
        slope[i]=(branches[i].r1-branches[i].r0)/length[i];
        if(branches[i].parent>=0) children[branches[i].parent].push_back(static_cast<int>(i));
    }
    for(size_t i=0;i<count;++i) for(int child:children[i])
        if(branches[child].depth==branches[i].depth) { continuation[i]=child; break; }
    // 沿主链累计每段起点到树根的长度：表皮起伏用它做连续相位，接头处不会断裂
    std::vector<float> chainAlong(count,0.0f);
    for(size_t i=0;i<count;++i)
        if(branches[i].parent>=0) chainAlong[i]=chainAlong[branches[i].parent]+length[branches[i].parent];
    for(size_t i=0;i<count;++i) {
        const auto& s=branches[i];
        const int parent=s.parent,next=continuation[i];
        const bool sameAxis=parent>=0 && continuation[parent]==static_cast<int>(i);
        glm::vec3 startAxis=direction[i];
        if(sameAxis) startAxis=endAxis[parent];
        else if(parent>=0) startAxis=glm::normalize(direction[i]*0.75f+direction[parent]*0.25f);
        const glm::vec3 finishAxis=next>=0 ? glm::normalize(direction[i]+direction[next]) : direction[i];
        const bool isTip = children[i].empty();
        // 末端细枝向梢端自然收尖（保留极小非退化半径），彻底消除齐平的圆截面断口
        const float tipEndRadius = isTip ? std::min(s.r1 * 0.26f, std::max(0.0022f, s.r0 * 0.16f)) : s.r1;
        const float effSlope     = (tipEndRadius - s.r0) / length[i];
        const float finishSlope  = next >= 0 ? (slope[i] + slope[next]) * 0.5f : effSlope;
        const float startSlope   = sameAxis ? (slope[parent] + effSlope) * 0.5f : effSlope;
        glm::vec3 ref = projectedRef(sameAxis ? endRef[parent] : s.ref, startAxis);
        // 更多侧面数：越靠近主干段数越多，圆柱表面越平滑（原 20/12/10/8 -> 24/16/12/10）
        const int sides = s.depth == 0 ? 24 : (s.depth == 1 ? 16 : (s.depth == 2 ? 12 : 10));
        // 分段数随弯曲角度自适应：弯得越狠切得越细，Hermite 曲线越圆润
        const float bend = std::acos(std::clamp(glm::dot(startAxis, finishAxis), -1.0f, 1.0f));
        const int spans = std::clamp(static_cast<int>(std::ceil((length[i] > 0.60f ? 5.0f : 3.0f) * (1.0f + bend * 2.0f))), 3, 10);
        // 表皮起伏幅度：沿主链长度缓慢变化（每枝略不同），打破"水管"的规整感
        const float wobbleAmp = (0.55f + 0.45f * std::sin(chainAlong[i] * 2.7f)) * 0.035f;
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        float lastTipRadius = tipEndRadius;
        for (int ring = 0; ring <= spans; ++ring) {
            const float t = static_cast<float>(ring) / spans, t2 = t * t, t3 = t2 * t;
            const glm::vec3 m0 = startAxis * length[i], m1 = finishAxis * length[i];
            const glm::vec3 center = (2 * t3 - 3 * t2 + 1) * s.a + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * s.b + (t3 - t2) * m1;
            const glm::vec3 derivative = (6 * t2 - 6 * t) * s.a + (3 * t2 - 4 * t + 1) * m0 + (-6 * t2 + 6 * t) * s.b + (3 * t2 - 2 * t) * m1;
            const glm::vec3 axis = glm::normalize(derivative);
            ref = projectedRef(ref, axis);
            const glm::vec3 bin = glm::normalize(glm::cross(axis, ref));
            const float flare = parent < 0 ? s.r0 * rootFlare : 0.0f;
            float radius = isTip
                ? (s.r0 + (tipEndRadius - s.r0) * (0.45f * t + 0.55f * t2))
                : (s.r0 * (1 - t) + s.r1 * t + flare * (1 - t) * (1 - t) * (1 - t));
            // 表皮微起伏：沿主链长度连续的两个正弦叠加，接头处相位连续不裂开；枝梢末端减弱以保证尖端顺滑
            const float pos = chainAlong[i] + t * length[i];
            const float tipSmooth = isTip ? (1.0f - 0.85f * t) : 1.0f;
            radius *= 1.0f + wobbleAmp * tipSmooth * (std::sin(pos * 31.7f) + 0.5f * std::sin(pos * 67.3f));
            if (ring == spans) lastTipRadius = radius;
            const float segSlope = isTip
                ? ((tipEndRadius - s.r0) * (0.45f + 1.10f * t) / length[i])
                : (ring == 0 ? startSlope : (ring == spans ? finishSlope : slope[i]));
            const float normalSlope = segSlope - 3 * flare * (1 - t) * (1 - t) / glm::length(derivative);
            for (int j = 0; j <= sides; ++j) {
                const float u = static_cast<float>(j) / sides;
                const glm::vec3 radial = std::cos(2 * pi * u) * ref + std::sin(2 * pi * u) * bin;
                mesh.vertices.push_back({center + radial * radius, glm::normalize(radial - axis * normalSlope), {u, s.v0 * (1 - t) + s.v1 * t}});
            }
            if (ring == spans) { endRef[i] = ref; endAxis[i] = axis; }
        }
        for (int ring = 0; ring < spans; ++ring) for (int j = 0; j < sides; ++j) {
            const uint32_t a = base + ring * (sides + 1) + j, b = a + sides + 1;
            mesh.indices.insert(mesh.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
        // 根部平底封口；末端枝梢延伸为圆锥形自然尖芽，避免平口圆截面
        if (parent < 0) {
            const uint32_t centerIndex = static_cast<uint32_t>(mesh.vertices.size());
            const glm::vec3 axis = -startAxis;
            mesh.vertices.push_back({s.a, axis, {0.5f, 0.5f}});
            const uint32_t capStart = static_cast<uint32_t>(mesh.vertices.size());
            for (int j = 0; j <= sides; ++j) {
                Vertex v = mesh.vertices[base + j];
                v.normal = axis;
                mesh.vertices.push_back(v);
            }
            for (int j = 0; j < sides; ++j)
                mesh.indices.insert(mesh.indices.end(), {centerIndex, capStart + j + 1, capStart + j});
        }
        if (isTip) {
            const float coneLen = std::clamp(lastTipRadius * 4.2f, 0.014f, 0.060f);
            const glm::vec3 apexPos = s.b + endAxis[i] * coneLen;
            const float coneTilt = lastTipRadius / coneLen;
            const uint32_t apexIndex = static_cast<uint32_t>(mesh.vertices.size());
            mesh.vertices.push_back({apexPos, endAxis[i], {0.5f, s.v1 + coneLen}});
            const uint32_t ringStart = static_cast<uint32_t>(mesh.vertices.size());
            for (int j = 0; j <= sides; ++j) {
                Vertex v = mesh.vertices[base + spans * (sides + 1) + j];
                const glm::vec3 radial = glm::normalize(v.position - s.b);
                v.normal = glm::normalize(radial + endAxis[i] * coneTilt);
                mesh.vertices.push_back(v);
            }
            for (int j = 0; j < sides; ++j)
                mesh.indices.insert(mesh.indices.end(), {ringStart + j, ringStart + j + 1, apexIndex});
        }
        if(children[i].size()>1) addJoint(mesh,s.b,s.r1*1.001f,endAxis[i],endRef[i],s.v1);
    }
    if (!branches.empty()) addRoots(mesh,branches.front(),seed);
    return mesh;
}

TreeGeometry buildCurvedLeafGeometry() {
    TreeGeometry mesh;
    constexpr int rows=4,columns=4;
    for(int y=0;y<=rows;++y) for(int x=0;x<=columns;++x) {
        const float u=static_cast<float>(x)/columns,v=static_cast<float>(y)/rows,px=u-0.5f;
        const float z=0.14f*std::sin(pi*v)-0.18f*px*px;
        const glm::vec3 normal=glm::normalize(glm::vec3(0.36f*px,-0.14f*pi*std::cos(pi*v),1));
        mesh.vertices.push_back({{px,v,z},normal,{u,v}});
    }
    for(int y=0;y<rows;++y) for(int x=0;x<columns;++x) {
        const uint32_t a=y*(columns+1)+x,b=a+columns+1;
        mesh.indices.insert(mesh.indices.end(),{a,a+1,b,a+1,b+1,b});
    }
    return mesh;
}
