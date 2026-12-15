#include "Sakura.h"
#include "Ground.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float tau = 6.2831853f;
constexpr int stride = 7;
constexpr size_t maxGround = 6500;
const std::vector<InstanceAttrib> layout = {{3,3}, {4,4}};

// normal.xy 存花瓣绕花心的方向，normal.z 区分花瓣、花梗、花丝和花药。
void buildMesh(Mesh& mesh, int count) {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    const float widths[] = {0.035f, 0.21f, 0.36f, 0.47f, 0.51f, 0.48f, 0.40f, 0.24f};
    for (int p = 0; p < count; ++p) {
        float a = tau * p / count;
        for (int j = 0; j <= 7; ++j) {
            for (int i = 0; i <= 6; ++i) {
                float x = (i-3)/3.0f, t = j/7.0f;
                float notch = 0.075f * std::exp(-14*x*x);
                float y = t - std::pow(t,4.0f)*(0.115f*x*x + notch);
                vertices.push_back({{x*widths[j], y, 0}, {std::cos(a),std::sin(a),0}, {x,t}});
                if (i && j) {
                    uint32_t k = static_cast<uint32_t>(vertices.size()-1);
                    indices.insert(indices.end(), {k-8,k-7,k,k-8,k,k-1});
                }
            }
        }
    }
    if (count > 1) {
        // 两圈顶点连接成渐细管，花梗的纵向坐标在着色器中映射到真实枝条。
        auto tube = [&](glm::vec3 a, glm::vec3 b, float ra, float rb, int sides, float part) {
            for (int i=0; i<=sides; ++i) {
                float angle = tau*i/sides;
                glm::vec3 radial(std::cos(angle),std::sin(angle),0);
                glm::vec3 tag(radial.x, radial.y, part);
                vertices.push_back({a+ra*radial,tag,{0,a.z}});
                vertices.push_back({b+rb*radial,tag,{0,b.z}});
                if (i) {
                    uint32_t k = static_cast<uint32_t>(vertices.size()-1);
                    indices.insert(indices.end(), {k-3,k-1,k,k-3,k,k-2});
                }
            }
        };
        tube({0,0,0},{0,0,0.42f},0.028f,0.022f,5,1);
        tube({0,0,0.42f},{0,0,0.84f},0.022f,0.032f,5,1);
        tube({0,0,0.84f},{0,0,1},0.032f,0.14f,5,1);
        for (int i=0; i<12; ++i) {
            float a = i*2.39996f;
            glm::vec3 axis(std::cos(a),std::sin(a),0);
            glm::vec3 tip = axis*(0.10f+0.045f*(i%4));
            tip.z = 0.35f-0.036f*(i%4);
            tube(axis*0.035f,tip,0.012f,0.008f,3,2);
            tube(tip-glm::vec3(0,0,0.02f),tip,0.004f,0.031f,4,3);
            tube(tip,tip+glm::vec3(0,0,0.04f),0.031f,0.003f,4,3);
        }
    }
    mesh.upload(vertices, indices);
}
}

void Sakura::init() {
    buildMesh(flowers_, 5);
    buildMesh(petals_, 1);
}

void Sakura::rebuild(const std::vector<LeafSite>& sites, unsigned seed) {
    rng_.seed(seed ^ 0x57a9u);
    flying_.clear();
    carpet_.clear();
    instances_.clear();
    origins_.clear();
    age_ = bloom_ = flowerDensity_ = quota_ = 0.0f;
    petalScale_ = 1.0f;
    replace_ = 0;
    std::vector<float> data;
    // 在枝条叶位周围长出花簇。均匀抽取整棵树上的位置，限制高迭代时的绘制量。
    const size_t groups = std::min<size_t>((sites.size()+1)/2, 2400);
    for (size_t i = 0; i < groups; ++i) {
        const auto& site = sites[i * sites.size() / groups];
        const glm::vec3 axis = glm::normalize(site.position-site.attachment);
        const glm::vec3 side = glm::normalize(glm::cross(axis, site.normal));
        const glm::vec3 across = glm::cross(axis,side);
        const int count = 3 + int(random()*3);
        float phase = tau*random();
        for (int j = 0; j < count; ++j) {
            float a = phase + tau*(j+0.2f*random())/count;
            glm::vec3 radial = side*std::cos(a) + across*std::sin(a);
            glm::vec3 direction = glm::normalize(axis + radial*(0.55f+0.45f*random()));
            glm::vec3 pos = site.attachment + direction*(0.083f+0.104f*random());
            glm::vec3 face = glm::normalize(direction + glm::vec3(0,0.32f,0) + side*(random()-0.5f)*0.4f);
            float yaw = std::atan2(face.z,face.x), tilt = std::acos(glm::clamp(face.y,-1.0f,1.0f));
            origins_.push_back(pos);
            data.insert(data.end(), {pos.x,pos.y,pos.z, 0.037f+0.041f*random(),yaw,tilt,random(),
                                     site.attachment.x,site.attachment.y,site.attachment.z});
        }
    }
    flowers_.uploadInstances(data, {{3,3},{4,4},{5,3}}, static_cast<int>(origins_.size()));
}

void Sakura::resnapTerrain(float terrainRelief) {
    if (carpet_.empty()) return;
    for (size_t i = 0; i + stride <= carpet_.size(); i += stride) {
        const float x = carpet_[i];
        const float z = carpet_[i + 2];
        carpet_[i + 1] = Ground::heightAt(x, z, terrainRelief) + 0.015f + 0.012f * carpet_[i + 6];
    }
}

void Sakura::update(float dt, float seasonPhase, float speed, const glm::vec3& wind, float terrainRelief) {
    if (origins_.empty()) return;
    dt = std::clamp(dt, 0.0f, 0.1f);
    // 归一化到 [0, 4)：0=春盛花, 1=夏绿叶, 2=秋红叶, 3=冬雪枯枝
    float phase = std::fmod(seasonPhase, 4.0f);
    if (phase < 0.0f) phase += 4.0f;

    // ① 花苞孕育与绽放：冬末(3.68~4.00)雪消结蕾盛开，初春~中春(0.00~0.38)满树繁花
    float budOpen = 0.0f;
    if (phase >= 3.65f) {
        budOpen = glm::smoothstep(3.68f, 3.98f, phase);
    } else if (phase < 0.96f) {
        budOpen = 1.0f;
    }

    // ② 晚春樱吹雪逐步落英：花簇按随机次序逐批飘落(0.36~0.94)，而非整树同步缩小消失
    float keepRatio = 0.0f;
    if (phase >= 3.65f) {
        keepRatio = glm::smoothstep(3.66f, 3.85f, phase);
    } else if (phase < 0.96f) {
        keepRatio = 1.0f - glm::smoothstep(0.36f, 0.94f, phase);
    }

    // ③ 地面花毯柔淡：晚春落花铺满起伏丘陵，入夏(0.88~1.26)逐渐化入草丛不突兀闪消
    const float carpetFade = (phase >= 0.86f && phase < 3.60f)
                           ? (1.0f - glm::smoothstep(0.88f, 1.26f, phase))
                           : ((phase >= 3.60f) ? glm::smoothstep(3.68f, 3.90f, phase) : 1.0f);

    if (budOpen <= 0.001f && carpetFade <= 0.001f && flying_.empty()) {
        age_ = bloom_ = flowerDensity_ = quota_ = 0.0f;
        petalScale_ = 0.0f;
        carpet_.clear();
        instances_.clear();
        return;
    }

    if (budOpen > 0.001f) age_ += dt;
    // 启动/刚切到樱花春季时保留优雅的 2.4s 绽放动画；四季连续流转时由 phase 平滑驱动
    const float initOpen = glm::smoothstep(0.0f, 2.4f, age_);
    bloom_         = budOpen * initOpen;
    flowerDensity_ = keepRatio;
    petalScale_    = std::max(bloom_, carpetFade);

    // 樱吹雪飘落速率：初春微飘，晚春(0.35~0.82)进入樱吹雪高潮，随风增强
    const float hanafubuki = (phase < 0.92f)
                           ? (1.0f + 1.55f * glm::smoothstep(0.28f, 0.56f, phase)
                                           * (1.0f - glm::smoothstep(0.68f, 0.92f, phase)))
                           : 0.25f;
    const float shedGate = glm::smoothstep(0.45f, 0.92f, bloom_) * glm::smoothstep(0.02f, 0.20f, flowerDensity_);
    quota_ += dt * (22.0f + 9.0f * speed) * hanafubuki * shedGate;
    while (quota_ >= 1.0f) {
        quota_ -= 1.0f;
        auto pos = origins_[std::uniform_int_distribution<size_t>(0, origins_.size() - 1)(rng_)];
        float a = tau * random();
        flying_.push_back({pos, {0.0f, -0.44f - 0.42f * random(), 0.0f}, 0.048f + 0.047f * random(),
                           a, 1.5f, 1.7f + 3.0f * random(), random(), tau * random()});
    }

    instances_.clear();
    for (size_t i = 0; i < flying_.size();) {
        auto& p = flying_[i];
        float ph = age_ * p.spin + p.phase;
        glm::vec3 drift = wind * (speed * (0.12f + 0.05f * std::sin(ph)));
        drift += glm::vec3(0.32f * std::sin(ph), p.velocity.y, 0.25f * std::cos(ph * 0.8f));
        p.velocity = glm::mix(p.velocity, drift, 1.0f - std::exp(-3.5f * dt));
        p.pos += p.velocity * dt;
        p.yaw += dt * p.spin;
        p.tilt += dt * (p.spin + 0.75f * std::sin(ph));
        const float gy = Ground::heightAt(p.pos.x, p.pos.z, terrainRelief);
        if (p.pos.y <= gy + 0.015f) {
            p.pos.y = gy + 0.014f + 0.014f * random();
            float landed[] = {p.pos.x, p.pos.y, p.pos.z, p.size, p.yaw, 0.0f, p.tint};
            if (carpet_.size() < maxGround * stride)
                carpet_.insert(carpet_.end(), landed, landed + stride);
            else {
                std::copy_n(landed, stride, carpet_.begin() + replace_ * stride);
                replace_ = (replace_ + 1) % maxGround;
            }
            flying_[i] = flying_.back();
            flying_.pop_back();
        } else {
            instances_.insert(instances_.end(), {p.pos.x, p.pos.y, p.pos.z, p.size, p.yaw, p.tilt, p.tint});
            ++i;
        }
    }

    if (carpetFade > 0.005f && !carpet_.empty()) {
        const size_t base = instances_.size();
        instances_.insert(instances_.end(), carpet_.begin(), carpet_.end());
        if (carpetFade < 0.999f) {
            for (size_t i = base; i + stride <= instances_.size(); i += stride)
                instances_[i + 3] *= carpetFade;
        }
    }
    if (!instances_.empty())
        petals_.uploadInstances(instances_, layout, static_cast<int>(instances_.size() / stride));
}

void Sakura::draw(const Shader& shader, const glm::mat4& vp, float time, float speed,
                  const glm::vec3& wind, float height, bool shadow) const {
    const bool drawFlowers = (bloom_ > 0.001f && flowerDensity_ > 0.001f);
    const bool drawPetals  = (!shadow && petalScale_ > 0.001f && !instances_.empty());
    if (!drawFlowers && !drawPetals) return;
    shader.use();
    shader.set("uViewProj", vp);
    shader.set("uTime", time);
    shader.set("uWindSpeed", speed);
    shader.set("uWindDir", wind);
    shader.set("uTreeHeight", height);
    shader.set("uBloom", bloom_);
    shader.set("uFlowerDensity", flowerDensity_);
    if (shadow) shader.set("uShadowEnabled", 0);
    if (drawFlowers) {
        shader.set("uFlower", 1);
        flowers_.drawInstanced(static_cast<int>(origins_.size()));
    }
    if (drawPetals) {
        shader.set("uFlower", 0);
        shader.set("uBloom", petalScale_);
        petals_.drawInstanced(static_cast<int>(instances_.size() / stride));
    }
}
