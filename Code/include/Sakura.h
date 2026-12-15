#pragma once
#include "LSystem.h"
#include "Mesh.h"
#include "Shader.h"
#include <random>

class Sakura {
public:
    void init();
    void rebuild(const std::vector<LeafSite>& sites, unsigned seed);
    void resnapTerrain(float terrainRelief);
    void update(float dt, float seasonPhase, float speed, const glm::vec3& wind,
                float terrainRelief = 1.0f);
    void draw(const Shader& shader, const glm::mat4& vp, float time, float speed,
              const glm::vec3& wind, float height, bool shadow) const;
    int airborne() const { return static_cast<int>(flying_.size()); }

private:
    struct Petal {
        glm::vec3 pos, velocity;
        float size, yaw, tilt, spin, tint, phase;
    };
    Mesh flowers_, petals_;
    std::vector<glm::vec3> origins_;
    std::vector<Petal> flying_;
    std::vector<float> carpet_, instances_;
    std::mt19937 rng_;
    float random() { return std::generate_canonical<float, 24>(rng_); }
    float age_ = 0.0f, bloom_ = 0.0f, flowerDensity_ = 0.0f, petalScale_ = 1.0f, quota_ = 0.0f;
    size_t replace_ = 0;
};
