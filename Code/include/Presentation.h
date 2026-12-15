#pragma once
#include "Camera.h"
#include "Season.h"

struct FogSettings {
    bool enabled = true, seasonal = true, low = true, dynamic = true;
    float volume = 1.f;
    float density = 0.013f, height = 2.2f, range = 18.f, speed = 0.45f;
    float strength(const SeasonCycle&, float snow, float time) const;
};

class Presentation {
public:
    FogSettings fog;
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
