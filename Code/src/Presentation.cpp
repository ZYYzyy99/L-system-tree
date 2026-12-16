#include "Presentation.h"
#include <imgui.h>
#include <cmath>
#include <algorithm>

namespace {
constexpr float duration = 40.0f;
// Relative framing keeps the path proportional to the current tree.
struct Shot { float time, distance, pitch, lift; };
constexpr Shot shots[] = {
    {0, 1.04f, 10, 0}, {7, 0.52f, 5, 0.052f}, {14, 0.78f, 16, 0.0f},
    {23, 0.82f, 4, -0.025f}, {32, 0.96f, 10, 0}, {40, 1.04f, 10, 0}
};
}

float FogSettings::strength(const SeasonCycle& season, float snow, float time, float timeOfDay, float rainAmount) const {
    if (!enabled) return 0;
    constexpr float weights[] = {1.45f, 1.0f, 1.24f, 1.65f};
    float amount = density;
    if (seasonal)
        amount *= glm::mix(weights[season.indexA()], weights[season.indexB()],
                           glm::smoothstep(0.f, 1.f, season.blend())) + 0.8f * snow;
    // 联动昼夜与天气：清晨（5:00~8:30）晨雾渐浓，雨天增浓雨雾，深夜微增凉雾
    const float h = std::fmod(std::fmod(timeOfDay, 24.f) + 24.f, 24.f);
    const float dawnDelta = (h - 6.5f) / 1.45f;
    const float dawnBoost = 0.36f * std::exp(-dawnDelta * dawnDelta);
    const float nightFactor = (h >= 20.f || h <= 4.5f) ? 0.14f : 0.0f;
    const float rainBoost = 0.72f * std::clamp(rainAmount, 0.f, 1.f);
    amount *= 1.f + dawnBoost + nightFactor + rainBoost;
    if (dynamic) amount *= 1.f + 0.14f * std::sin(time * speed);
    return amount;
}

void Presentation::cancel() {
    active = paused = orbit = zoom = false;
}

void Presentation::resetAll() {
    fog = FogSettings{};
    dayNight = DayNightSettings{};
    cancel();
    loop = true;
    seasons = true;
    elapsed = 0;
    rate = 10;
    amplitude = 0.22f;
    zoomTime = 0;
}

void Presentation::toggle() {
    if (active) {
        if (elapsed >= duration) elapsed = 0;
        paused = !paused;
        return;
    }
    cancel();
    elapsed = 0;
    active = true;
}

void Presentation::sample(float seconds, Camera& camera, SeasonCycle& season) const {
    const float t = std::clamp(seconds, 0.f, duration);
    int i = 1;
    while (shots[i].time < t) ++i;
    const Shot& a = shots[i-1];
    const Shot& b = shots[i];
    float u = glm::smoothstep(a.time, b.time, t);
    camera.yawDeg = base.yawDeg + t * (360.f / duration);
    camera.pitchDeg = glm::mix(a.pitch, b.pitch, u);
    camera.distance = std::clamp(base.distance * glm::mix(a.distance, b.distance, u), 3.f, 120.f);
    camera.target = base.target + glm::vec3(0, base.distance * glm::mix(a.lift, b.lift, u), 0);
    // Hold each season for six seconds, then blend to the next over four.
    if (seasons) season.setPhase(std::floor(t / 10.f) + glm::smoothstep(6.f, 10.f, std::fmod(t, 10.f)));
}

void Presentation::update(float dt, Camera& camera, SeasonCycle& season) {
    if (dayNight.autoCycle && !paused) {
        dayNight.timeOfDay = std::fmod(dayNight.timeOfDay + dayNight.speed * dt, 24.f);
        if (dayNight.timeOfDay < 0.f) dayNight.timeOfDay += 24.f;
    }
    if (!active || (!seasons && !paused)) season.update(dt);
    if (active) {
        if (!paused) elapsed += dt;
        if (elapsed >= duration) {
            if (loop) elapsed = std::fmod(elapsed, duration);
            else { elapsed = duration; paused = true; }
        }
        sample(elapsed, camera, season);
    } else {
        if (orbit) camera.yawDeg += dt * rate;
        if (zoom) {
            zoomTime += dt;
            camera.distance = std::clamp(zoomBase * (1.f - amplitude * std::sin(zoomTime * 0.45f)), 3.f, 120.f);
        }
    }
}

void Presentation::draw(Camera& camera, bool& resetAll) {
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - 12, 12), ImGuiCond_FirstUseEver, ImVec2(1,0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(312, 0), ImVec2(370, 550));
    if (ImGui::Begin("System", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::Button(!active ? "Play demo [Space]" : paused ? "Resume [Space]" : "Pause [Space]")) toggle();
        ImGui::SameLine();
        if (ImGui::Button("Stop")) { if (active) camera = base; cancel(); }
        ImGui::Checkbox("Loop", &loop);
        ImGui::SameLine();
        ImGui::Checkbox("Auto seasons", &seasons);
        if (active) {
            if (ImGui::SliderFloat("Timeline", &elapsed, 0, duration, "%.1f / 40 s", ImGuiSliderFlags_AlwaysClamp)) paused = true;
            ImGui::TextDisabled("Drag scene or scroll to take control");
        } else if (ImGui::CollapsingHeader("Camera motion")) {
            ImGui::Checkbox("Auto orbit", &orbit);
            ImGui::SliderFloat("Rotation", &rate, -30, 30, "%.1f deg/s");
            if (ImGui::Checkbox("Auto zoom", &zoom)) { zoomBase = camera.distance; zoomTime = 0; }
            ImGui::SliderFloat("Zoom range", &amplitude, 0, 0.48f);
        }
        ImGui::Separator();
        if (ImGui::Button("Reset all to defaults")) {
            resetAll = true;
        }
        ImGui::SetItemTooltip("Restore the whole scene to its startup state: tree, season, time, "
                              "weather, wind, decorations and camera.");
        ImGui::TextDisabled("H  Hide UI     R  Reset view");
    }
    ImGui::End();
}
