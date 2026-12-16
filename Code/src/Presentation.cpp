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

void Presentation::draw(Camera& camera) {
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - 12, 12), ImGuiCond_FirstUseEver, ImVec2(1, 0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(335, 0), ImVec2(400, 620));
    if (ImGui::Begin("镜头演示与大气环境", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::Button(!active ? "播放四季演示 [空格]" : paused ? "继续演示 [空格]" : "暂停演示 [空格]")) toggle();
        ImGui::SameLine();
        if (ImGui::Button("停止")) { if (active) camera = base; cancel(); }
        ImGui::Checkbox("循环播放", &loop);
        ImGui::SameLine();
        ImGui::Checkbox("自动四季轮换", &seasons);
        if (active) {
            if (ImGui::SliderFloat("演示进度", &elapsed, 0, duration, "%.1f / 40 s", ImGuiSliderFlags_AlwaysClamp)) paused = true;
            ImGui::TextDisabled("拖动画面或滚动滚轮可随时接管镜头");
        } else if (ImGui::CollapsingHeader("镜头自动运动")) {
            ImGui::Checkbox("自动环绕", &orbit);
            ImGui::SliderFloat("环绕角速度", &rate, -30, 30, "%.1f °/s");
            if (ImGui::Checkbox("自动推拉", &zoom)) { zoomBase = camera.distance; zoomTime = 0; }
            ImGui::SliderFloat("推拉幅度", &amplitude, 0, 0.48f);
        }
        if (ImGui::CollapsingHeader("昼夜交替", ImGuiTreeNodeFlags_DefaultOpen)) {
            const float h = std::fmod(std::fmod(dayNight.timeOfDay, 24.f) + 24.f, 24.f);
            const int hh = (int)h;
            const int mm = (int)((h - (float)hh) * 60.f);
            const char* phase = (h >= 5.5f && h < 8.0f)   ? "清晨"
                              : (h >= 8.0f && h < 16.5f)  ? "白昼"
                              : (h >= 16.5f && h < 19.2f) ? "黄昏"
                                                          : "夜晚";
            ImGui::Text("当前时刻：%02d:%02d（%s）", hh, mm, phase);
            ImGui::SliderFloat("时间 (小时)", &dayNight.timeOfDay, 0.f, 24.f, "%.2f h", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Checkbox("自动昼夜循环", &dayNight.autoCycle);
            if (dayNight.autoCycle) {
                ImGui::SameLine();
                ImGui::SetNextItemWidth(115.f);
                ImGui::SliderFloat("小时/秒", &dayNight.speed, 0.05f, 3.0f, "%.2f");
            }
            if (ImGui::Button("日出")) { dayNight.timeOfDay = 6.55f; dayNight.autoCycle = false; }
            ImGui::SameLine();
            if (ImGui::Button("正午")) { dayNight.timeOfDay = 10.0f; dayNight.autoCycle = false; }
            ImGui::SameLine();
            if (ImGui::Button("日落")) { dayNight.timeOfDay = 17.45f; dayNight.autoCycle = false; }
            ImGui::SameLine();
            if (ImGui::Button("深夜")) { dayNight.timeOfDay = 23.0f; dayNight.autoCycle = false; }
        }
        if (ImGui::CollapsingHeader("大气、光束与天气", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("开启雾气 [F]", &fog.enabled);
            ImGui::SameLine();
            ImGui::Checkbox("联动季节与降雪", &fog.seasonal);
            ImGui::Checkbox("3D 体积雾", &fog.low);
            ImGui::SameLine();
            ImGui::Checkbox("动态漂移", &fog.dynamic);
            ImGui::SliderFloat("基础雾浓度", &fog.density, 0, 0.045f, "%.4f", ImGuiSliderFlags_AlwaysClamp);
            if (fog.low) {
                ImGui::SliderFloat("雾团强度", &fog.volume, 0, 2.5f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("雾区范围", &fog.range, 6.f, 40.f, "%.0f m", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("雾层高度", &fog.height, 0.2f, 8.f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
            }
            if (fog.dynamic) ImGui::SliderFloat("雾漂移速度", &fog.speed, 0, 2.f);
            ImGui::Checkbox("丁达尔光束 (穿透树冠)", &fog.godRays);
            if (fog.godRays)
                ImGui::SliderFloat("光束强度", &fog.rayStrength, 0.f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Separator();
            ImGui::Checkbox("降雨效果 (雨丝 + 水洼反光)", &fog.rain);
            if (fog.rain)
                ImGui::SliderFloat("降雨强度", &fog.rainIntensity, 0.1f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::Button("重置大气参数")) fog = FogSettings{};
        }
        ImGui::TextDisabled("快捷键：H 隐藏/显示界面   R 重置视角   F 开关雾气");
    }
    ImGui::End();
}
