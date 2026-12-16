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

bool DebugUI::draw(LSystemParams& p, SeasonCycle& season, Presentation& presentation, bool& shadows,
                   bool& showLeaves, bool& resetView, bool& screenshot,
                   int branches, int leaves, float fps, float& windSpeed,
                   int fallingCount, int settledCount, bool& addLeafPile, bool& clearLeafPile,
                   float& terrainRelief,
                   DecorParams& decor, bool& decorEnabled,
                   int decorRocks, int decorShrubs, int decorFlowers,
                   ForestParams& forest, bool& forestEnabled, int forestTrees) {
    bool dirty = false;

    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(365, 500), ImGuiCond_FirstUseEver);
    ImGui::Begin("L-System Tree");

    ImGui::Text("%.0f FPS  branches %d  leaves %d", fps, branches, leaves);
    ImGui::TextDisabled("falling %d   leaf pile %d", fallingCount, settledCount);
    ImGui::Separator();

    if (ImGui::CollapsingHeader("Tree shape", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::PushItemWidth(180.0f);
        int species = p.sakura ? 1 : 0;
        if (ImGui::Combo("Tree species", &species, "Broadleaf\0Cherry blossom\0")) {
            p.sakura = species == 1;
            p.setGenerationStage(4);
            season.setPhase(p.sakura ? 0.0f : 1.0f);
            season.speed = 0.0f;
            showLeaves = true;
            resetView = dirty = true;
        }
        if (!p.sakura) {
            const char* versions[] = {
                "Original", "1. New skeleton", "2. Branch sizes",
                "3. Leaves along twigs", "4. Final (smooth mesh)"
            };
            int stage = p.generationStage();
            if (ImGui::Combo("Compare versions", &stage, versions, IM_ARRAYSIZE(versions))) {
                p.setGenerationStage(stage);
                dirty = true;
            }
            ImGui::SetItemTooltip("Compare with the same tree seed and camera.");

        } else {
            ImGui::TextDisabled("Spring bloom  /  Summer foliage");
        }
        dirty |= ImGui::SliderInt("Branching levels", &p.iterations, 3, 8);
        dirty |= ImGui::SliderFloat("Branch angle", &p.angleDeg, 5.0f, 60.0f, "%.0f deg");
        dirty |= ImGui::SliderFloat("Trunk thickness", &p.trunkThickness, 0.5f, 2.0f, "%.2fx");
        ImGui::SetItemTooltip("Overall trunk thickness (global radius multiplier).");
        if (p.improvedSkeleton) {
            dirty |= ImGui::SliderFloat("First branch height", &p.firstBranchHeight, 0.3f, 1.8f, "%.2f");
            dirty |= ImGui::SliderFloat("Main branch spread", &p.crownSpread, 1.0f, 2.5f, "%.2fx");
        }
        ImGui::Checkbox(p.sakura ? "Flowers & leaves (L)" : "Show leaves (L)", &showLeaves);
        if (showLeaves && (!p.sakura || season.phase() >= 0.6f)) {
            dirty |= ImGui::SliderFloat("Leaf size", &p.leafSize, 0.10f, 0.50f, "%.2f");
        }

        ImGui::PopItemWidth();
        if (ImGui::Button("Randomize tree")) {
            static std::mt19937 rng{std::random_device{}()};
            p.seed = rng();
            dirty = true;
        }
        ImGui::SetItemTooltip("Generate a different tree with the current settings.");
        ImGui::SameLine();
        if (ImGui::Button("Restore defaults")) {
            p = LSystemParams{};
            season.setPhase(2.0f);
            season.speed = 0.0f;
            showLeaves = true;
            resetView = true;
            windSpeed = 2.2f;   // 恢复秋日微风
            terrainRelief = 1.0f;
            clearLeafPile = true;
            decor = DecorParams{};                       // Environment 面板
            decorEnabled = true;
            dirty = true;
        }

        if (ImGui::Button("Reset view (R)")) resetView = true;
        ImGui::SameLine();
        if (ImGui::Button("Save screenshot (P)")) screenshot = true;
    }

    if (ImGui::CollapsingHeader("Environment")) {
        ImGui::PushItemWidth(180.0f);
        ImGui::SliderFloat("Wind speed", &windSpeed, 0.0f, 12.0f, "%.1f m/s");
        ImGui::SetItemTooltip("Wind strength: branches sway and leaves flutter. 0 = calm.");
        ImGui::SliderFloat("Terrain relief", &terrainRelief, 0.0f, 2.0f, "%.2fx");
        ImGui::SetItemTooltip("Procedural FBM hill height multiplier (0 = flat plane).");
        ImGui::PopItemWidth();

        ImGui::Separator();
        ImGui::TextDisabled("3D fallen leaf pile: %d leaves", settledCount);
        if (ImGui::Button("Add leaf pile (+350)")) addLeafPile = true;
        if (settledCount > 0) {
            ImGui::SameLine();
            if (ImGui::Button("Clear leaf pile")) clearLeafPile = true;
        }

        ImGui::Separator();
        ImGui::TextDisabled("Atmosphere");
        FogSettings& fog = presentation.fog;
        ImGui::Checkbox("Fog [F]", &fog.enabled);
        ImGui::SameLine();
        ImGui::Checkbox("Season + snow", &fog.seasonal);
        ImGui::Checkbox("3D mist", &fog.low);
        ImGui::SameLine();
        ImGui::Checkbox("Dynamic", &fog.dynamic);
        ImGui::PushItemWidth(180.0f);
        ImGui::SliderFloat("Density", &fog.density, 0, 0.045f, "%.4f", ImGuiSliderFlags_AlwaysClamp);
        if (fog.low) {
            ImGui::SliderFloat("Mist amount", &fog.volume, 0, 2.5f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("Range", &fog.range, 6.f, 40.f, "%.0f m", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("Height", &fog.height, 0.2f, 8.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        }
        if (fog.dynamic) ImGui::SliderFloat("Speed", &fog.speed, 0, 2.f);
        ImGui::Checkbox("God rays (light shafts)", &fog.godRays);
        if (fog.godRays)
            ImGui::SliderFloat("Ray intensity", &fog.rayStrength, 0.f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::Checkbox("Rain (splashes + wet)", &fog.rain);
        if (fog.rain)
            ImGui::SliderFloat("Rain intensity", &fog.rainIntensity, 0.1f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::PopItemWidth();
        if (ImGui::Button("Reset fog")) fog = FogSettings{};

        ImGui::Separator();
        ImGui::Checkbox("Scatter rocks, shrubs, flowers", &decorEnabled);
        ImGui::SetItemTooltip("Environment decoration (rocks / shrubs / wildflowers) around the tree.");
        ImGui::TextDisabled("drawn: %d rocks   %d shrubs   %d flowers",
                            decorRocks, decorShrubs, decorFlowers);
        ImGui::PushItemWidth(180.0f);
        ImGui::SliderInt("Rocks", &decor.rocks, 0, 240);
        ImGui::SetItemTooltip("Number of rocks. 0 = off.");
        ImGui::SliderInt("Shrubs", &decor.shrubs, 0, 80);
        ImGui::SetItemTooltip("Number of bushes. 0 = off.");
        ImGui::SliderInt("Wildflowers", &decor.flowers, 0, 1600);
        ImGui::SetItemTooltip("Number of wildflowers, grown in patches. 0 = off.");
        ImGui::SliderFloat("Scatter radius", &decor.radius, 6.0f, 32.0f, "%.0f m");
        ImGui::SetItemTooltip("Outer radius of the decorated area around the tree.");
        ImGui::SliderFloat("Rock size", &decor.rockScale, 0.4f, 2.0f, "%.2fx");
        ImGui::SetItemTooltip("Global rock size multiplier.");
        ImGui::PopItemWidth();
        if (ImGui::Button("Rescatter")) {
            static std::mt19937 rng{std::random_device{}()};
            decor.seed = rng();
        }
        ImGui::SetItemTooltip("Generate a different random arrangement (same tree, same settings).");

        ImGui::Separator();
        ImGui::Checkbox("Surrounding forest", &forestEnabled);
        ImGui::SetItemTooltip("Generate varied L-system trees across the surrounding rolling hills.");
        ImGui::BeginDisabled(!forestEnabled);
        ImGui::TextDisabled("forest: %d varied trees (5 L-system forms)", forestTrees);
        ImGui::PushItemWidth(180.0f);
        ImGui::SliderInt("Forest trees", &forest.count, 0, 60);
        ImGui::SliderFloat("Clearing radius", &forest.innerRadius, 6.0f, 18.0f, "%.1f m");
        ImGui::SliderFloat("Forest radius", &forest.outerRadius, 18.0f, 45.0f, "%.0f m");
        ImGui::SliderFloat("Min tree scale", &forest.minScale, 0.45f, 1.0f, "%.2fx");
        ImGui::SliderFloat("Max tree scale", &forest.maxScale, 0.90f, 1.6f, "%.2fx");
        if (forest.outerRadius < forest.innerRadius + 4.0f) forest.outerRadius = forest.innerRadius + 4.0f;
        if (forest.maxScale < forest.minScale + 0.05f) forest.maxScale = forest.minScale + 0.05f;
        ImGui::PopItemWidth();
        if (ImGui::Button("Regenerate forest")) {
            static std::mt19937 rng{std::random_device{}()};
            forest.seed = rng();
        }
        ImGui::EndDisabled();
    }

    if (ImGui::CollapsingHeader("Time")) {
        ImGui::TextDisabled("Seasons");
        ImGui::PushItemWidth(180.0f);
        ImGui::SliderFloat("speed", &season.speed, 0.0f, 0.5f, "%.3f /s");
        float phase = season.phase();
        if (ImGui::SliderFloat("phase", &phase, 0.0f, 4.0f, "%.2f")) season.setPhase(phase);
        ImGui::PopItemWidth();
        if (ImGui::Button("Spring")) {
            season.setPhase(0.0f);
            if (p.sakura) dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Summer")) season.setPhase(1.0f);
        ImGui::SameLine();
        if (ImGui::Button("Autumn")) season.setPhase(2.0f);
        ImGui::SameLine();
        if (ImGui::Button("Winter")) season.setPhase(3.0f);

        ImGui::Separator();
        ImGui::TextDisabled("Day & Night");
        DayNightSettings& dn = presentation.dayNight;
        const float h = std::fmod(std::fmod(dn.timeOfDay, 24.f) + 24.f, 24.f);
        const int hh = (int)h;
        const int mm = (int)((h - (float)hh) * 60.f);
        const char* dayPhase = (h >= 5.5f && h < 8.0f)   ? "Dawn"
                             : (h >= 8.0f && h < 16.5f)  ? "Day"
                             : (h >= 16.5f && h < 19.2f) ? "Sunset"
                                                         : "Night";
        ImGui::Text("Clock: %02d:%02d  (%s)", hh, mm, dayPhase);
        ImGui::PushItemWidth(180.0f);
        ImGui::SliderFloat("Time (h)", &dn.timeOfDay, 0.f, 24.f, "%.2f h", ImGuiSliderFlags_AlwaysClamp);
        ImGui::PopItemWidth();
        ImGui::Checkbox("Auto cycle", &dn.autoCycle);
        if (dn.autoCycle) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120.f);
            ImGui::SliderFloat("h/s", &dn.speed, 0.05f, 3.0f, "%.2f");
        }
        if (ImGui::Button("Dawn"))   { dn.timeOfDay = 6.55f; dn.autoCycle = false; }
        ImGui::SameLine();
        if (ImGui::Button("Day"))    { dn.timeOfDay = 10.0f; dn.autoCycle = false; }
        ImGui::SameLine();
        if (ImGui::Button("Sunset")) { dn.timeOfDay = 17.45f; dn.autoCycle = false; }
        ImGui::SameLine();
        if (ImGui::Button("Night"))  { dn.timeOfDay = 23.0f; dn.autoCycle = false; }
    }

    if (ImGui::CollapsingHeader("Render")) {
        ImGui::Checkbox("shadow map", &shadows);
        ImGui::TextWrapped("Drag with left mouse to orbit, wheel to zoom.");
    }

    ImGui::End();
    return dirty;
}
