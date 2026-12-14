#include "Presentation.h"
#include <cmath>
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Failed: %s\n", #x); return 1; } } while (0)

int main() {
    Presentation demo;
    Camera camera;
    SeasonCycle season;
    season.speed = 0;
    demo.setHome(camera);
    demo.toggle();
    demo.update(0, camera, season);
    Camera start = camera;
    for (int i = 0; i < 2400; ++i) {
        demo.update(1.f / 60, camera, season);
        CHECK(camera.distance >= 3 && camera.distance <= 120);
        CHECK(camera.position().y > 0);
        if (i % 600 == 299) CHECK(season.indexA() == i / 600);
    }
    CHECK(glm::length(camera.position() - start.position()) < 0.01f);
    demo.update(7, camera, season);
    CHECK(camera.distance < start.distance);
    demo.toggle();
    auto eye = camera.position();
    auto phase = season.phase();
    demo.update(3, camera, season);
    CHECK(camera.position() == eye && phase == season.phase());
    demo.toggle();
    demo.update(1, camera, season);
    CHECK(camera.position() != eye);
    demo.cancel();
    camera.distance = 5;
    demo.update(2, camera, season);
    CHECK(camera.distance == 5);
    season.setPhase(1);
    float summer = demo.fog.strength(season, 0, 0);
    season.setPhase(3);
    CHECK(demo.fog.strength(season, 0, 0) > summer);
    CHECK(demo.fog.strength(season, 1, 0) > demo.fog.strength(season, 0, 0));
    CHECK(demo.fog.strength(season, 1, 2) != demo.fog.strength(season, 1, 0));
    demo.fog.enabled = false;
    CHECK(demo.fog.strength(season, 1, 2) == 0);
}
