#pragma once
#include "Camera.h"
#include "Season.h"

struct FogSettings {
    bool enabled = true, seasonal = true, low = true, dynamic = true, godRays = true;
    bool rain = false;
    float volume = 0.85f, rayStrength = 0.85f, rainIntensity = 0.78f;
    float density = 0.011f, height = 2.0f, range = 18.f, speed = 0.45f;
    float strength(const SeasonCycle&, float snow, float time, float timeOfDay = 10.f, float rainAmount = 0.f) const;
};

struct DayNightSettings {
    float timeOfDay = 15.80f;  // 0~24 小时（默认 15:48 暖金秋日午后斜阳，与初落散叶首帧一致）
    bool  autoCycle = false;   // 自动昼夜交替
    float speed     = 0.50f;   // 自动推进速率（小时/秒；0.5 -> 48 秒一昼夜）
};

class Presentation {
public:
    FogSettings fog;
    DayNightSettings dayNight;
    bool visible = true;
    void draw(Camera&, bool& resetAll);
    void update(float dt, Camera&, SeasonCycle&);
    void toggle();
    void resetAll();   // 恢复面板与大气/昼夜参数的启动默认值，并停止演示与镜头运动
    void setHome(const Camera& view) { cancel(); base = view; }
    void cancel();
    void sample(float seconds, Camera&, SeasonCycle&) const;
private:
    Camera base;
    bool active = false, paused = false, loop = true, seasons = true;
    bool orbit = false, zoom = false;
    float zoomBase = 0, elapsed = 0, rate = 10, amplitude = 0.22f, zoomTime = 0;
};
