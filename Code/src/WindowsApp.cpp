#include "WindowsApp.h"
#include "GL.h"
#include "ProcTex.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <filesystem>
#include <vector>

#ifndef GL_SHADING_LANGUAGE_VERSION
#define GL_SHADING_LANGUAGE_VERSION 0x8B8C
#endif

namespace {
const glm::vec3 kSunDir = glm::normalize(glm::vec3(0.5f, 0.8f, 0.4f));
constexpr float kFogDensity = 0.006f;
constexpr float kShadowBias = 0.0035f;
constexpr int   kPCFRadius  = 2;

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
bool WindowsApp::init(const char* title, int width, int height) {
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

    // 四季各一套树皮 / 叶子贴图
    for (int i = 0; i < 4; ++i) {
        if (!barkTex_[i].create2D(512, 512, toRGBA(proc::bark(512, i)), true, Texture::Wrap::Repeat)) return false;
        if (!leafTex_[i].create2D(256, 256, proc::leaf(256, i), true, Texture::Wrap::ClampToEdge)) return false;
    }

    if (!sky_.create(256, kSunDir))    return false;
    if (!ground_.create(180.0f, 4.0f)) return false;
    if (!shadow_.create(2048))         return false;

    params_.iterations = 6;
    tree_.rebuild(params_);
    std::printf("[Tree] branches=%d leaves=%d\n", tree_.branchCount(), tree_.leafCount());

    camera_.target   = tree_.center();
    camera_.distance = tree_.radius() * 2.6f;

    if (!ui_.init(window_)) { std::fprintf(stderr, "imgui init failed\n"); return false; }
    return true;
}

bool WindowsApp::createWindow(const char* title) {
    window_ = glfwCreateWindow(width_, height_, title, nullptr, nullptr);
    if (!window_) { std::fprintf(stderr, "create window failed\n"); return false; }
    return true;
}

// ---------------------------------------------------------------------------
void WindowsApp::run() {
    double lastTime = glfwGetTime();
    while (!glfwWindowShouldClose(window_)) {
        glfwPollEvents();
        const double now = glfwGetTime();
        const float dt = (float)(now - lastTime);
        lastTime = now;

        fps_ = (dt > 0.0f) ? fps_ * 0.9f + (1.0f / dt) * 0.1f : fps_;

        ui_.beginFrame();
        const bool dirty = ui_.draw(params_, season_, shadows_,
                                    tree_.branchCount(), tree_.leafCount(), fps_);
        if (dirty) tree_.rebuild(params_);

        season_.update(dt);
        handleInput(dt);
        render();
        ui_.endFrame();



        glfwSwapBuffers(window_);
    }
}

void WindowsApp::handleInput(float) {
    if (ui_.wantsMouse()) { dragging_ = false; return; }

    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(window_, &mx, &my);
    if (glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
        if (!dragging_) { dragging_ = true; lastX_ = mx; lastY_ = my; }
        camera_.orbit((float)(mx - lastX_), (float)(my - lastY_));
        lastX_ = mx; lastY_ = my;
    } else {
        dragging_ = false;
    }
}

// ---------------------------------------------------------------------------
void WindowsApp::applyLighting(const Shader& sh, const SeasonLook& look, const glm::mat4& lightMat) const {
    sh.set("uCameraPos", camera_.position());
    sh.set("uLightDir", kSunDir);
    sh.set("uLightColor", look.sunColor * look.sunIntensity);
    sh.set("uAmbient", look.ambient);
    sh.set("uLightSpace", lightMat);

    sh.set("uShadowMap", 2);
    sh.set("uShadowEnabled", shadows_ ? 1 : 0);
    sh.set("uShadowBias", kShadowBias);
    sh.set("uShadowTexel", 1.0f / (float)shadow_.size());
    sh.set("uPCFRadius", kPCFRadius);

    sh.set("uFogColor", look.fogColor);
    sh.set("uFogDensity", kFogDensity);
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
    tree_.drawTrunk();

    glDisable(GL_CULL_FACE);
    depthLeafShader_.use();
    depthLeafShader_.set("uLightSpace", lightMat);
    depthLeafShader_.set("uTexture", 0);
    depthLeafShader_.set("uAlphaCutoff", 0.5f);
    depthLeafShader_.set("uLeafDensity", look.leafDensity);
    leafTex_[indexA].bind(0);
    tree_.drawLeaves();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glCullFace(GL_BACK);
    glEnable(GL_CULL_FACE);
}

void WindowsApp::render() {
    int fbW = 0, fbH = 0;
    glfwGetFramebufferSize(window_, &fbW, &fbH);
    if (fbW <= 0 || fbH <= 0) return;

    const int iA = season_.indexA();
    const int iB = season_.indexB();
    const float blend = season_.blend();
    const SeasonLook look = blendLook(seasonLook(iA), seasonLook(iB), blend);

    const float aspect = (float)fbW / (float)fbH;
    const glm::mat4 proj = camera_.projection(aspect);
    const glm::mat4 view = camera_.view();
    const glm::mat4 vp   = proj * view;
    const glm::mat4 lightMat = shadow_.lightMatrix(tree_.center(), tree_.radius(), kSunDir);

    if (shadows_) shadowPass(lightMat, look, iA);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbW, fbH);
    glClearColor(look.fogColor.r, look.fogColor.g, look.fogColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // 天空盒
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    skyShader_.use();
    skyShader_.set("uViewProj", proj * glm::mat4(glm::mat3(view)));
    skyShader_.set("uSky", 0);
    skyShader_.set("uTint", look.skyTint);
    sky_.bindTexture(0);
    sky_.draw();
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);

    shadow_.bindTexture(2);

    // 地面（单张草地贴图，A/B 指向同一张）
    meshShader_.use();
    applyLighting(meshShader_, look, lightMat);
    meshShader_.set("uModel", glm::mat4(1.0f));
    meshShader_.set("uViewProj", vp);
    meshShader_.set("uBaseColor", look.groundTint);
    meshShader_.set("uTexA", 0);
    meshShader_.set("uTexB", 1);
    meshShader_.set("uBlend", 0.0f);
    meshShader_.set("uShininess", 8.0f);
    ground_.bindTexture(0);
    ground_.bindTexture(1);
    ground_.draw();

    // 树干：两套树皮交叉淡入
    barkTex_[iA].bind(0);
    barkTex_[iB].bind(1);
    meshShader_.set("uBaseColor", look.barkTint);
    meshShader_.set("uBlend", blend);
    meshShader_.set("uShininess", 32.0f);
    tree_.drawTrunk();

    // 叶子
    leafShader_.use();
    applyLighting(leafShader_, look, lightMat);
    leafShader_.set("uViewProj", vp);
    leafShader_.set("uBaseColor", look.leafTint);
    leafShader_.set("uTexA", 0);
    leafShader_.set("uTexB", 1);
    leafShader_.set("uBlend", blend);
    leafShader_.set("uAlphaCutoff", 0.5f);
    leafShader_.set("uLeafDensity", look.leafDensity);
    leafShader_.set("uAmbient", look.ambient * 1.7f);
    leafTex_[iA].bind(0);
    leafTex_[iB].bind(1);

    glDisable(GL_CULL_FACE);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    tree_.drawLeaves();
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glEnable(GL_CULL_FACE);
}

// ---------------------------------------------------------------------------
void WindowsApp::shutdown() {
    if (!initialized_) return;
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
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(w, GLFW_TRUE);
}

void WindowsApp::onScroll(GLFWwindow* w, double, double dy) {
    auto* app = (WindowsApp*)glfwGetWindowUserPointer(w);
    if (app) app->camera_.zoom((float)dy);
}




