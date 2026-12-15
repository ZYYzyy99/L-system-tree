#pragma once
#include <GLFW/glfw3.h>
#include "Camera.h"
#include "Presentation.h"
#include "DebugUI.h"
#include "Decor.h"
#include "FallingLeaves.h"
#include "Forest.h"
#include "Grass.h"
#include "Ground.h"
#include "LSystem.h"
#include "Season.h"
#include "Shader.h"
#include "ShadowMap.h"
#include "Rain.h"
#include "Snow.h"
#include "Sakura.h"
#include "Skybox.h"
#include "Texture.h"
#include "Tree.h"

#include <array>
#include <string>

// ---------------------------------------------------------------------------
//  窗口 + 帧循环 + 场景绘制
// ---------------------------------------------------------------------------
class WindowsApp {
public:
    WindowsApp() = default;
    ~WindowsApp();

    bool init(const char* title, int width, int height, bool visible = true);
    bool captureSakura(const std::string& directory);
    bool captureReview(const std::string& directory);
    bool captureDecor(const std::string& directory);   // 点缀 before/after + 四季截图
    bool captureDemo(const std::string& directory);     // 四季镜头 + 雾演示（可选层）
    bool captureLighting(const std::string& directory); // 光照验收：四季 × 固定机位，含 FPS
    bool captureDayNight(const std::string& directory); // 昼夜交替与月亮星空验收截图
    bool captureGodRays(const std::string& directory);  // 穿过树冠的体积光束（丁达尔光柱）验收截图
    bool captureLeafPile(const std::string& directory); // 默认启动美感 + 秋季实体落叶堆积验收截图
    bool captureRain(const std::string& directory);     // 降雨（雨丝/水花/水洼/湿润反光）验收截图
    bool captureForest(const std::string& directory);   // 周边程序化森林验收截图
    void run();
    void setWindSpeed(float speed) { windSpeed_ = speed; }   // --wind 命令行（capture 模式）用
    void setDecorEnabled(bool on) { decorEnabled_ = on; }    // --no-decor：A/B 对比用
    void shutdown();


private:
    bool createWindow(const char* title);
    void handleInput(float dt);
    void resetComparisonView();
    void render();
    void shadowPass(const glm::mat4& lightMat, const SeasonLook& look, int indexA);
    void applyLighting(const Shader& sh, const SeasonLook& look, const DayNightState& dn,
                       const glm::mat4& lightMat) const;
    void applyFog(const Shader& sh, const DayNightState& dn) const;   // 可选层：雾 uniform 唯一出口

    static void onFramebufferSize(GLFWwindow* window, int w, int h);
    static void onKey(GLFWwindow* window, int key, int scancode, int action, int mods);
    static void onScroll(GLFWwindow* window, double dx, double dy);

    GLFWwindow* window_ = nullptr;
    int  width_  = 1600;
    int  height_ = 900;
    bool initialized_ = false;

    GLuint fogVolume_ = 0;
    Presentation presentation_;
    Camera       camera_;
    Tree         tree_;
    LSystemParams params_;
    SeasonCycle  season_;

    Shader meshShader_;
    Shader leafShader_;
    Shader skyShader_;
    Shader depthShader_;
    Shader depthLeafShader_;
    Shader grassShader_;        // 土壤圈上的草
    Shader decorShader_;        // 环境点缀（石头 / 灌木 / 野花）
    Shader depthDecorShader_;   // 点缀的阴影 pass（实例化 + 风摆 + 叶卡 alpha 裁剪）
    Shader decorShadowShader_;  // 点缀的接地阴影贴片（太阳角高时补"站在地上"的暗部）

    std::array<Texture, 4> barkTex_;
    std::array<Texture, 4> barkNormalTex_;   // 树皮法线贴图（切线空间，与 barkTex 同参数）
    std::array<Texture, 4> leafTex_;
    Skybox    sky_;
    Ground    ground_;
    ShadowMap shadow_;
    DebugUI   ui_;
    bool      shadows_ = true;
    bool      showLeaves_ = true;
    bool      screenshot_ = false;
    float     fps_ = 0.0f;

    float     windSpeed_ = 2.2f;   // 默认秋日微风 (m/s)，首帧即有轻盈飘叶与散落积叶
    float     windTime_  = 0.0f;   // 风动画时间（每帧取 glfwGetTime）
    FallingLeaves falling_;        // 落叶粒子系统（量随风速，物理下落）
    float soilRadius_  = 0.0f;   // 树根土壤圈半径（米）
    float soilFeather_ = 0.12f;  // 土壤圈边缘过渡宽度（0~1，默认窄边不留绿雾）
    float grassDensity_ = 75.0f; // 土壤圈上的草密度（丛/m²，0 = 关闭）；每丛 5~8 片叶
    float grassHeight_  = 0.45f; // 草叶高度上限（米）；每株随机 [0.20, 上限]，不高不矮
    float terrainRelief_ = 1.0f; // FBM 地形起伏倍率（0 = 纯平面，1 = 自然丘陵）
    float lastTerrainRelief_ = 1.0f;
    float lastGrassDensity_ = -1.0f, lastGrassHeight_ = -1.0f;
    float lastGrassRadius_  = -1.0f, lastGrassSeed_    = -1.0f;   // 重建去重
    float lastGrassRelief_  = -1.0f;
    bool  lastGrassMeadow_  = false;
    unsigned lastGrassDecorSig_ = 0;
    Grass grass_;              // 土壤圈 + 自然丛生草簇（实例化草叶）

    // ---- 环境点缀：随机石头 / 灌木 / 野花 ----
    Decor       decor_;
    DecorParams decorParams_;                    // 数量、半径、尺寸、种子（UI Environment 面板）
    bool        decorEnabled_ = true;            // 总开关（--no-decor 可关，便于 A/B 对比）
    int         lastDecorRocks_ = -1, lastDecorShrubs_ = -1, lastDecorFlowers_ = -1;
    float       lastDecorRadius_ = -1.0f, lastDecorRockScale_ = -1.0f, lastDecorSoil_ = -1.0f;
    float       lastDecorRelief_ = -1.0f;
    unsigned    lastDecorSeed_ = 0;              // 重建去重

    // ---- 周边程序化森林：多形态/多高度/多尺度 L-system 树群 ----
    Forest       forest_;
    ForestParams forestParams_;
    bool         forestEnabled_      = false;    // 默认关闭以精确保留首帧单树构图，UI 一键开启
    bool         lastForestEnabled_  = false;
    int          lastForestCount_    = -1;
    float        lastForestInner_    = -1.0f;
    float        lastForestOuter_    = -1.0f;
    float        lastForestMinScale_ = -1.0f;
    float        lastForestMaxScale_ = -1.0f;
    unsigned     lastForestSeed_     = 0u;
    float        lastForestRelief_   = -1.0f;

    Sakura sakura_;
    Shader sakuraShader_;
    Shader    snowShader_;         // 降雪粒子（冬季）
    Snow      snow_;
    float     snowIntensity_ = 0.0f;
    Shader    rainShader_;         // 降雨雨丝粒子
    Shader    splashShader_;       // 地面水花涟漪
    Rain      rain_;
    float     rainEffective_ = 0.0f; // 实际降雨强度（冬季深雪时自动切换为雪）
    float     wetness_       = 0.0f; // 表面湿润度 0~1（降雨渐湿、停雨渐干）
    float     winterWeight() const;
    float     summerWeight() const;   // 夏季草色更鲜绿
    float     autumnWeight() const;
    void      buildGrass();   // (re)生成土壤圈草：密度/高度/半径/树种子变化时重建
    void      buildDecor();   // (re)撒环境点缀：数量/半径/尺寸/种子/土壤半径变化时重建
    void      buildForest();  // (re)生成外围多树种森林：仅开启且参数变化时重建
    void      drawDecor(const glm::mat4& vp, const glm::mat4& lightMat, const SeasonLook& look,
                        const DayNightState& dn, int indexA, int indexB, float blend,
                        float snowCover, float dryness, float winter);
    void      drawDecorShadows(const glm::mat4& vp, float snowCover);   // 石头/灌木的接地软阴影
    void      drawSnow(const glm::mat4& viewProj, const glm::mat4& view);
    void      drawRain(const glm::mat4& viewProj, const DayNightState& dn);
    float     fallSimTime_ = 3.7f; // 落叶模拟时钟：interactive 用真实时间，capture 固定可复现

    bool   dragging_ = false;
    double lastX_ = 0.0, lastY_ = 0.0;
};
