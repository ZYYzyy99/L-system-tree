#include "DebugUI.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <GLFW/glfw3.h>

#include <cmath>
#include <random>

bool DebugUI::init(GLFWwindow* window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;

    ImGui::StyleColorsDark();
    ImGui::GetStyle().ScaleAllSizes(1.15f);

    if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) return false;
    if (!ImGui_ImplOpenGL3_Init("#version 330")) return false;

    initialized_ = true;
    return true;
}

void DebugUI::shutdown() {
    if (!initialized_) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    initialized_ = false;
}

void DebugUI::beginFrame() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void DebugUI::endFrame() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool DebugUI::wantsMouse() const { return ImGui::GetIO().WantCaptureMouse; }

bool DebugUI::draw(LSystemParams& p, SeasonCycle& season, bool& shadows,
                   int branches, int leaves, float fps) {
    bool dirty = false;

    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(340, 560), ImGuiCond_FirstUseEver);
    ImGui::Begin("L-System Tree");

    ImGui::Text("%.0f FPS   branches %d   leaves %d", fps, branches, leaves);
    ImGui::Separator();

    if (ImGui::CollapsingHeader("L-System", ImGuiTreeNodeFlags_DefaultOpen)) {
        dirty |= ImGui::SliderInt("iterations", &p.iterations, 3, 8);
        dirty |= ImGui::SliderFloat("angle", &p.angleDeg, 5.0f, 60.0f, "%.0f deg");
        dirty |= ImGui::SliderFloat("length scale", &p.lengthScale, 0.5f, 0.95f, "%.2f");
        dirty |= ImGui::SliderFloat("radius scale", &p.radiusScale, 0.4f, 0.9f, "%.2f");
        dirty |= ImGui::SliderFloat("tropism", &p.tropism, 0.0f, 0.6f, "%.2f");
        dirty |= ImGui::SliderFloat("leaf size", &p.leafSize, 0.10f, 0.50f, "%.2f");

        int seed = (int)p.seed;
        if (ImGui::InputInt("seed", &seed)) { p.seed = (unsigned)seed; dirty = true; }
        if (ImGui::Button("Random seed")) {
            p.seed = std::mt19937{std::random_device{}()}();
            dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Regenerate")) dirty = true;
    }

    if (ImGui::CollapsingHeader("Seasons", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("speed", &season.speed, 0.0f, 0.5f, "%.3f /s");
        float phase = season.phase();
        if (ImGui::SliderFloat("phase", &phase, 0.0f, 4.0f, "%.2f")) season.setPhase(phase);
        if (ImGui::Button("Spring")) season.setPhase(0.0f);
        ImGui::SameLine();
        if (ImGui::Button("Summer")) season.setPhase(1.0f);
        ImGui::SameLine();
        if (ImGui::Button("Autumn")) season.setPhase(2.0f);
        ImGui::SameLine();
        if (ImGui::Button("Winter")) season.setPhase(3.0f);
    }

    if (ImGui::CollapsingHeader("Render")) {
        ImGui::Checkbox("shadow map", &shadows);
        ImGui::TextWrapped("Drag with left mouse to orbit, wheel to zoom.");
    }

    ImGui::End();
    return dirty;
}
