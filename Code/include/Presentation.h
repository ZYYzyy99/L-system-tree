#pragma once
#include "Camera.h"
#include "Season.h"

struct FogSettings {
    bool enabled = true, seasonal = true, low = true, dynamic = true, godRays = true;
    float volume = 1.f, rayStrength = 0.85f;
    float density = 0.013f, height = 2.2f, range = 18.f, speed = 0.45f;
    float strength(const SeasonCycle&, float snow, float time, float timeOfDay = 10.f) const;
};

struct DayNightSettings {
    float timeOfDay = 10.0f;   // 0~24 小时（默认 10:00，保留既有白天取景光向）
    bool  autoCycle = false;   // 自动昼夜交替
    float speed     = 0.50f;   // 自动推进速率（小时/秒；0.5 -> 48 秒一昼夜）
};

class Presentation {
public:
    FogSettings fog;
    DayNightSettings dayNight;
    bool visible = true;
    void draw(Camera&);
    void update(float dt, Camera&, SeasonCycle&);
    void toggle();
    void setHome(const Camera& view) { cancel(); base = view; }
    void cancel();
    void sample(float seconds, Camera&, SeasonCycle&) const;
private:
    Camera base;
    bool active = false, paused = false, loop = true, seasons = true;
    bool orbit = false, zoom = false;
    float zoomBase = 0, elapsed = 0, rate = 10, amplitude = 0.22f, zoomTime = 0;
};
