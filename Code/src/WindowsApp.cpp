#include "WindowsApp.h"
#include "GL.h"
#include "ProcTex.h"
#include "FrameCapture.h"
#include <imgui.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

#ifndef GL_SHADING_LANGUAGE_VERSION
#define GL_SHADING_LANGUAGE_VERSION 0x8B8C
#endif

namespace {
const glm::vec3 kSunDir = glm::normalize(glm::vec3(0.5f, 0.8f, 0.4f));
const glm::vec3 kWindDir = glm::normalize(glm::vec3(1.0f, 0.0f, 0.35f));   // 风方向（水平）
constexpr float kShadowBias = 0.0035f;
constexpr int   kPCFRadius  = 2;
constexpr float kExposure   = 0.62f;   // 全场景统一曝光：色调映射前乘，避免各 pass 各写一份
constexpr float kSkyExposure = 0.85f;  // 天空不叠 ACES，单独控制亮度

std::string assetPath(const std::string& rel) {
    wchar_t buf[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, buf, MAX_PATH) > 0) {
        std::filesystem::path p = std::filesystem::path(buf).parent_path() / rel;
        if (std::filesystem::exists(p)) return p.string();
    }
    return rel;
}

std::vector<unsigned char> toRGBA(const std::vector<unsigned char>& rgb) {
    std::vector<unsigned char> out(rgb.size() / 3 * 4);
    for (size_t i = 0, p = 0; i < rgb.size(); i += 3, p += 4) {
        out[p + 0] = rgb[i + 0];
        out[p + 1] = rgb[i + 1];
        out[p + 2] = rgb[i + 2];
        out[p + 3] = 255;
    }
    return out;
}
} // namespace

WindowsApp::~WindowsApp() { shutdown(); }

// ---------------------------------------------------------------------------
bool WindowsApp::init(const char* title, int width, int height, bool visible) {
    glfwSetErrorCallback([](int code, const char* desc) {
        std::fprintf(stderr, "[GLFW] error %d: %s\n", code, desc);
    });
    if (!glfwInit()) { std::fprintf(stderr, "glfwInit failed\n"); return false; }
    initialized_ = true;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    glfwWindowHint(GLFW_SAMPLES, 4);
    glfwWindowHint(GLFW_VISIBLE, visible ? GLFW_TRUE : GLFW_FALSE);

    width_ = width;
    height_ = height;
    if (!createWindow(title)) { glfwTerminate(); initialized_ = false; return false; }

    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);
    glfwSetWindowUserPointer(window_, this);
    glfwSetFramebufferSizeCallback(window_, &WindowsApp::onFramebufferSize);
    glfwSetKeyCallback(window_, &WindowsApp::onKey);
    glfwSetScrollCallback(window_, &WindowsApp::onScroll);

    if (!loadGLFunctions()) return false;

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_MULTISAMPLE);

    std::printf("GL_VERSION : %s\n", glGetString(GL_VERSION));

    if (!meshShader_.loadFromFile(assetPath("shaders/mesh.vert"), assetPath("shaders/mesh.frag"), "mesh")) return false;
    if (!leafShader_.loadFromFile(assetPath("shaders/leaf.vert"), assetPath("shaders/leaf.frag"), "leaf")) return false;
    if (!skyShader_.loadFromFile(assetPath("shaders/skybox.vert"), assetPath("shaders/skybox.frag"), "skybox")) return false;
    if (!depthShader_.loadFromFile(assetPath("shaders/depth.vert"), assetPath("shaders/depth.frag"), "depth")) return false;
    if (!depthLeafShader_.loadFromFile(assetPath("shaders/depth_leaf.vert"), assetPath("shaders/depth_leaf.frag"), "depth_leaf")) return false;
    if (!snowShader_.loadFromFile(assetPath("shaders/snow.vert"), assetPath("shaders/snow.frag"), "snow")) return false;
    if (!rainShader_.loadFromFile(assetPath("shaders/rain.vert"), assetPath("shaders/rain.frag"), "rain")) return false;
    if (!splashShader_.loadFromFile(assetPath("shaders/splash.vert"), assetPath("shaders/splash.frag"), "splash")) return false;
    if (!grassShader_.loadFromFile(assetPath("shaders/grass.vert"), assetPath("shaders/grass.frag"), "grass")) return false;
    if (!decorShader_.loadFromFile(assetPath("shaders/decor.vert"), assetPath("shaders/decor.frag"), "decor")) return false;
    if (!depthDecorShader_.loadFromFile(assetPath("shaders/depth_decor.vert"), assetPath("shaders/depth_decor.frag"), "depth_decor")) return false;
    if (!decorShadowShader_.loadFromFile(assetPath("shaders/decor_shadow.vert"), assetPath("shaders/decor_shadow.frag"), "decor_shadow")) return false;

    if (!sakuraShader_.loadFromFile(assetPath("shaders/sakura.vert"), assetPath("shaders/sakura.frag"), "sakura")) return false;
    sakura_.init();

    // 四季各一套树皮 / 树皮法线 / 512px 复合多叶小枝贴图
    for (int i = 0; i < 4; ++i) {
        if (!barkTex_[i].create2D(512, 512, toRGBA(proc::bark(512, i)), true, Texture::Wrap::Repeat)) return false;
        if (!barkNormalTex_[i].create2D(512, 512, toRGBA(proc::barkNormal(512, i)), true, Texture::Wrap::Repeat)) return false;
        if (!leafTex_[i].create2D(512, 512, proc::leaf(512, i), true, Texture::Wrap::ClampToEdge)) return false;
    }

    constexpr int side = 128;
    glGenTextures(1, &fogVolume_);
    glBindTexture(GL_TEXTURE_3D, fogVolume_);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_R8, side, side, side, 0, GL_RED, GL_UNSIGNED_BYTE,
                 proc::fogVolume(side).data());
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_3D, 0);

    if (!sky_.create(256, kSunDir))    return false;
    if (!ground_.create(180.0f, 4.0f, terrainRelief_)) return false;
    lastTerrainRelief_ = terrainRelief_;
    if (!shadow_.create(4096))         return false;

    season_.setPhase(2.0f);              // 默认暖金秋季首帧（初落散叶约 195 片 + 空中轻飘）
    season_.speed = 0.0f;
    tree_.rebuild(params_);
    std::printf("[Tree] branches=%d leaves=%d\n", tree_.branchCount(), tree_.leafCount());
    falling_.init(&tree_.leafSites());   // 落叶出生点：从树冠真实叶片位置采样
    falling_.reset(params_.seed);
    for (int i = 0; i < 650; ++i) {      // 启动预热 ~32.5 秒：自然缓落速率下首帧即呈现约 195 片立体初落散叶与零星飘叶
        windTime_ = (float)(i + 1) * 0.05f;
        falling_.update(0.05f, windTime_, windSpeed_, kWindDir, terrainRelief_, 1.0f, 0.0f, 1.0f, false);
    }
    snow_.init(5000);                    // 降雪粒子（冬季才可见）
    rain_.init(4500, 700);               // 降雨雨丝 + 地面水花涟漪
    buildDecor();                        // 环境点缀：石头/灌木/野花（先撒点，供草簇贴边生长）
    buildGrass();                        // 土壤圈 + 自然丛生草簇（固定种子，capture 可复现）

    resetComparisonView();

    if (!ui_.init(window_)) { std::fprintf(stderr, "imgui init failed\n"); return false; }
    return true;
}

bool WindowsApp::createWindow(const char* title) {
    window_ = glfwCreateWindow(width_, height_, title, nullptr, nullptr);
    if (!window_) { std::fprintf(stderr, "create window failed\n"); return false; }
    return true;
}

void WindowsApp::resetComparisonView() {
    if (params_.sakura) {
        camera_ = Camera{};
        camera_.target = tree_.center();
        camera_.distance = tree_.radius() * 2.45f;
        presentation_.setHome(camera_);
        return;
    }
    // 包住所有阶段的骨架，切换版本时保持同一观察尺度。
    LSystem lsys;
    LSystemParams comparison = params_;
    comparison.setGenerationStage(0);
    const Skeleton original = lsys.generate(comparison);
    comparison.setGenerationStage(1);
    const Skeleton step1 = lsys.generate(comparison);
    comparison.setGenerationStage(2);
    const Skeleton step2 = lsys.generate(comparison);
    comparison.setGenerationStage(4);
    const Skeleton revised = lsys.generate(comparison);
    const glm::vec3 lo = glm::min(glm::min(original.boundsMin, step1.boundsMin), glm::min(step2.boundsMin, revised.boundsMin));
    const glm::vec3 hi = glm::max(glm::max(original.boundsMax, step1.boundsMax), glm::max(step2.boundsMax, revised.boundsMax));
    camera_ = Camera{};
    camera_.yawDeg = 32.0f;
    camera_.pitchDeg = 8.5f;
    camera_.target = (lo + hi) * 0.5f;
    camera_.distance = glm::length(hi - lo) * 0.5f * 2.85f;
    presentation_.setHome(camera_);
}

// ---------------------------------------------------------------------------
void WindowsApp::run() {
    double lastTime = glfwGetTime();
    while (!glfwWindowShouldClose(window_)) {
        glfwPollEvents();
        const double now = glfwGetTime();
        const float dt = (float)(now - lastTime);
        lastTime = now;
        windTime_ = (float)now;   // 风动画时间

        fps_ = (dt > 0.0f) ? fps_ * 0.9f + (1.0f / dt) * 0.1f : fps_;

        ui_.beginFrame();
        bool resetView = false;
        bool addLeafPile = false;
        bool clearLeafPile = false;
        const bool dirty = presentation_.visible && ui_.draw(params_, season_, shadows_,
                                    showLeaves_, resetView, screenshot_,
                                    tree_.branchCount(), tree_.leafCount(), fps_,
                                    windSpeed_, params_.sakura ? sakura_.airborne() : falling_.count(),
                                    falling_.settledCount(), addLeafPile, clearLeafPile,
                                    soilRadius_, soilFeather_,
                                    grassDensity_, grassHeight_, terrainRelief_,
                                    decorParams_, decorEnabled_,
                                    decor_.rockCount(), decor_.shrubCount(), decor_.flowerCount(),
                                    forestParams_, forestEnabled_, forest_.treeCount());
        if (addLeafPile) falling_.addPileBurst(350, windSpeed_, kWindDir, terrainRelief_,
                                               forestEnabled_ ? &forest_ : nullptr);
        if (clearLeafPile) falling_.clearSettled();
        if (dirty) {
            tree_.rebuild(params_);
            falling_.reset(params_.seed);
            if (params_.sakura) {
                sakura_.rebuild(tree_.leafSites(), params_.seed);
            } else if (autumnWeight() > 0.12f) {
                // 切回普通树或切换树形态且处于秋季时，保留自然初落散叶而非清成光地
                falling_.addPileBurst(195, windSpeed_, kWindDir, terrainRelief_,
                                      forestEnabled_ ? &forest_ : nullptr);
            }
        }
        if (terrainRelief_ != lastTerrainRelief_) {
            ground_.rebuildMesh(terrainRelief_);
            falling_.resnapSettled(terrainRelief_);
            if (params_.sakura) sakura_.resnapTerrain(terrainRelief_);
            if (forestEnabled_) forest_.resnapTerrain(terrainRelief_);
            lastTerrainRelief_ = terrainRelief_;
        }
        buildDecor();   // 点缀数量/半径/尺寸/种子变化时自动重撒（先于草簇，提供贴边锚点）
        buildGrass();   // 草密度/高度/土壤半径/点缀锚点变化时自动重建
        buildForest();  // 周边林地开启或参数变化时按需构建
        if (forestEnabled_ != lastForestEnabled_) {
            lastForestEnabled_ = forestEnabled_;
            if (forestEnabled_ && autumnWeight() > 0.12f && !forest_.empty()) {
                falling_.addForestPileBurst(forest_, 32, windSpeed_, kWindDir, terrainRelief_);
            } else if (!forestEnabled_) {
                falling_.trimSettledOutside(6.8f);
            }
        }
        if (resetView) resetComparisonView();

        if (presentation_.visible) presentation_.draw(camera_);
        presentation_.update(dt, camera_, season_);
        handleInput(dt);
        if (params_.sakura) {
            sakura_.update(dt, season_.phase(), windSpeed_, kWindDir, terrainRelief_);
        }
        const float phaseNow = season_.phase();
        const bool shedLeaves = !params_.sakura || (phaseNow >= 0.75f && phaseNow < 2.98f);
        const float winterW = winterWeight();
        const float snowCov = glm::smoothstep(0.12f, 0.80f, winterW);
        const bool clearSpring = (phaseNow < 0.45f || phaseNow > 3.75f);
        SeasonLook curLook = blendLook(seasonLook(season_.indexA()), seasonLook(season_.indexB()), season_.blend());
        if (params_.sakura) {
            if (phaseNow < 1.0f) curLook.leafDensity *= glm::smoothstep(0.26f, 0.92f, phaseNow);
            else if (phaseNow > 2.40f) curLook.leafDensity *= (1.0f - glm::smoothstep(2.45f, 2.95f, phaseNow));
        }
        falling_.update(dt, windTime_, shedLeaves ? windSpeed_ : 0.0f, kWindDir,
                        terrainRelief_, shedLeaves ? autumnWeight() : 0.0f, snowCov,
                        shedLeaves ? curLook.leafDensity : 0.0f, clearSpring,
                        forestEnabled_ ? &forest_ : nullptr);

        // 降雪：强度跟随"冬季权重"，其它季节自动为 0
        snowIntensity_ = winterWeight();
        snow_.update(dt, snowIntensity_, windSpeed_, kWindDir, camera_.target);

        // 降雨：非深雪时开启；表面湿润度随降雨渐湿、停雨渐干
        const float snowMask = glm::smoothstep(0.12f, 0.80f, snowIntensity_);
        rainEffective_ = (presentation_.fog.rain && snowMask < 0.65f)
                       ? presentation_.fog.rainIntensity * (1.0f - snowMask)
                       : 0.0f;
        const float wetTarget = (rainEffective_ > 0.01f) ? glm::clamp(rainEffective_ * 1.15f, 0.0f, 1.0f) : 0.0f;
        const float wetRate   = (wetTarget > wetness_) ? 0.30f : 0.12f;
        if (wetness_ < wetTarget) wetness_ = std::min(wetTarget, wetness_ + wetRate * dt);
        else                      wetness_ = std::max(wetTarget, wetness_ - wetRate * dt);
        if (rainEffective_ > 0.001f || rain_.splashCount() > 0)
            rain_.update(dt, rainEffective_, windSpeed_, kWindDir, camera_.target, terrainRelief_);

        render();
        ui_.endFrame();
        if (screenshot_) {
            const auto folder = std::filesystem::path(assetPath("shaders")).parent_path() / "screenshots";
            std::filesystem::create_directories(folder);
            unsigned index = 1;
            std::filesystem::path file;
            do { file = folder / ("capture-" + std::to_string(index++) + ".png"); }
            while (std::filesystem::exists(file));
            int w = 0, h = 0; glfwGetFramebufferSize(window_, &w, &h);
            std::printf("[Screenshot] %s: %s\n", saveFramebufferPng(file.string(), w, h) ? "saved" : "failed", file.string().c_str());
            screenshot_ = false;
        }
        glfwSwapBuffers(window_);

    }
}

bool WindowsApp::captureSakura(const std::string& directory) {
    namespace fs = std::filesystem;
    fs::path folder(directory);
    if (fs::exists(folder) && !fs::is_empty(folder)) return false;
    fs::create_directories(folder);
    params_.sakura = true;
    season_.setPhase(0);
    tree_.rebuild(params_);
    sakura_.rebuild(tree_.leafSites(), params_.seed);
    resetComparisonView();
    windSpeed_ = 2.5f;
    for (int frame = 1; frame <= 1200; ++frame) {
        windTime_ = frame / 60.0f;
        sakura_.update(1.0f / 60.0f, 0.0f, windSpeed_, kWindDir, terrainRelief_);
        if (frame != 60 && frame != 240 && frame != 1200) continue;
        render();
        int w, h;
        glfwGetFramebufferSize(window_, &w, &h);
        const char* file = frame == 60 ? "buds.png" : frame == 240 ? "bloom.png" : "petals.png";
        if (!saveFramebufferPng((folder/file).string(), w, h)) return false;
        if (frame == 240 && !tree_.leafSites().empty()) {
            const Camera overview = camera_;
            const glm::vec3 eye = camera_.position();
            const auto& sites = tree_.leafSites();
            const auto front = std::min_element(sites.begin(), sites.end(), [&](const auto& a, const auto& b) {
                return glm::distance(a.position, eye) < glm::distance(b.position, eye);
            });
            camera_.target = front->position;
            camera_.distance = 1.05f;
            render();
            if (!saveFramebufferPng((folder/"detail.png").string(), w, h)) return false;
            camera_ = overview;
        }
        glfwSwapBuffers(window_);
    }
    return true;
}

bool WindowsApp::captureReview(const std::string& directory) {
    namespace fs = std::filesystem;
    const fs::path folder(directory);
    if (fs::exists(folder) && !fs::is_empty(folder)) {
        std::fprintf(stderr, "[Capture] choose an empty output directory\n"); return false;
    }
    fs::create_directories(folder);
    season_.setPhase(1.0f); season_.speed = 0.0f;
    windTime_ = 3.7f;   // 固定风相位：--wind 对比可复现
    fallSimTime_ = 3.7f;
    falling_.reset((unsigned)(1234u + (unsigned)(windSpeed_ * 131.0f)));   // 同风速 -> 同一串落叶，可复现
    for (int i = 0; i < 18 && windSpeed_ > 0.01f; ++i) {   // 预热：首张图即有落叶，又不全漂出视野
        fallSimTime_ += 0.34f;
        falling_.update(0.34f, fallSimTime_, windSpeed_, kWindDir, terrainRelief_);
    }
    params_ = LSystemParams{};
    resetComparisonView();
    std::ofstream record(folder / "capture.json");
    record << "{\n  \"seed_camera_reference\": 1234,\n  \"camera_target\": ["
           << camera_.target.x << ',' << camera_.target.y << ',' << camera_.target.z
           << "],\n  \"camera_distance\": " << camera_.distance
           << ",\n  \"yaw\": 35, \"pitch\": 12, \"fov\": 45,\n"
           << "  \"season\": 1, \"season_speed\": 0,\n  \"images\": [\n";
    bool first = true;
    auto captureFrame = [&](const std::string& name) {
        for(int frame=0;frame<3;++frame) {
            glfwPollEvents(); ui_.beginFrame();
            bool view=false,screenshot=false,addPile=false,clearPile=false;
            ui_.draw(params_,season_,shadows_,showLeaves_,view,screenshot,
                     tree_.branchCount(),tree_.leafCount(),fps_,
                     windSpeed_,falling_.count(),falling_.settledCount(),addPile,clearPile,
                     soilRadius_,soilFeather_,
                     grassDensity_,grassHeight_,terrainRelief_,
                     decorParams_,decorEnabled_,
                     decor_.rockCount(),decor_.shrubCount(),decor_.flowerCount(),
                     forestParams_,forestEnabled_,forest_.treeCount());
            fallSimTime_ += 0.34f;              // 落叶固定推进（与风时间一致，可复现）
            falling_.update(0.34f, fallSimTime_, windSpeed_, kWindDir, terrainRelief_);
            render(); ui_.endFrame();
            if(frame<2) glfwSwapBuffers(window_);
        }
        int w=0,h=0; glfwGetFramebufferSize(window_,&w,&h);
        if(!saveFramebufferPng((folder/name).string(),w,h)) return false;
        if(!first) record << ",\n";
        first=false;
        record << "    {\"file\": \"" << name << "\", \"width\": " << w << ", \"height\": " << h
               << ", \"branches\": " << tree_.branchCount() << ", \"leaves\": " << tree_.leafCount()
               << ", \"camera_target\": [" << camera_.target.x << ',' << camera_.target.y << ',' << camera_.target.z
               << "], \"camera_distance\": " << camera_.distance << ", \"camera_pitch\": " << camera_.pitchDeg << '}';
        glfwSwapBuffers(window_);
        return true;
    };
    for(unsigned seed : {1234u,42u,2026u}) {
        for(int stage=0;stage<=4;++stage) {
            if(seed!=1234u && stage<2) continue;
            params_.seed=seed;
            params_.setGenerationStage(stage);
            tree_.rebuild(params_);
            for(bool leaves : {false,true}) {
                showLeaves_=leaves;
                const std::string name="v"+std::to_string(stage)+"-seed-"+std::to_string(seed)+
                                       (leaves ? "-leaves.png" : "-skeleton.png");
                if(!captureFrame(name)) return false;
            }
        }
    }
    params_=LSystemParams{};
    showLeaves_=false;
    camera_.target=glm::vec3(0,0.32f,0);
    camera_.distance=3.4f; camera_.pitchDeg=26.0f;
    for(int stage : {3,4}) {
        params_.setGenerationStage(stage);
        tree_.rebuild(params_);
        if(!captureFrame("v"+std::to_string(stage)+"-root-detail.png")) return false;
    }
    record << "\n  ]\n}\n";
    return true;
}

// 环境点缀验收：同机位 before/after（关/开点缀）+ 四季各一张，截图全部可复现
bool WindowsApp::captureDecor(const std::string& directory) {
    namespace fs = std::filesystem;
    const fs::path folder(directory);
    if (fs::exists(folder) && !fs::is_empty(folder)) {
        std::fprintf(stderr, "[Capture] choose an empty output directory\n");
        return false;
    }
    fs::create_directories(folder);

    params_ = LSystemParams{};
    season_.setPhase(1.0f);
    season_.speed = 0.0f;
    windTime_  = 3.7f;             // 固定风相位：同参数下逐像素可复现
    windSpeed_ = 2.4f;             // 轻风：灌木/野花有轻微动作，但不至于糊
    tree_.rebuild(params_);
    buildDecor();
    buildGrass();

    std::ofstream record(folder / "capture.json");
    record << "{\n  \"tree_seed\": " << params_.seed
           << ",\n  \"decor_seed\": " << decorParams_.seed
           << ",\n  \"rocks\": " << decor_.rockCount()
           << ", \"shrubs\": " << decor_.shrubCount()
           << ", \"flowers\": " << decor_.flowerCount()
           << ",\n  \"capture_wind\": " << windSpeed_
           << ",\n  \"images\": [\n";

    // 抓一帧：先让降雪粒子进入稳定状态（冬季截图才有雪花），再保存并交换缓冲
    auto grab = [&](const std::string& name) {
        snowIntensity_ = winterWeight();
        for (int i = 0; i < 10; ++i)
            snow_.update(0.08f, snowIntensity_, windSpeed_, kWindDir, camera_.target);
        render();
        int w = 0, h = 0;
        glfwGetFramebufferSize(window_, &w, &h);
        const bool ok = saveFramebufferPng((folder / name).string(), w, h);
        glfwSwapBuffers(window_);
        return ok;
    };

    struct Shot {
        const char* name;
        float yaw, pitch, distance;
        glm::vec3 target;
    };
    const glm::vec3 treeCenter = tree_.center();
    const Shot shots[] = {
        {"wide",   35.0f, 12.0f, tree_.radius() * 2.95f, treeCenter},
        {"ground", 25.0f,  2.0f, tree_.radius() * 1.40f, glm::vec3(0.0f, 0.55f, 0.0f)},
        {"top",    60.0f, 38.0f, tree_.radius() * 3.60f, glm::vec3(0.0f, 0.80f, 0.0f)},
    };

    bool first = true;
    for (const Shot& shot : shots) {
        for (bool on : {false, true}) {
            decorEnabled_ = on;
            buildGrass();
            camera_.target = shot.target;
            camera_.distance = shot.distance;
            camera_.yawDeg = shot.yaw;
            camera_.pitchDeg = shot.pitch;

            const std::string name = std::string(on ? "decor-" : "plain-") + shot.name + ".png";
            if (!grab(name)) return false;

            if (!first) record << ",\n";
            first = false;
            record << "    {\"file\": \"" << name << "\", \"decor\": " << (on ? "true" : "false")
                   << ", \"camera\": [" << shot.yaw << ", " << shot.pitch << ", " << shot.distance << "]}";
        }
    }

    // 四季：同一机位看点缀随季节变化（冬季自动给石头/灌木挂雪、野花收场）
    decorEnabled_ = true;
    buildGrass();
    camera_.target = shots[0].target;
    camera_.distance = shots[0].distance;
    camera_.yawDeg = shots[0].yaw;
    camera_.pitchDeg = shots[0].pitch;
    const char* seasonNames[] = {"season-spring.png", "season-summer.png",
                                 "season-autumn.png", "season-winter.png"};
    for (int i = 0; i < 4; ++i) {
        season_.setPhase((float)i);
        if (!grab(seasonNames[i])) return false;
        record << ",\n    {\"file\": \"" << seasonNames[i] << "\", \"season\": " << i << "}";
    }
    record << "\n  ]\n}\n";

    season_.setPhase(1.0f);
    return true;
}

// 光照验收：同种子/同风/同相机下跑四季，输出固定机位截图 + FPS。
// 太阳方向固定，所以“太阳入画”机位从太阳方向反推相机位置，而不是靠手动猜角度。
bool WindowsApp::captureLighting(const std::string& directory) {
    namespace fs = std::filesystem;
    const fs::path folder(directory);
    if (fs::exists(folder) && !fs::is_empty(folder)) {
        std::fprintf(stderr, "[Capture] choose an empty output directory\n");
        return false;
    }
    fs::create_directories(folder);

    params_ = LSystemParams{};
    showLeaves_ = true;
    decorEnabled_ = true;
    shadows_ = true;
    season_.speed = 0.0f;
    windSpeed_ = 0.0f;          // 光照对比不能有风：叶片位置必须逐像素可复现
    presentation_.fog.enabled = false;   // 光照验收必须与可选层解耦：关雾，只比光照本身
    windTime_ = 3.7f;
    fallSimTime_ = 3.7f;
    falling_.reset(params_.seed);
    tree_.rebuild(params_);
    buildDecor();
    buildGrass();

    const glm::vec3 center = tree_.center();
    const float height = tree_.height();
    const float radius = tree_.radius();

    auto orbitEye = [](const glm::vec3& target, float yawDeg, float pitchDeg, float distance) {
        const float yaw = glm::radians(yawDeg);
        const float pitch = glm::radians(pitchDeg);
        const glm::vec3 dir(std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                            std::cos(pitch) * std::cos(yaw));
        return target + dir * distance;
    };

    const float sunEyeY = std::max(2.8f, height * 0.55f);
    const glm::vec3 sunTarget(0.0f, height * 1.55f, 0.0f);
    const glm::vec3 leafTarget(0.0f, height * 0.85f, 0.0f);
    const float leafDistance = std::max(3.2f, radius * 2.0f);

    struct Shot {
        const char* name;
        glm::vec3 target;
        glm::vec3 eye;
        float fov;
    };
    auto buildShots = [&](const glm::vec3& sunDir) {
        const float sunAzimuth = std::atan2(sunDir.x, sunDir.z);
        const float sunWideDistance = (sunTarget.y - sunEyeY) / std::max(sunDir.y, 0.2f);
        return std::array<Shot, 4>{{
            {"sun-wide",     sunTarget, sunTarget - sunDir * sunWideDistance, 45.0f},
            {"shade-wide",   center,    orbitEye(center, glm::degrees(sunAzimuth), 12.0f, radius * 3.0f), 45.0f},
            {"leaf-backlit", leafTarget, leafTarget - sunDir * leafDistance, 50.0f},
            {"ground",       glm::vec3(0.0f, 0.55f, 0.0f),
                             orbitEye(glm::vec3(0.0f, 0.55f, 0.0f), 25.0f, 2.0f, std::max(3.0f, radius * 1.45f)), 45.0f},
        }};
    };

    auto setCamera = [&](const Shot& shot) {
        camera_.target = shot.target;
        camera_.fovDeg = shot.fov;
        const glm::vec3 delta = shot.eye - shot.target;
        camera_.distance = std::max(glm::length(delta), 0.1f);
        camera_.yawDeg = glm::degrees(std::atan2(delta.x, delta.z));
        camera_.pitchDeg = glm::degrees(std::asin(glm::clamp(delta.y / camera_.distance, -1.0f, 1.0f)));
    };

    std::ofstream record(folder / "capture.json");
    record << "{\n  \"seed\": " << params_.seed
           << ",\n  \"tree_height\": " << height
           << ",\n  \"tree_radius\": " << radius
           << ",\n  \"sun_dir\": [" << kSunDir.x << ", " << kSunDir.y << ", " << kSunDir.z << "]"
           << ",\n  \"exposure\": " << kExposure
           << ",\n  \"wind\": " << windSpeed_
           << ",\n  \"season_speed\": " << season_.speed
           << ",\n  \"images\": [\n";
    bool first = true;

    auto grab = [&](const std::string& name, int seasonIndex, const char* shotName, float& fpsOut) {
        // 光照验收聚焦光照本身：不画飘雪粒子（地面积雪仍由 mesh 正常渲染），
        // 否则仰拍日轮时满屏雪花会干扰对比，也破坏逐像素可复现。
        snowIntensity_ = 0.0f;
        for (int i = 0; i < 10; ++i)
            snow_.update(0.08f, 0.0f, windSpeed_, kWindDir, camera_.target);

        for (int i = 0; i < 20; ++i) {   // 预热：稳定 GPU 状态与驱动时钟
            glfwPollEvents();
            render();
        }

        // 逐帧 glFinish 取中位数：比“总帧数/总时间”更抗单帧抖动，适合 before/after 对比
        glFinish();
        constexpr int kFrames = 40;
        std::vector<double> frameMs;
        frameMs.reserve(kFrames);
        for (int i = 0; i < kFrames; ++i) {
            const double t0 = glfwGetTime();
            glfwPollEvents();
            render();
            glFinish();
            frameMs.push_back((glfwGetTime() - t0) * 1000.0);
        }
        std::sort(frameMs.begin(), frameMs.end());
        const double medianMs = frameMs[kFrames / 2];
        fpsOut = (float)(1000.0 / std::max(medianMs, 1e-6));

        int w = 0, h = 0;
        glfwGetFramebufferSize(window_, &w, &h);
        if (!saveFramebufferPng((folder / name).string(), w, h)) return false;

        if (!first) record << ",\n";
        first = false;
        record << "    {\"file\": \"" << name << "\", \"season\": " << seasonIndex
               << ", \"shot\": \"" << shotName << "\", \"fps\": " << fpsOut
               << ", \"camera_target\": [" << camera_.target.x << ',' << camera_.target.y << ',' << camera_.target.z
               << "], \"camera_distance\": " << camera_.distance
               << ", \"camera_yaw\": " << camera_.yawDeg << ", \"camera_pitch\": " << camera_.pitchDeg << '}';
        glfwSwapBuffers(window_);
        return true;
    };

    const char* seasons[] = {"spring", "summer", "autumn", "winter"};
    presentation_.dayNight.timeOfDay = 10.0f;
    presentation_.dayNight.autoCycle = false;
    for (int si = 0; si < 4; ++si) {
        season_.setPhase((float)si);
        const DayNightState dn = evaluateDayNight(seasonLook(si), 10.0f, si == 3 ? 1.0f : 0.0f);
        const auto shots = buildShots(dn.sunDir);
        for (const Shot& shot : shots) {
            setCamera(shot);
            const std::string name = std::string(shot.name) + "-" + seasons[si] + ".png";
            float fps = 0.0f;
            if (!grab(name, si, shot.name, fps)) return false;
        }
    }
    record << "\n  ]\n}\n";

    season_.setPhase(1.0f);
    camera_.fovDeg = 45.0f;
    return true;
}

bool WindowsApp::captureDemo(const std::string& directory) {
    namespace fs = std::filesystem;
    const fs::path folder(directory);
    if (fs::exists(folder) && !fs::is_empty(folder)) return false;
    fs::create_directories(folder);
    int w, h;
    glfwGetFramebufferSize(window_, &w, &h);
    presentation_.toggle();
    float last = 0;

    std::ofstream record(folder / "capture.json");
    record << "{\n  \"images\": [\n";
    bool first = true;

    for (int t : {0, 6, 14, 23, 33, 40}) {
        presentation_.update(t - last, camera_, season_);
        last = windTime_ = float(t);
        snowIntensity_ = winterWeight();
        for (int i = 0; i < 80; ++i)
            snow_.update(0.08f, snowIntensity_, windSpeed_, kWindDir, camera_.target);
        for (bool fog : {false, true}) {
            presentation_.fog.enabled = fog;
            for (int i = 0; i < 6; ++i) {
                glfwPollEvents();
                render();
            }
            glFinish();
            constexpr int kFrames = 25;
            std::vector<double> frameMs;
            frameMs.reserve(kFrames);
            for (int i = 0; i < kFrames; ++i) {
                const double t0 = glfwGetTime();
                glfwPollEvents();
                render();
                glFinish();
                frameMs.push_back((glfwGetTime() - t0) * 1000.0);
            }
            std::sort(frameMs.begin(), frameMs.end());
            const double medianMs = frameMs[kFrames / 2];
            const double fps = 1000.0 / std::max(medianMs, 1e-6);

            const std::string name = std::to_string(t) + (fog ? "-fog.png" : "-clear.png");
            if (!saveFramebufferPng((folder / name).string(), w, h)) return false;
            if (!first) record << ",\n";
            first = false;
            record << "    {\"file\": \"" << name << "\", \"time\": " << t
                   << ", \"fog\": " << (fog ? "true" : "false")
                   << ", \"ms\": " << medianMs << ", \"fps\": " << fps << "}";
            glfwSwapBuffers(window_);
        }
    }
    record << "\n  ]\n}\n";
    return true;
}

bool WindowsApp::captureDayNight(const std::string& directory) {
    namespace fs = std::filesystem;
    const fs::path folder(directory);
    if (fs::exists(folder) && !fs::is_empty(folder)) {
        std::fprintf(stderr, "[Capture] choose an empty output directory\n");
        return false;
    }
    fs::create_directories(folder);

    params_ = LSystemParams{};
    showLeaves_ = true;
    decorEnabled_ = true;
    shadows_ = true;
    season_.speed = 0.0f;
    windSpeed_ = 0.0f;
    windTime_ = 3.7f;
    presentation_.fog.enabled = true;
    presentation_.dayNight.autoCycle = false;
    tree_.rebuild(params_);
    buildDecor();
    buildGrass();

    int w = 0, h = 0;
    glfwGetFramebufferSize(window_, &w, &h);

    struct DNShot {
        const char* file;
        float hour;
        float seasonPhase;
        float yaw, pitch, distScale;
        glm::vec3 targetOffset;
    };
    const glm::vec3 c = tree_.center();
    const float r = tree_.radius();
    const DNShot shots[] = {
        {"dawn.png",      6.55f, 1.0f,   25.0f,   8.0f, 3.0f, {0.0f,  0.0f, 0.0f}},
        {"day.png",      10.00f, 1.0f,   35.0f,  12.0f, 3.0f, {0.0f,  0.0f, 0.0f}},
        {"sunset.png",   17.45f, 2.0f,   45.0f,   8.0f, 3.0f, {0.0f,  0.0f, 0.0f}},
        {"night.png",    23.00f, 1.0f,   35.0f,  10.0f, 3.0f, {0.0f,  0.0f, 0.0f}},
        {"night-sky.png",21.00f, 1.0f, -112.0f, -26.0f, 2.7f, {0.0f,  2.2f, 0.0f}},
    };

    std::ofstream record(folder / "capture.json");
    record << "{\n  \"images\": [\n";
    bool first = true;

    for (const DNShot& s : shots) {
        season_.setPhase(s.seasonPhase);
        presentation_.dayNight.timeOfDay = s.hour;
        camera_.target = c + s.targetOffset;
        camera_.distance = r * s.distScale;
        camera_.yawDeg = s.yaw;
        camera_.pitchDeg = s.pitch;
        snowIntensity_ = winterWeight();

        for (int i = 0; i < 6; ++i) { glfwPollEvents(); render(); }
        glFinish();
        constexpr int kFrames = 20;
        std::vector<double> ms;
        ms.reserve(kFrames);
        for (int i = 0; i < kFrames; ++i) {
            const double t0 = glfwGetTime();
            glfwPollEvents();
            render();
            glFinish();
            ms.push_back((glfwGetTime() - t0) * 1000.0);
        }
        std::sort(ms.begin(), ms.end());
        const double med = ms[kFrames / 2];

        if (!saveFramebufferPng((folder / s.file).string(), w, h)) return false;
        if (!first) record << ",\n";
        first = false;
        record << "    {\"file\": \"" << s.file << "\", \"hour\": " << s.hour
               << ", \"ms\": " << med << ", \"fps\": " << (1000.0 / std::max(med, 1e-6)) << "}";
        glfwSwapBuffers(window_);
    }
    record << "\n  ]\n}\n";
    presentation_.dayNight.timeOfDay = 10.0f;
    return true;
}

bool WindowsApp::captureGodRays(const std::string& directory) {
    namespace fs = std::filesystem;
    const fs::path folder(directory);
    if (fs::exists(folder) && !fs::is_empty(folder)) {
        std::fprintf(stderr, "[Capture] choose an empty output directory\n");
        return false;
    }
    fs::create_directories(folder);

    params_ = LSystemParams{};
    showLeaves_ = true;
    decorEnabled_ = true;
    shadows_ = true;
    season_.speed = 0.0f;
    windSpeed_ = 0.0f;
    windTime_ = 3.7f;
    presentation_.fog.enabled = true;
    presentation_.fog.godRays = true;
    presentation_.fog.rayStrength = 0.95f;
    presentation_.dayNight.autoCycle = false;
    tree_.rebuild(params_);
    buildDecor();
    buildGrass();

    int w = 0, h = 0;
    glfwGetFramebufferSize(window_, &w, &h);

    struct GRShot {
        const char* file;
        float hour;
        float seasonPhase;
        float pitchDeg;
        float distScale;
        float targetY;
        float yawOffsetDeg;
    };
    const float r = tree_.radius();
    const GRShot shots[] = {
        {"dawn-shafts.png",          6.75f, 1.0f,  -4.0f, 2.75f, 2.2f,  14.0f},
        {"sunset-autumn-shafts.png",17.20f, 2.0f,  -5.0f, 2.75f, 2.2f, -16.0f},
        {"summer-backlit-shafts.png", 9.00f, 1.0f, -18.0f, 2.30f, 2.9f,   8.0f},
        {"moonbeams-night.png",     21.40f, 1.0f, -14.0f, 2.60f, 2.6f,  12.0f},
    };

    std::ofstream record(folder / "capture.json");
    record << "{\n  \"images\": [\n";
    bool first = true;

    for (const GRShot& s : shots) {
        season_.setPhase(s.seasonPhase);
        presentation_.dayNight.timeOfDay = s.hour;
        const SeasonLook look = seasonLook(season_.indexA());
        const DayNightState dn = evaluateDayNight(look, s.hour, winterWeight());
        // 逆光偏侧取景：相机放在树背光侧，略偏离主光轴以清晰展现穿过树冠缝隙的斜射光束
        const float lightAzDeg = glm::degrees(std::atan2(dn.activeLightDir.x, dn.activeLightDir.z));
        camera_.target   = glm::vec3(0.0f, s.targetY, 0.0f);
        camera_.distance = r * s.distScale;
        camera_.yawDeg   = lightAzDeg + 180.0f + s.yawOffsetDeg;
        camera_.pitchDeg = s.pitchDeg;
        snowIntensity_   = winterWeight();

        for (int i = 0; i < 6; ++i) { glfwPollEvents(); render(); }
        glFinish();
        constexpr int kFrames = 20;
        std::vector<double> ms;
        ms.reserve(kFrames);
        for (int i = 0; i < kFrames; ++i) {
            const double t0 = glfwGetTime();
            glfwPollEvents();
            render();
            glFinish();
            ms.push_back((glfwGetTime() - t0) * 1000.0);
        }
        std::sort(ms.begin(), ms.end());
        const double med = ms[kFrames / 2];

        if (!saveFramebufferPng((folder / s.file).string(), w, h)) return false;
        if (!first) record << ",\n";
        first = false;
        record << "    {\"file\": \"" << s.file << "\", \"hour\": " << s.hour
               << ", \"ms\": " << med << ", \"fps\": " << (1000.0 / std::max(med, 1e-6)) << "}";
        glfwSwapBuffers(window_);
    }
    record << "\n  ]\n}\n";
    presentation_.dayNight.timeOfDay = 10.0f;
    return true;
}

bool WindowsApp::captureLeafPile(const std::string& directory) {
    namespace fs = std::filesystem;
    const fs::path folder(directory);
    if (fs::exists(folder) && !fs::is_empty(folder)) {
        std::fprintf(stderr, "[Capture] choose an empty output directory\n");
        return false;
    }
    fs::create_directories(folder);

    int w = 0, h = 0;
    glfwGetFramebufferSize(window_, &w, &h);

    std::ofstream record(folder / "capture.json");
    record << "{\n  \"images\": [\n";
    bool first = true;

    auto grab = [&](const std::string& file, int settled) {
        for (int i = 0; i < 6; ++i) { glfwPollEvents(); render(); }
        glFinish();
        constexpr int kFrames = 20;
        std::vector<double> ms;
        ms.reserve(kFrames);
        for (int i = 0; i < kFrames; ++i) {
            const double t0 = glfwGetTime();
            glfwPollEvents();
            render();
            glFinish();
            ms.push_back((glfwGetTime() - t0) * 1000.0);
        }
        std::sort(ms.begin(), ms.end());
        const double med = ms[kFrames / 2];
        if (!saveFramebufferPng((folder / file).string(), w, h)) return false;
        if (!first) record << ",\n";
        first = false;
        record << "    {\"file\": \"" << file << "\", \"settled\": " << settled
               << ", \"ms\": " << med << ", \"fps\": " << (1000.0 / std::max(med, 1e-6)) << "}";
        glfwSwapBuffers(window_);
        return true;
    };

    // ① 精确默认启动视角（未修改任何启动预设，直接展示启动首帧：暖金秋日 + 初落散叶约 195 片）
    if (!grab("default-startup.png", falling_.settledCount())) return false;

    // ② 秋季实体落叶堆积：从首帧初落状态继续推进，观察 3D 蓬松落叶堆层叠增厚
    if (!grab("autumn-pile-early.png", falling_.settledCount())) return false;

    falling_.addPileBurst(1600, windSpeed_, kWindDir, terrainRelief_);
    if (!grab("autumn-pile-thick.png", falling_.settledCount())) return false;

    // ③ 树根近景特写：展示实体落叶沿地形坡面层叠堆积与接收树影
    camera_.target   = glm::vec3(0.0f, 0.45f, 0.0f);
    camera_.distance = tree_.radius() * 1.35f;
    camera_.yawDeg   = 25.0f;
    camera_.pitchDeg = 12.0f;
    if (!grab("autumn-pile-closeup.png", falling_.settledCount())) return false;

    record << "\n  ]\n}\n";
    return true;
}

bool WindowsApp::captureRain(const std::string& directory) {
    namespace fs = std::filesystem;
    const fs::path folder(directory);
    if (fs::exists(folder) && !fs::is_empty(folder)) {
        std::fprintf(stderr, "[Capture] choose an empty output directory\n");
        return false;
    }
    fs::create_directories(folder);

    int w = 0, h = 0;
    glfwGetFramebufferSize(window_, &w, &h);
    presentation_.fog.enabled       = true;
    presentation_.fog.rain          = true;
    presentation_.fog.rainIntensity = 0.85f;
    presentation_.fog.godRays       = false;   // 阴雨天关闭直晒光柱
    presentation_.dayNight.autoCycle = false;
    windSpeed_ = 3.2f;                         // 伴风斜雨
    rainEffective_ = 0.85f;
    wetness_ = 0.95f;

    std::ofstream record(folder / "capture.json");
    record << "{\n  \"images\": [\n";
    bool first = true;

    struct RainShot {
        const char* file;
        float seasonPhase;
        float hour;
        float yaw, pitch, distScale;
        glm::vec3 target;
    };
    const glm::vec3 c = tree_.center();
    const float r = tree_.radius();
    const RainShot shots[] = {
        {"rain-autumn-wide.png",     2.0f, 15.2f, 32.0f,  9.0f, 2.85f, c},
        {"rain-ground-closeup.png",  1.0f, 11.5f, 25.0f,  6.0f, 1.45f, glm::vec3(0.0f, 0.45f, 0.0f)},
        {"rain-summer-wide.png",     1.0f, 11.5f, 34.0f, 10.0f, 2.85f, c},
        {"rain-night.png",           1.0f, 22.5f, 34.0f, 10.0f, 2.85f, c},
    };

    for (const RainShot& s : shots) {
        season_.setPhase(s.seasonPhase);
        presentation_.dayNight.timeOfDay = s.hour;
        camera_.target   = s.target;
        camera_.distance = r * s.distScale;
        camera_.yawDeg   = s.yaw;
        camera_.pitchDeg = s.pitch;
        snowIntensity_   = winterWeight();
        if (s.seasonPhase < 1.5f) falling_.reset(4242u);

        rain_.reset(4242u);
        for (int i = 0; i < 45; ++i) {
            windTime_ = 2.0f + (float)i * 0.04f;
            rain_.update(0.04f, rainEffective_, windSpeed_, kWindDir, camera_.target, terrainRelief_);
        }

        for (int i = 0; i < 6; ++i) { glfwPollEvents(); render(); }
        glFinish();
        constexpr int kFrames = 20;
        std::vector<double> ms;
        ms.reserve(kFrames);
        for (int i = 0; i < kFrames; ++i) {
            const double t0 = glfwGetTime();
            glfwPollEvents();
            render();
            glFinish();
            ms.push_back((glfwGetTime() - t0) * 1000.0);
        }
        std::sort(ms.begin(), ms.end());
        const double med = ms[kFrames / 2];

        if (!saveFramebufferPng((folder / s.file).string(), w, h)) return false;
        if (!first) record << ",\n";
        first = false;
        record << "    {\"file\": \"" << s.file << "\", \"drops\": " << rain_.dropCount()
               << ", \"splashes\": " << rain_.splashCount()
               << ", \"ms\": " << med << ", \"fps\": " << (1000.0 / std::max(med, 1e-6)) << "}";
        glfwSwapBuffers(window_);
    }
    record << "\n  ]\n}\n";
    return true;
}

bool WindowsApp::captureForest(const std::string& directory) {
    namespace fs = std::filesystem;
    const fs::path folder(directory);
    if (fs::exists(folder) && !fs::is_empty(folder)) {
        std::fprintf(stderr, "[Capture] choose an empty output directory\n");
        return false;
    }
    fs::create_directories(folder);

    int w = 0, h = 0;
    glfwGetFramebufferSize(window_, &w, &h);
    forestEnabled_ = true;
    forestParams_  = ForestParams{};
    forestParams_.terrainRelief = terrainRelief_;
    buildForest();

    presentation_.dayNight.autoCycle = false;
    presentation_.fog.rain = false;
    rainEffective_ = 0.0f;
    wetness_       = 0.0f;
    windSpeed_     = 1.8f;

    std::ofstream record(folder / "capture.json");
    record << "{\n  \"forest_trees\": " << forest_.treeCount()
           << ",\n  \"forest_branches\": " << forest_.totalBranchCount()
           << ",\n  \"forest_leaves\": " << forest_.totalLeafCount()
           << ",\n  \"images\": [\n";
    bool first = true;

    struct ForestShot {
        const char* file;
        float seasonPhase;
        float hour;
        bool  fogOn;
        bool  godRaysOn;
        float yaw, pitch, distScale;
        glm::vec3 target;
    };
    const glm::vec3 c = tree_.center();
    const float r = tree_.radius();
    const ForestShot shots[] = {
        {"forest-autumn-wide.png",      2.0f, 15.80f, true,  true,  32.0f,  9.5f, 3.05f, c},
        {"forest-summer-panorama.png",  1.0f, 11.20f, true,  false, 52.0f, 16.0f, 4.40f, glm::vec3(0.0f, 2.2f, 0.0f)},
        {"forest-sunset-godrays.png",   2.0f, 17.55f, true,  true, -125.0f,  5.5f, 3.35f, glm::vec3(0.0f, 2.5f, 0.0f)},
        {"forest-winter-snow.png",      3.0f, 14.20f, true,  false, 38.0f, 12.5f, 3.65f, c},
    };

    for (const ForestShot& s : shots) {
        season_.setPhase(s.seasonPhase);
        presentation_.dayNight.timeOfDay = s.hour;
        presentation_.fog.enabled        = s.fogOn;
        presentation_.fog.godRays        = s.godRaysOn;
        camera_.target   = s.target;
        camera_.distance = r * s.distScale;
        camera_.yawDeg   = s.yaw;
        camera_.pitchDeg = s.pitch;
        snowIntensity_   = winterWeight();
        if (s.seasonPhase < 1.5f || s.seasonPhase >= 2.8f) {
            falling_.reset(4242u);
        } else {
            falling_.reset(4242u);
            falling_.addPileBurst(195, windSpeed_, kWindDir, terrainRelief_, &forest_);
            falling_.addForestPileBurst(forest_, 40, windSpeed_, kWindDir, terrainRelief_);
            for (int i = 0; i < 60; ++i) {
                windTime_ = 2.0f + (float)i * 0.05f;
                falling_.update(0.05f, windTime_, windSpeed_, kWindDir, terrainRelief_, 1.0f, 0.0f, 1.0f, false, &forest_);
            }
        }
        if (snowIntensity_ > 0.01f) {
            for (int i = 0; i < 12; ++i)
                snow_.update(0.08f, snowIntensity_, windSpeed_, kWindDir, camera_.target);
        }

        for (int i = 0; i < 6; ++i) { glfwPollEvents(); render(); }
        glFinish();
        constexpr int kFrames = 20;
        std::vector<double> ms;
        ms.reserve(kFrames);
        for (int i = 0; i < kFrames; ++i) {
            const double t0 = glfwGetTime();
            glfwPollEvents();
            render();
            glFinish();
            ms.push_back((glfwGetTime() - t0) * 1000.0);
        }
        std::sort(ms.begin(), ms.end());
        const double med = ms[kFrames / 2];

        if (!saveFramebufferPng((folder / s.file).string(), w, h)) return false;
        if (!first) record << ",\n";
        first = false;
        record << "    {\"file\": \"" << s.file << "\", \"season\": " << s.seasonPhase
               << ", \"ms\": " << med << ", \"fps\": " << (1000.0 / std::max(med, 1e-6)) << "}";
        glfwSwapBuffers(window_);
    }
    record << "\n  ]\n}\n";
    return true;
}

void WindowsApp::handleInput(float) {
    if (ui_.wantsMouse()) { dragging_ = false; return; }

    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(window_, &mx, &my);
    if (glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
        if (!dragging_) { dragging_ = true; lastX_ = mx; lastY_ = my; }
        presentation_.cancel();
        camera_.orbit((float)(mx - lastX_), (float)(my - lastY_));
        lastX_ = mx; lastY_ = my;
    } else {
        dragging_ = false;
    }
}

// ---------------------------------------------------------------------------
void WindowsApp::applyLighting(const Shader& sh, const SeasonLook& look, const DayNightState& dn,
                               const glm::mat4& lightMat) const {
    sh.set("uCameraPos", camera_.position());
    sh.set("uLightDir", dn.activeLightDir);
    sh.set("uLightColor", dn.activeLightColor);
    sh.set("uSkyAmbient", dn.skyAmbient);
    sh.set("uGroundAmbient", dn.groundAmbient);
    sh.set("uTransmissionColor", look.transmissionColor);
    sh.set("uLightSpace", lightMat);

    sh.set("uShadowMap", 2);
    sh.set("uShadowEnabled", shadows_ ? 1 : 0);
    sh.set("uShadowBias", kShadowBias);
    sh.set("uShadowTexel", 1.0f / (float)shadow_.size());
    sh.set("uPCFRadius", kPCFRadius);

    // 主体曝光：色调映射前乘，全场景只由这里决定；天空另有 kSkyExposure。
    sh.set("uExposure", kExposure);
    sh.set("uWetness", wetness_);
    sh.set("uRainTime", windTime_);
    applyFog(sh, dn);   // 可选层（雾）只在这个函数里注入
}

// ---------------------------------------------------------------------------
//  可选层：大气 / 体积雾
//  雾与主体光照完全解耦——所有雾 uniform 只在这里下发，主体渲染不感知雾。
//  关雾时 FogSettings::strength() 返回 0，fog.glsl 的 atmosphere() 立即退化为恒等。
void WindowsApp::applyFog(const Shader& sh, const DayNightState& dn) const {
    sh.set("uFogColor", dn.fogColor);
    const auto& fog = presentation_.fog;
    const float density = fog.strength(season_, snowIntensity_, windTime_,
                                       presentation_.dayNight.timeOfDay, rainEffective_);
    sh.set("uFogDensity", density);
    sh.set("uMistTime", fog.dynamic ? windTime_ * fog.speed : 0.f);
    sh.set("uFogHeight", fog.height);
    sh.set("uMistAmount", fog.low ? fog.volume : 0.f);
    sh.set("uMistRange", fog.range);
    sh.set("uVolume", 5);
    sh.set("uMistWind", kWindDir * (0.65f + 0.24f * windSpeed_));

    // 穿过树冠的体积光束：阴雨天自动柔和减弱，雾气开启时略微增亮散射
    const float mistBoost = fog.enabled ? (1.0f + std::min(density * 24.0f, 0.50f)) : 1.0f;
    const float rainAtten = 1.0f - 0.80f * rainEffective_;
    sh.set("uGodRayStrength", (fog.godRays && shadows_) ? (fog.rayStrength * mistBoost * rainAtten) : 0.0f);
    sh.set("uShaftTop", tree_.height() + 1.8f);
    sh.set("uShaftRadius", std::max(tree_.radius() * 3.1f, 9.5f));
}

void WindowsApp::shadowPass(const glm::mat4& lightMat, const SeasonLook& look, int indexA) {
    if (!shadows_) return;
    shadow_.bindForWriting();
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);

    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT);
    depthShader_.use();
    depthShader_.set("uModel", glm::mat4(1.0f));
    depthShader_.set("uLightSpace", lightMat);
    depthShader_.set("uWindDir", kWindDir);
    depthShader_.set("uWindSpeed", windSpeed_);
    depthShader_.set("uTime", windTime_);
    depthShader_.set("uTreeHeight", tree_.height());

    tree_.drawTrunk();
    if (forestEnabled_ && !forest_.empty()) {
        for (const auto& inst : forest_.instances()) {
            if (glm::length(glm::vec2(inst.pos.x, inst.pos.z)) > 24.0f) continue;
            depthShader_.set("uModel", inst.model);
            depthShader_.set("uTreeHeight", inst.height);
            forest_.prototype(inst.proto).drawTrunk();
        }
        depthShader_.set("uModel", glm::mat4(1.0f));
        depthShader_.set("uTreeHeight", tree_.height());
    }

    // 环境点缀：石头和灌木均用实际网格投影
    // 画进 shadow map 之后，石头和灌木才会在地面和彼此身上留下影子
    if (decorEnabled_ && !decor_.empty()) {
        depthDecorShader_.use();
        depthDecorShader_.set("uLightSpace", lightMat);
        depthDecorShader_.set("uWindDir", kWindDir);
        depthDecorShader_.set("uWindSpeed", windSpeed_);
        depthDecorShader_.set("uTime", windTime_);
        depthDecorShader_.set("uKind", 0);
        // 石头是封闭壳体，但绕序与"薄壳"结构不完全统一，阴影 pass 里关掉剔除最稳，
        // 否则整块石头被剔除，地面上只剩本体、看不到它的影子
        glDisable(GL_CULL_FACE);
        decor_.drawRocks();
        glDisable(GL_CULL_FACE);
        depthDecorShader_.set("uKind", 1);
        decor_.drawShrubs();
    }

    glDisable(GL_CULL_FACE);
    depthLeafShader_.use();
    depthLeafShader_.set("uModel", glm::mat4(1.0f));
    depthLeafShader_.set("uLightSpace", lightMat);
    depthLeafShader_.set("uWindDir", kWindDir);
    depthLeafShader_.set("uWindSpeed", windSpeed_);
    depthLeafShader_.set("uTime", windTime_);
    depthLeafShader_.set("uTreeHeight", tree_.height());
    depthLeafShader_.set("uCrownRadius", tree_.crownRadiusXZ());
    depthLeafShader_.set("uTexture", 0);
    depthLeafShader_.set("uAlphaCutoff", 0.5f);
    depthLeafShader_.set("uLeafDensity", look.leafDensity);
    leafTex_[indexA].bind(0);
    if (showLeaves_) {
        tree_.drawLeaves();
        if (forestEnabled_ && !forest_.empty()) {
            for (const auto& inst : forest_.instances()) {
                if (glm::length(glm::vec2(inst.pos.x, inst.pos.z)) > 24.0f) continue;
                depthLeafShader_.set("uModel", inst.model);
                depthLeafShader_.set("uTreeHeight", inst.height);
                depthLeafShader_.set("uCrownRadius", inst.crownRadiusXZ);
                forest_.prototype(inst.proto).drawLeaves();
            }
            depthLeafShader_.set("uModel", glm::mat4(1.0f));
        }
        if (params_.sakura)
            sakura_.draw(sakuraShader_, lightMat, windTime_, windSpeed_, kWindDir, tree_.height(), true);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glCullFace(GL_BACK);
    glEnable(GL_CULL_FACE);
}

// 自然丛生草簇 + 土壤圈草地：密度/高度/半径/树种子/点缀/地形起伏变化时才重建
void WindowsApp::buildGrass() {
    const float d = grassDensity_, h = grassHeight_, r = soilRadius_, s = (float)params_.seed;
    const bool meadow = decorEnabled_;
    const unsigned decorSig = decorParams_.seed ^ ((unsigned)decor_.grassAnchors().size() * 2654435761u);
    if (d == lastGrassDensity_ && h == lastGrassHeight_ && r == lastGrassRadius_ &&
        s == lastGrassSeed_ && meadow == lastGrassMeadow_ && decorSig == lastGrassDecorSig_ &&
        terrainRelief_ == lastGrassRelief_) return;
    lastGrassDensity_ = d; lastGrassHeight_ = h; lastGrassRadius_ = r;
    lastGrassSeed_ = s; lastGrassMeadow_ = meadow; lastGrassDecorSig_ = decorSig;
    lastGrassRelief_ = terrainRelief_;
    grass_.build(r, h, (int)d, params_.seed, meadow,
                 meadow ? decor_.grassAnchors() : std::vector<GrassAnchor>{}, terrainRelief_);
}

// 环境点缀：数量/半径/尺寸/种子/土壤半径/地形起伏任一变化才重新撒点（确定性，capture 可复现）
void WindowsApp::buildDecor() {
    decorParams_.soilRadius    = soilRadius_;   // 土壤圈内保持干净：点缀从圈外开始长
    decorParams_.terrainRelief = terrainRelief_;
    const DecorParams& p = decorParams_;
    if (p.rocks   == lastDecorRocks_  && p.shrubs   == lastDecorShrubs_ &&
        p.flowers == lastDecorFlowers_ && p.radius  == lastDecorRadius_ &&
        p.rockScale == lastDecorRockScale_ && p.seed == lastDecorSeed_ &&
        p.soilRadius == lastDecorSoil_ && p.terrainRelief == lastDecorRelief_) return;

    lastDecorRocks_   = p.rocks;
    lastDecorShrubs_  = p.shrubs;
    lastDecorFlowers_ = p.flowers;
    lastDecorRadius_  = p.radius;
    lastDecorRockScale_ = p.rockScale;
    lastDecorSeed_    = p.seed;
    lastDecorSoil_    = p.soilRadius;
    lastDecorRelief_  = p.terrainRelief;
    decor_.setSunDir(kSunDir);   // 接地阴影的拉伸/偏移跟着场景太阳走
    decor_.build(p);
}

void WindowsApp::buildForest() {
    if (!forestEnabled_) return;
    forestParams_.terrainRelief = terrainRelief_;
    const ForestParams& p = forestParams_;
    if (p.count == lastForestCount_ && p.innerRadius == lastForestInner_ &&
        p.outerRadius == lastForestOuter_ && p.minScale == lastForestMinScale_ &&
        p.maxScale == lastForestMaxScale_ && p.seed == lastForestSeed_ &&
        p.terrainRelief == lastForestRelief_) return;

    lastForestCount_    = p.count;
    lastForestInner_    = p.innerRadius;
    lastForestOuter_    = p.outerRadius;
    lastForestMinScale_ = p.minScale;
    lastForestMaxScale_ = p.maxScale;
    lastForestSeed_     = p.seed;
    lastForestRelief_   = p.terrainRelief;
    forest_.build(p);
    falling_.trimSettledOutside(6.8f);
    if (autumnWeight() > 0.12f && !forest_.empty()) {
        falling_.addForestPileBurst(forest_, 32, windSpeed_, kWindDir, terrainRelief_);
    }
}

// 环境点缀与林地树荫的接地软阴影：紧贴地形画乘性暗化贴片
void WindowsApp::drawDecorShadows(const glm::mat4& vp, float snowCover) {
    const bool drawDecorS  = decorEnabled_ && !decor_.empty();
    const bool drawForestS = forestEnabled_ && !forest_.empty();
    if (!drawDecorS && !drawForestS) return;

    // 乘性混合：地面颜色 ×= 暗化系数 → 阴影只压暗、不改变草地纹理
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    decorShadowShader_.use();
    decorShadowShader_.set("uViewProj", vp);
    decorShadowShader_.set("uSnow", snowCover);
    decorShadowShader_.set("uStrength", 0.45f);
    if (drawDecorS)  decor_.drawShadows();
    if (drawForestS) forest_.drawShadows();

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

void WindowsApp::drawDecor(const glm::mat4& vp, const glm::mat4& lightMat, const SeasonLook& look,
                           const DayNightState& dn, int indexA, int indexB, float blend,
                           float snowCover, float dryness, float winter) {
    if (!decorEnabled_ || decor_.empty()) return;

    decorShader_.use();
    applyLighting(decorShader_, look, dn, lightMat);
    decorShader_.set("uViewProj", vp);
    decorShader_.set("uWindDir", kWindDir);
    decorShader_.set("uWindSpeed", windSpeed_);
    decorShader_.set("uTime", windTime_);
    decorShader_.set("uDryness", glm::clamp(dryness, 0.0f, 1.0f));
    decorShader_.set("uSnowAmount", snowCover);
    decorShader_.set("uSnowColor", glm::vec3(0.88f, 0.92f, 0.98f));

    // 灌木采样树冠叶色（四季 A/B 交叉淡入），颜色与树冠严格同季
    leafTex_[indexA].bind(0);
    leafTex_[indexB].bind(1);
    decorShader_.set("uTexA", 0);
    decorShader_.set("uTexB", 1);
    decorShader_.set("uBlend", blend);

    // 叶色/苔藓色随季节：夏绿 -> 秋枯黄 -> 冬压暗（与草地、树冠同步变化）
    glm::vec3 foliage = glm::mix(glm::vec3(0.22f, 0.36f, 0.13f),
                                 glm::vec3(0.40f, 0.33f, 0.15f), glm::clamp(dryness, 0.0f, 1.0f));
    foliage = glm::mix(foliage, glm::vec3(0.19f, 0.23f, 0.17f), glm::clamp(winter, 0.0f, 1.0f) * 0.65f);
    decorShader_.set("uFoliageColor", foliage);

    glEnable(GL_CULL_FACE);            // 石头是封闭网格：正常背面剔除
    decorShader_.set("uKind", 0);
    decor_.drawRocks();

    glDisable(GL_CULL_FACE);           // 叶片/花瓣是单面薄片：双面渲染
    decorShader_.set("uKind", 1);
    decor_.drawShrubs();
    if (winter < 0.55f) {              // 入冬雪盖后野花不再露出（与草同一门限）
        decorShader_.set("uKind", 2);
        decor_.drawFlowers();
    }
    glEnable(GL_CULL_FACE);
}

void WindowsApp::render() {
    int fbW = 0, fbH = 0;
    glfwGetFramebufferSize(window_, &fbW, &fbH);
    if (fbW <= 0 || fbH <= 0) return;

    const int iA = season_.indexA();
    const int iB = season_.indexB();
    const float blend = season_.blend();
    SeasonLook look = blendLook(seasonLook(iA), seasonLook(iB), blend);
    if (params_.sakura) {
        const float phase = season_.phase();
        if (phase < 1.0f) {
            // 先花后叶：初春盛花期(0~0.26)先绽满树樱花，晚春(0.26~0.92)随落花渐次萌发嫩绿新叶
            look.leafDensity *= glm::smoothstep(0.26f, 0.92f, phase);
            const float youngLeaf = 1.0f - glm::smoothstep(0.35f, 0.95f, phase);
            look.leafTint = glm::mix(look.leafTint, glm::vec3(0.82f, 1.08f, 0.62f), youngLeaf * 0.55f);
        } else if (phase > 1.55f && phase < 3.0f) {
            // 樱红叶（Sakura Momiji）：秋季染出更偏暖绯红橙调，并在入冬前(2.45~2.95)平滑落尽
            const float momiji = glm::smoothstep(1.65f, 2.20f, phase) * (1.0f - glm::smoothstep(2.65f, 2.98f, phase));
            look.leafTint *= glm::mix(glm::vec3(1.0f), glm::vec3(1.16f, 0.78f, 0.68f), momiji);
            look.leafDensity *= (1.0f - glm::smoothstep(2.45f, 2.95f, phase));
        } else if (phase >= 3.0f) {
            look.leafDensity = 0.0f;
        }
    }

    // 冬季权重：0=非冬季，1=纯冬季（用于积雪与降雪强度）
    const float winter    = winterWeight();
    const float snowCover = glm::smoothstep(0.12f, 0.80f, winter);

    // 秋季权重：草地褪成裸土。入冬后土仍在雪下面，所以取两者的较大值
    const float autumn    = autumnWeight();
    const float dirtBase  = (autumn > winter * 0.85f) ? autumn : winter * 0.85f;
    const float dirtCover = glm::smoothstep(0.00f, 0.55f, dirtBase);
    const float summer     = summerWeight();   // 1=纯夏季：草色更鲜绿
    DayNightState dn = evaluateDayNight(look, presentation_.dayNight.timeOfDay, winter);
    if (rainEffective_ > 0.01f) {
        // 阴雨天压暗直晒阳光、转冷灰雨雾与天光，让湿润水洼反光对比更突出
        dn.activeLightColor *= (1.0f - 0.52f * rainEffective_);
        const glm::vec3 rainFog = glm::mix(glm::vec3(0.06f, 0.08f, 0.13f),
                                           glm::vec3(0.46f, 0.52f, 0.58f), dn.dayWeight);
        dn.fogColor = glm::mix(dn.fogColor, rainFog, 0.65f * rainEffective_);
        dn.skyAmbient = glm::mix(dn.skyAmbient,
                                 glm::mix(glm::vec3(0.06f, 0.08f, 0.14f), glm::vec3(0.28f, 0.32f, 0.38f), dn.dayWeight),
                                 0.55f * rainEffective_);
    }

    const float aspect = (float)fbW / (float)fbH;
    const glm::mat4 proj = camera_.projection(aspect);
    const glm::mat4 view = camera_.view();
    const glm::mat4 vp   = proj * view;
    // 阴影正交框：默认只装下树（radius*3+2），开了点缀就扩到点缀环外沿，
    // 否则外圈的石头/灌木落在阴影图之外，shadowFactor 会直接返回 1（不投影也不受影）
    float shadowExtent = tree_.radius() * 3.0f + 2.0f;
    if (decorEnabled_ && !decor_.empty())
        shadowExtent = std::max(shadowExtent, decorParams_.radius + 2.5f);
    const glm::mat4 lightMat = shadow_.lightMatrix(tree_.center(), shadowExtent, dn.activeLightDir);

    if (shadows_) shadowPass(lightMat, look, iA);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbW, fbH);
    glClearColor(dn.fogColor.r, dn.fogColor.g, dn.fogColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glActiveTexture(GL_TEXTURE0 + 5);
    glBindTexture(GL_TEXTURE_3D, fogVolume_);
    shadow_.bindTexture(2);

    // 地面（单张草地贴图，A/B 指向同一张；不启用树皮法线贴图）
    meshShader_.use();
    applyLighting(meshShader_, look, dn, lightMat);
    meshShader_.set("uModel", glm::mat4(1.0f));
    meshShader_.set("uUseNormalMap", 0);
    meshShader_.set("uWindDir", kWindDir);
    meshShader_.set("uWindSpeed", windSpeed_);
    meshShader_.set("uTime", windTime_);
    meshShader_.set("uTreeHeight", tree_.height());
    meshShader_.set("uWindEnabled", 0.0f);   // 地面不受风
    meshShader_.set("uViewProj", vp);
    meshShader_.set("uBaseColor", look.groundTint);
    meshShader_.set("uTexA", 0);
    meshShader_.set("uTexB", 1);
    meshShader_.set("uBlend", 0.0f);
    meshShader_.set("uShininess", 8.0f);
    meshShader_.set("uSnowAmount", snowCover);                 // 地面积雪
    meshShader_.set("uSnowColor", glm::vec3(0.88f, 0.92f, 0.98f));
    const float rootRadius = params_.generationStage() == 4
        ? params_.trunkRadius * params_.trunkStrength * params_.trunkThickness : 0.0f;
    meshShader_.set("uRootRadius", rootRadius);
    meshShader_.set("uDirtAmount", dirtCover);                 // 秋季裸土
    meshShader_.set("uDirtColor", glm::vec3(0.18f, 0.14f, 0.11f));
    meshShader_.set("uAutumnAmount", autumn * (1.0f - snowCover));   // 秋季落叶地毯
    meshShader_.set("uCrownGroundRadius", tree_.radius());
    meshShader_.set("uTreePos", glm::vec3(0.0f));                 // 树根位于原点
    meshShader_.set("uSoilRadius", soilRadius_);                  // 树根土壤圈
    meshShader_.set("uSoilColor", glm::vec3(0.34f, 0.26f, 0.18f));   // 明亮裸土棕（避免暗成黑斑）
    meshShader_.set("uSoilFeather", soilFeather_);
    meshShader_.set("uGrassFadeStart", 16.0f);   // 远处草地纯绿：16m 开始过渡
    meshShader_.set("uGrassFadeEnd", 48.0f);   // 48m 完全纯绿（消除远景摩尔纹/重复）
    ground_.bindTexture(0);
    ground_.bindTexture(1);
    ground_.draw();
    meshShader_.set("uDirtAmount", 0.0f);
    meshShader_.set("uAutumnAmount", 0.0f);

    // 环境点缀的接地阴影：紧贴地面画一层乘性暗化贴片，
    // 太阳仰角高（~51°）时石头/灌木的几何影子会完全藏在自己脚下，靠这层补出"落地感"
    drawDecorShadows(vp, snowCover);

    // 树根土壤圈上的草：随机高度的草叶（冬季被雪盖住不画）
    if (winter < 0.55f && !grass_.empty()) {
        grassShader_.use();
        applyLighting(grassShader_, look, dn, lightMat);
        grassShader_.set("uViewProj", vp);
        grassShader_.set("uCameraPos", camera_.position());
        grassShader_.set("uWindDir", kWindDir);
        grassShader_.set("uWindSpeed", windSpeed_);
        grassShader_.set("uTime", windTime_);
        const glm::vec3 grassGreen(0.34f, 0.52f, 0.22f);      // 夏季鲜绿
        const glm::vec3 grassDry(0.38f, 0.33f, 0.17f);        // 秋季枯黄
        const glm::vec3 grassSummerBoost(0.92f, 1.12f, 0.86f); // 夏季鲜绿增强：提 G、收敛 R/B
    grassShader_.set("uGrassColor",
                     glm::mix(grassGreen, grassDry, dirtCover) * look.groundTint *
                     glm::mix(glm::vec3(1.0f), grassSummerBoost, summer));
        glDisable(GL_CULL_FACE);      // 薄草片双面渲染（背面不剔除）
        grass_.drawInstanced();
        glEnable(GL_CULL_FACE);
    }

    // 环境点缀：石头 / 灌木 / 野花（在树干之前画，彼此都是不透明几何，顺序无关）
    drawDecor(vp, lightMat, look, dn, iA, iB, blend, snowCover, dirtCover, winter);

    // 树干：两套树皮交叉淡入，叠加切线空间法线贴图增强沟壑立体感
    meshShader_.use();   // 草地 pass 切换过程序，必须切回网格着色器
    barkTex_[iA].bind(0);
    barkTex_[iB].bind(1);
    barkNormalTex_[iA].bind(3);
    barkNormalTex_[iB].bind(4);
    meshShader_.set("uBaseColor", look.barkTint);
    meshShader_.set("uBlend", blend);
    meshShader_.set("uShininess", 32.0f);
    meshShader_.set("uUseNormalMap", 1);
    meshShader_.set("uNormalMapA", 3);
    meshShader_.set("uNormalMapB", 4);
    meshShader_.set("uWindEnabled", 1.0f);   // 树干/树枝受风
    tree_.drawTrunk();
    if (forestEnabled_ && !forest_.empty()) {
        for (const auto& inst : forest_.instances()) {
            meshShader_.set("uModel", inst.model);
            meshShader_.set("uTreeHeight", inst.height);
            meshShader_.set("uTreePos", inst.pos);
            meshShader_.set("uRootRadius", inst.rootRadius);
            meshShader_.set("uBaseColor", look.barkTint * inst.barkTintMul);
            forest_.prototype(inst.proto).drawTrunk();
        }
        meshShader_.set("uModel", glm::mat4(1.0f));
        meshShader_.set("uTreePos", glm::vec3(0.0f));
        meshShader_.set("uRootRadius", rootRadius);
        meshShader_.set("uBaseColor", look.barkTint);
    }

    // 叶子
    if (showLeaves_) {
        leafShader_.use();
        applyLighting(leafShader_, look, dn, lightMat);
        leafShader_.set("uModel", glm::mat4(1.0f));
        leafShader_.set("uViewProj", vp);
        leafShader_.set("uBaseColor", look.leafTint);
        leafShader_.set("uTexA", 0);
        leafShader_.set("uTexB", 1);
        leafShader_.set("uBlend", blend);
        leafShader_.set("uAlphaCutoff", 0.5f);
        leafShader_.set("uLeafDensity", look.leafDensity);
        // 叶片薄、透光强，保留原先 ambient*1.7 的亮度补偿（分别作用于天空/地面两侧）
        leafShader_.set("uSkyAmbient", dn.skyAmbient * 1.7f);
        leafShader_.set("uGroundAmbient", dn.groundAmbient * 1.7f);
        leafShader_.set("uTransmission", 0.45f);   // 背光透射强度（次表面散射）
        leafShader_.set("uTransmissionMax", 0.75f); // 透射上限：避免整片叶子发光
        leafShader_.set("uColorJitter", 0.35f);    // 单叶色相抖动幅度
        leafShader_.set("uWindDir", kWindDir);
        leafShader_.set("uWindSpeed", windSpeed_);
        leafShader_.set("uTime", windTime_);
        leafShader_.set("uTreeHeight", tree_.height());
        leafShader_.set("uCrownRadius", tree_.crownRadiusXZ());
        leafShader_.set("uCrownCenter", tree_.crownCenter());
        leafShader_.set("uCrownSphereRadius", tree_.crownRadius());
        leafTex_[iA].bind(0);
        leafTex_[iB].bind(1);

        glDisable(GL_CULL_FACE);
        glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        tree_.drawLeaves();
        if (forestEnabled_ && !forest_.empty()) {
            for (const auto& inst : forest_.instances()) {
                leafShader_.set("uModel", inst.model);
                leafShader_.set("uBaseColor", look.leafTint * inst.leafTintMul);
                leafShader_.set("uTreeHeight", inst.height);
                leafShader_.set("uCrownRadius", inst.crownRadiusXZ);
                leafShader_.set("uCrownCenter", inst.crownCenter);
                leafShader_.set("uCrownSphereRadius", inst.crownRadius);
                forest_.prototype(inst.proto).drawLeaves();
            }
            leafShader_.set("uModel", glm::mat4(1.0f));
            leafShader_.set("uBaseColor", look.leafTint);
            leafShader_.set("uTreeHeight", tree_.height());
            leafShader_.set("uCrownRadius", tree_.crownRadiusXZ());
            leafShader_.set("uCrownCenter", tree_.crownCenter());
            leafShader_.set("uCrownSphereRadius", tree_.crownRadius());
        }

        // 落叶：uFalling=1 为空中飘落 billboard，uFalling=2 为秋季落地实体堆积层
        leafShader_.set("uLeafDensity", 1.0f);
        if (!params_.sakura || (season_.phase() >= 0.75f && season_.phase() < 2.98f)) {
            leafShader_.set("uFalling", 1.0f);
            falling_.draw();
            if (falling_.settledCount() > 0) {
                // 3D 卷曲堆积落叶：保留鲜明暖金/橙红层次（底层靠法线长度自动压暗，顶层迎光立体感十足）
                leafShader_.set("uFalling", 2.0f);
                leafShader_.set("uBaseColor", look.leafTint * glm::vec3(0.92f, 0.74f, 0.54f));
                leafShader_.set("uSkyAmbient", dn.skyAmbient * 1.15f);
                leafShader_.set("uGroundAmbient", dn.groundAmbient * 0.90f);
                leafShader_.set("uColorJitter", 0.58f);
                falling_.drawSettled();
                leafShader_.set("uBaseColor", look.leafTint);
                leafShader_.set("uSkyAmbient", dn.skyAmbient * 1.7f);
                leafShader_.set("uGroundAmbient", dn.groundAmbient * 1.7f);
                leafShader_.set("uColorJitter", 0.35f);
            }
        }
        leafShader_.set("uFalling", 0.0f);
        leafShader_.set("uLeafDensity", look.leafDensity);

        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        if (params_.sakura) {
            sakuraShader_.use();
            applyLighting(sakuraShader_, look, dn, lightMat);
            sakura_.draw(sakuraShader_, vp, windTime_, windSpeed_, kWindDir, tree_.height(), false);
        }
        glEnable(GL_CULL_FACE);
    }

    // 天空盒放在所有不透明物体之后绘制：利用 clip.xyww + GL_LEQUAL 走 Early-Z，
    // 避免被地面/树干/树叶遮挡的像素白跑一遍天空着色与体积雾步进。
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    skyShader_.use();
    skyShader_.set("uViewProj", proj * glm::mat4(glm::mat3(view)));
    skyShader_.set("uSky", 0);
    applyLighting(skyShader_, look, dn, lightMat);
    skyShader_.set("uTint", look.skyTint);
    skyShader_.set("uExposure", kSkyExposure);
    skyShader_.set("uSunDir", dn.sunDir);
    skyShader_.set("uSunColor", dn.sunDiscColor);
    skyShader_.set("uSunSize", 0.65f);
    skyShader_.set("uSunIntensity", dn.sunDiscIntensity);
    skyShader_.set("uMoonDir", dn.moonDir);
    skyShader_.set("uMoonColor", dn.moonColor);
    skyShader_.set("uDayWeight", dn.dayWeight);
    skyShader_.set("uTwilightWeight", dn.twilightWeight);
    skyShader_.set("uNightWeight", dn.nightWeight);
    skyShader_.set("uTime", windTime_);
    skyShader_.set("uWindDir", kWindDir);
    skyShader_.set("uRainAmount", rainEffective_);
    sky_.bindTexture(0);
    sky_.draw();
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);

    drawRain(vp, dn);     // 降雨雨丝 + 地面水花涟漪
    drawSnow(vp, view);   // 雪最后画：半透明，不写深度
}

// ---------------------------------------------------------------------------
float WindowsApp::winterWeight() const {
    const int iA = season_.indexA();
    const int iB = season_.indexB();
    const float b = season_.blend();
    if (iA == 3) return 1.0f - b;   // 冬 -> 春
    if (iB == 3) return b;          // 秋 -> 冬
    return 0.0f;
}

// 夏季权重：0=非夏季，1=纯夏季（用于草色更鲜绿）
float WindowsApp::summerWeight() const {
    const int iA = season_.indexA();
    const int iB = season_.indexB();
    const float b = season_.blend();
    if (iA == 1) return 1.0f - b;   // 夏 -> 秋
    if (iB == 1) return b;          // 春 -> 夏
    return 0.0f;
}

// 秋季权重：草地开始褪成裸土（入冬后土仍在雪下面，所以要保留）
float WindowsApp::autumnWeight() const {
    const int iA = season_.indexA();
    const int iB = season_.indexB();
    const float b = season_.blend();
    if (iA == 2) return 1.0f - b;   // 秋 -> 冬
    if (iB == 2) return b;          // 夏 -> 秋
    return 0.0f;
}

void WindowsApp::drawSnow(const glm::mat4& viewProj, const glm::mat4& view) {
    if (snowIntensity_ <= 0.001f) return;

    snowShader_.use();
    snowShader_.set("uCamPos", camera_.position());
    snowShader_.set("uColor", glm::vec3(0.98f, 0.99f, 1.0f));
    snowShader_.set("uExposure", 1.35f);   // 雪花比雪地更亮，否则白对白看不见
    snow_.draw(snowShader_, viewProj, view);
}

void WindowsApp::drawRain(const glm::mat4& viewProj, const DayNightState& dn) {
    if (rainEffective_ <= 0.001f && rain_.splashCount() <= 0) return;

    const glm::vec3 rainColor = glm::mix(glm::vec3(0.42f, 0.52f, 0.72f),
                                         glm::vec3(0.84f, 0.89f, 0.95f), dn.dayWeight);
    const glm::vec3 velDir = kWindDir * (windSpeed_ * 0.98f) + glm::vec3(0.0f, -14.5f, 0.0f);
    rain_.drawSplashes(splashShader_, viewProj, rainColor * 0.96f);
    rain_.drawDrops(rainShader_, viewProj, camera_.position(), velDir, rainColor);
}

// ---------------------------------------------------------------------------
void WindowsApp::shutdown() {
    if (!initialized_) return;
    if (fogVolume_) { glDeleteTextures(1, &fogVolume_); fogVolume_ = 0; }
    ui_.shutdown();
    if (window_) { glfwDestroyWindow(window_); window_ = nullptr; }
    glfwTerminate();
    initialized_ = false;
}

void WindowsApp::onFramebufferSize(GLFWwindow* w, int width, int height) {
    auto* app = (WindowsApp*)glfwGetWindowUserPointer(w);
    if (!app) return;
    app->width_ = width;
    app->height_ = height;
}

void WindowsApp::onKey(GLFWwindow* w, int key, int, int action, int) {
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(w, GLFW_TRUE);
    auto* app = static_cast<WindowsApp*>(glfwGetWindowUserPointer(w));
    if (!app || ImGui::GetCurrentContext() == nullptr || ImGui::GetIO().WantCaptureKeyboard) return;
    auto& demo = app->presentation_;
    if (key == GLFW_KEY_SPACE) demo.toggle();
    if (key == GLFW_KEY_F) demo.fog.enabled = !demo.fog.enabled;
    if (key == GLFW_KEY_H) demo.visible = !demo.visible;
    if (key == GLFW_KEY_L) app->showLeaves_ = !app->showLeaves_;
    if (key == GLFW_KEY_P) app->screenshot_ = true;
    if (key == GLFW_KEY_R) app->resetComparisonView();
}

void WindowsApp::onScroll(GLFWwindow* w, double, double dy) {
    auto* app = (WindowsApp*)glfwGetWindowUserPointer(w);
    if (app && !app->ui_.wantsMouse()) {
        app->presentation_.cancel();
        app->camera_.zoom((float)dy);
    }
}
