#include "DebugUI.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <GLFW/glfw3.h>

#include <cmath>
#include <filesystem>
#include <random>

namespace {
void loadChineseFont(ImGuiIO& io) {
    // 优先加载 Windows 系统自带中文字体（微软雅黑 / 等线 / 黑体 / 宋体），无需外部打包字体文件
    const char* candidates[] = {
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/msyh.ttf",
        "C:/Windows/Fonts/Deng.ttf",
        "C:/Windows/Fonts/simhei.ttf",
        "C:/Windows/Fonts/simsun.ttc",
    };
    const char* fontPath = nullptr;
    for (const char* path : candidates) {
        if (std::filesystem::exists(path)) { fontPath = path; break; }
    }
    if (!fontPath) return;

    // 常用简体中文 + 本界面全部汉字与符号（保证零问号、秒启动）
    static ImVector<ImWchar> ranges;
    ranges.clear();
    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
    builder.AddText(
        "²°·—…（）【】：，。、/+-×"
        "优先加载系统自带中文字体微软雅黑等线宋无需外部打包件常用简本界面全补充符号与生僻启动快且零乱码问"
        "洼涟漪簇冠荫梗蕾绯赭灌绽叠滤阔挺拔苍劲疏密飘摇曳晴雾霞暮岚枝梢板根苔藓野花鹅卵石林海丘陵空地"
        "视角环绕推拉昼夜星月雨丝水湿润分形树控制段叶片落堆木态种选择乔樱初始原版化骨架条粗细级沿布最终"
        "精修演进对比保持同一随机子位键各阶效果春盛晚长夏绿秋红冬雪迭代层数叉度干倍率局缩放的半径首高主"
        "展开幅显示朵大小成新留当前参更换棵恢复默认设置日风重存截图场速强联三摆草丛散斜起伏程序山纯平景"
        "物贴裸土周围圆盘范关闭边缘羽壤向过渡柔和宽块旁然境点缀森头在上绘量表尺寸排不并步型心四季积节流"
        "转清渲染操作说明实时阴影提鼠标左拖滚轮格播运镜隐藏气天晨渐浓增深凉继续暂停止循画或可接管交替白"
        "黄昏刻间秒出正午光束降漂移基础团区丁达尔穿透反捷"
        // 合并后的 Environment / Time / System 面板新增文案
        "系统全部回到默认状态将树形季节时间天气风速点缀森林相机程序启动时的状态环境"
        "季节流转大气光束与天气体积雾动态漂移基础浓度团强区范围层速度丁达尔穿透树冠"
        "降雨效果雨丝水洼反光重置参数显示石头灌木野花当前绘制点缀分布半径尺寸倍率重新随机分布"
        "开启周边程序化森林林木棵原型中心空地外缘最小最大树木缩放生成"
        "时间季节流转速度进度春季夏季秋季冬季昼夜交替当前时刻清晨白昼黄昏夜晚小时自动循环日出正午日落深夜"
        "渲染与操作说明开启实时软阴影操作提示鼠标左键拖动环绕视角滚轮缩放空格播放四季运镜隐藏面板开关雾气");
    builder.BuildRanges(&ranges);

    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 1;
    cfg.PixelSnapH  = true;
    io.Fonts->AddFontFromFileTTF(fontPath, 17.0f, &cfg, ranges.Data);
}
} // namespace

bool DebugUI::init(GLFWwindow* window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    loadChineseFont(io);

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.FrameRounding  = 4.0f;
    style.ScaleAllSizes(1.10f);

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
    ImGui::SetNextWindowSize(ImVec2(390, 560), ImGuiCond_FirstUseEver);
    ImGui::Begin("L-System 分形树控制面板");

    ImGui::Text("%.0f FPS   枝段 %d   叶片 %d", fps, branches, leaves);
    ImGui::TextDisabled("空中飘叶 %d   地面落叶堆 %d", fallingCount, settledCount);
    ImGui::Separator();

    if (ImGui::CollapsingHeader("树木形态", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::PushItemWidth(185.0f);
        int species = p.sakura ? 1 : 0;
        if (ImGui::Combo("树种选择", &species, "阔叶乔木\0樱花树\0")) {
            p.sakura = species == 1;
            p.setGenerationStage(4);
            season.setPhase(p.sakura ? 0.0f : 1.0f);
            season.speed = 0.0f;
            showLeaves = true;
            resetView = dirty = true;
        }
        if (!p.sakura) {
            const char* versions[] = {
                "V0 初始原版", "V1 优化骨架", "V2 枝条粗细分级",
                "V3 沿细枝分布叶片", "V4 最终精修版"
            };
            int stage = p.generationStage();
            if (ImGui::Combo("版本演进对比", &stage, versions, IM_ARRAYSIZE(versions))) {
                p.setGenerationStage(stage);
                dirty = true;
            }
            ImGui::SetItemTooltip("保持同一随机种子与机位，一键对比各优化阶段效果。");

        } else {
            ImGui::TextDisabled("春盛花 / 晚春落樱长叶 / 夏绿 / 秋红叶 / 冬雪");
        }
        dirty |= ImGui::SliderInt("分枝迭代层数", &p.iterations, 3, 8);
        dirty |= ImGui::SliderFloat("分叉角度", &p.angleDeg, 5.0f, 60.0f, "%.0f°");
        dirty |= ImGui::SliderFloat("树干粗细倍率", &p.trunkThickness, 0.5f, 2.0f, "%.2fx");
        ImGui::SetItemTooltip("全局缩放树干与枝条的粗细半径。");
        if (p.improvedSkeleton) {
            dirty |= ImGui::SliderFloat("首枝分叉高度", &p.firstBranchHeight, 0.3f, 1.8f, "%.2f");
            dirty |= ImGui::SliderFloat("主枝展开幅度", &p.crownSpread, 1.0f, 2.5f, "%.2fx");
        }
        ImGui::Checkbox(p.sakura ? "显示花朵与树叶 (L)" : "显示树叶 (L)", &showLeaves);
        if (showLeaves && (!p.sakura || season.phase() >= 0.6f)) {
            dirty |= ImGui::SliderFloat("叶片大小", &p.leafSize, 0.10f, 0.50f, "%.2f");
        }

        ImGui::PopItemWidth();
        if (ImGui::Button("随机生成新树")) {
            static std::mt19937 rng{std::random_device{}()};
            p.seed = rng();
            dirty = true;
        }
        ImGui::SetItemTooltip("保留当前参数，更换随机种子生成一棵新树。");
        ImGui::SameLine();
        if (ImGui::Button("恢复默认设置")) {
            p = LSystemParams{};
            season.setPhase(2.0f);
            season.speed = 0.0f;
            showLeaves = true;
            resetView = true;
            windSpeed = 2.2f;   // 恢复秋日微风
            terrainRelief = 1.0f;
            clearLeafPile = true;
            decor = DecorParams{};                       // 环境面板
            decorEnabled = true;
            dirty = true;
        }

        if (ImGui::Button("重置视角 (R)")) resetView = true;
        ImGui::SameLine();
        if (ImGui::Button("保存截图 (P)")) screenshot = true;
    }

    if (ImGui::CollapsingHeader("环境")) {
        ImGui::PushItemWidth(185.0f);
        ImGui::SliderFloat("风速强度", &windSpeed, 0.0f, 12.0f, "%.1f m/s");
        ImGui::SetItemTooltip("联动树冠风摆、灌木野花摇曳、落叶飘散与雨雪斜率（0 = 无风）。");
        ImGui::SliderFloat("地形起伏倍率", &terrainRelief, 0.0f, 2.0f, "%.2fx");
        ImGui::SetItemTooltip("程序化 FBM 山丘高度倍率（0 = 纯平面，全场景物体自动重新贴地）。");
        ImGui::PopItemWidth();

        ImGui::Separator();
        ImGui::TextDisabled("3D 落叶堆积：%d 片", settledCount);
        if (ImGui::Button("叠加落叶堆 (+350)")) addLeafPile = true;
        if (settledCount > 0) {
            ImGui::SameLine();
            if (ImGui::Button("清空落叶堆")) clearLeafPile = true;
        }

        ImGui::Separator();
        ImGui::TextDisabled("大气、光束与天气");
        FogSettings& fog = presentation.fog;
        ImGui::Checkbox("开启雾气 [F]", &fog.enabled);
        ImGui::SameLine();
        ImGui::Checkbox("联动季节与降雪", &fog.seasonal);
        ImGui::Checkbox("3D 体积雾", &fog.low);
        ImGui::SameLine();
        ImGui::Checkbox("动态漂移", &fog.dynamic);
        ImGui::PushItemWidth(185.0f);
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
        ImGui::Checkbox("降雨效果 (雨丝 + 水洼反光)", &fog.rain);
        if (fog.rain)
            ImGui::SliderFloat("降雨强度", &fog.rainIntensity, 0.1f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::PopItemWidth();
        if (ImGui::Button("重置大气参数")) fog = FogSettings{};

        ImGui::Separator();
        ImGui::Checkbox("显示石头、灌木与野花", &decorEnabled);
        ImGui::SetItemTooltip("在起伏地形上随机分布鹅卵石、灌木丛与野花。");
        ImGui::TextDisabled("当前绘制：石头 %d   灌木 %d   野花 %d",
                            decorRocks, decorShrubs, decorFlowers);
        ImGui::PushItemWidth(185.0f);
        ImGui::SliderInt("石头数量", &decor.rocks, 0, 240);
        ImGui::SetItemTooltip("地表随机石块数量（0 = 关闭）。");
        ImGui::SliderInt("灌木数量", &decor.shrubs, 0, 80);
        ImGui::SetItemTooltip("地表随机灌木丛数量（0 = 关闭）。");
        ImGui::SliderInt("野花数量", &decor.flowers, 0, 1600);
        ImGui::SetItemTooltip("成簇生长的野花数量（0 = 关闭）。");
        ImGui::SliderFloat("点缀分布半径", &decor.radius, 6.0f, 32.0f, "%.0f m");
        ImGui::SetItemTooltip("环境点缀向外分布的最大半径。");
        ImGui::SliderFloat("石头尺寸倍率", &decor.rockScale, 0.4f, 2.0f, "%.2fx");
        ImGui::SetItemTooltip("全局石块大小缩放。");
        ImGui::PopItemWidth();
        if (ImGui::Button("重新随机分布")) {
            static std::mt19937 rng{std::random_device{}()};
            decor.seed = rng();
        }
        ImGui::SetItemTooltip("更换随机种子，重新排布石头、灌木与野花位置。");

        ImGui::Separator();
        ImGui::Checkbox("开启周边程序化森林", &forestEnabled);
        ImGui::SetItemTooltip("在主树空地外围的丘陵上生成 5 种不同形态的 L-System 林木，并同步风摆与落叶。");
        ImGui::BeginDisabled(!forestEnabled);
        ImGui::TextDisabled("当前林木：%d 棵（5 种 L-System 树形原型）", forestTrees);
        ImGui::PushItemWidth(185.0f);
        ImGui::SliderInt("森林树木数量", &forest.count, 0, 60);
        ImGui::SliderFloat("中心空地半径", &forest.innerRadius, 6.0f, 18.0f, "%.1f m");
        ImGui::SliderFloat("森林外缘半径", &forest.outerRadius, 18.0f, 45.0f, "%.0f m");
        ImGui::SliderFloat("最小树木缩放", &forest.minScale, 0.45f, 1.0f, "%.2fx");
        ImGui::SliderFloat("最大树木缩放", &forest.maxScale, 0.90f, 1.6f, "%.2fx");
        if (forest.outerRadius < forest.innerRadius + 4.0f) forest.outerRadius = forest.innerRadius + 4.0f;
        if (forest.maxScale < forest.minScale + 0.05f) forest.maxScale = forest.minScale + 0.05f;
        ImGui::PopItemWidth();
        if (ImGui::Button("重新生成森林")) {
            static std::mt19937 rng{std::random_device{}()};
            forest.seed = rng();
        }
        ImGui::EndDisabled();
    }

    if (ImGui::CollapsingHeader("时间")) {
        ImGui::TextDisabled("季节流转");
        ImGui::PushItemWidth(185.0f);
        ImGui::SliderFloat("季节流转速度", &season.speed, 0.0f, 0.5f, "%.3f /s");
        float phase = season.phase();
        if (ImGui::SliderFloat("季节进度", &phase, 0.0f, 4.0f, "%.2f")) season.setPhase(phase);
        ImGui::PopItemWidth();
        if (ImGui::Button("春季")) {
            season.setPhase(0.0f);
            if (p.sakura) dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("夏季")) season.setPhase(1.0f);
        ImGui::SameLine();
        if (ImGui::Button("秋季")) season.setPhase(2.0f);
        ImGui::SameLine();
        if (ImGui::Button("冬季")) season.setPhase(3.0f);

        ImGui::Separator();
        ImGui::TextDisabled("昼夜交替");
        DayNightSettings& dn = presentation.dayNight;
        const float h = std::fmod(std::fmod(dn.timeOfDay, 24.f) + 24.f, 24.f);
        const int hh = (int)h;
        const int mm = (int)((h - (float)hh) * 60.f);
        const char* dayPhase = (h >= 5.5f && h < 8.0f)   ? "清晨"
                             : (h >= 8.0f && h < 16.5f)  ? "白昼"
                             : (h >= 16.5f && h < 19.2f) ? "黄昏"
                                                         : "夜晚";
        ImGui::Text("当前时刻：%02d:%02d（%s）", hh, mm, dayPhase);
        ImGui::PushItemWidth(185.0f);
        ImGui::SliderFloat("时间 (小时)", &dn.timeOfDay, 0.f, 24.f, "%.2f h", ImGuiSliderFlags_AlwaysClamp);
        ImGui::PopItemWidth();
        ImGui::Checkbox("自动昼夜循环", &dn.autoCycle);
        if (dn.autoCycle) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(115.f);
            ImGui::SliderFloat("小时/秒", &dn.speed, 0.05f, 3.0f, "%.2f");
        }
        if (ImGui::Button("日出"))   { dn.timeOfDay = 6.55f; dn.autoCycle = false; }
        ImGui::SameLine();
        if (ImGui::Button("正午"))   { dn.timeOfDay = 10.0f; dn.autoCycle = false; }
        ImGui::SameLine();
        if (ImGui::Button("日落"))   { dn.timeOfDay = 17.45f; dn.autoCycle = false; }
        ImGui::SameLine();
        if (ImGui::Button("深夜"))   { dn.timeOfDay = 23.0f; dn.autoCycle = false; }
    }

    if (ImGui::CollapsingHeader("渲染与操作说明")) {
        ImGui::Checkbox("开启实时软阴影 (Shadow Map)", &shadows);
        ImGui::TextWrapped("操作提示：鼠标左键拖动环绕视角，滚轮缩放，空格播放四季运镜，H 隐藏面板，F 开关雾气。");
    }

    ImGui::End();
    return dirty;
}
