#pragma once
#include "Decor.h"
#include "Forest.h"
#include "LSystem.h"
#include "Season.h"
#include <string>

struct GLFWwindow;

// ---------------------------------------------------------------------------
//  ImGui 调试面板：实时调 L-system 参数 / 季节 / 阴影
// ---------------------------------------------------------------------------
class DebugUI {
public:
    bool init(GLFWwindow* window);
    void shutdown();

    void beginFrame();
    // 返回 true 表示 L-system 参数变了，需要重建树
    bool draw(LSystemParams& params, SeasonCycle& season, bool& shadows,
              bool& showLeaves, bool& resetView, bool& screenshot,
              int branchCount, int leafCount, float fps, float& windSpeed,
              int fallingCount, int settledCount, bool& addLeafPile, bool& clearLeafPile,
              float& soilRadius, float& soilFeather,
              float& grassDensity, float& grassHeight, float& terrainRelief,
              DecorParams& decor, bool& decorEnabled,
              int decorRocks, int decorShrubs, int decorFlowers,
              ForestParams& forest, bool& forestEnabled, int forestTrees);
    void endFrame();

    bool wantsMouse() const;

private:
    bool initialized_ = false;
};
