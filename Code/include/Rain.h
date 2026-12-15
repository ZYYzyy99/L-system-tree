#pragma once
#include "GL.h"
#include "Shader.h"
#include <glm/glm.hpp>
#include <random>
#include <vector>

// ---------------------------------------------------------------------------
//  Rain：降雨效果（斜向高速雨丝 + 地面扩散水花涟漪）
//    - 雨丝：GPU 实例化速度对齐公告板，随风速 windSpeed 自然倾斜，落地即触发水花
//    - 水花：GPU 实例化贴合地形坡面的扩散涟漪圆环 + 细水雾，完全贴合 Ground::heightAt
// ---------------------------------------------------------------------------
class Rain {
public:
    ~Rain();

    bool init(int maxDrops = 3600, int maxSplashes = 650);
    void reset(unsigned seed);

    void update(float dt, float intensity, float windSpeed,
                const glm::vec3& windDir, const glm::vec3& center, float terrainRelief);

    void drawDrops(const Shader& shader, const glm::mat4& viewProj,
                   const glm::vec3& camPos, const glm::vec3& rainVelDir,
                   const glm::vec3& color) const;
    void drawSplashes(const Shader& shader, const glm::mat4& viewProj,
                      const glm::vec3& color) const;

    int dropCount() const { return activeDrops_; }
    int splashCount() const { return activeSplashes_; }

private:
    struct Drop {
        glm::vec3 pos{0.0f};
        float length = 0.55f;
        float width  = 0.014f;
        float speed  = 15.0f;
        float alpha  = 0.65f;
        float seed   = 0.0f;
    };

    struct Splash {
        glm::vec3 pos{0.0f};
        glm::vec3 normal{0.0f, 1.0f, 0.0f};
        float age      = 0.0f;
        float life     = 0.30f;
        float maxRad   = 0.22f;
        float alpha    = 0.70f;
        bool  alive    = false;
    };

    void respawnDrop(Drop& d, const glm::vec3& center, float terrainRelief, bool anywhere);
    void spawnSplash(float x, float z, float terrainRelief, float intensity);
    void upload() const;

    std::vector<Drop>   drops_;
    std::vector<Splash> splashes_;
    mutable std::vector<float> dropInst_;
    mutable std::vector<float> splashInst_;
    std::mt19937 rng_{4242u};
    std::uniform_real_distribution<float> u01_{0.0f, 1.0f};

    int    maxDrops_      = 0;
    int    maxSplashes_   = 0;
    int    activeDrops_   = 0;
    int    activeSplashes_ = 0;
    size_t splashNext_    = 0;

    GLuint dropVao_ = 0, dropVbo_ = 0, dropEbo_ = 0, dropInstVbo_ = 0;
    GLuint splashVao_ = 0, splashInstVbo_ = 0;
};
