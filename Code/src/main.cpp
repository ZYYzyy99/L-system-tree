#include "WindowsApp.h"
#include <cstdlib>
#include <string>

int main(int argc, char** argv) {
    const bool sakura = argc == 3 && std::string(argv[1]) == "--capture-sakura";
    bool capture = false;
    std::string dir;
    float wind = 0.0f;   // 风对比：--wind <m/s>（仅 capture 模式使用，固定风时间可复现）
    if (sakura || (argc == 3 && std::string(argv[1]) == "--capture-review")) {
        capture = true; dir = argv[2];
    } else if (argc == 5 && std::string(argv[1]) == "--capture-review" &&
               std::string(argv[3]) == "--wind") {
        capture = true; dir = argv[2]; wind = std::atof(argv[4]);
    }
    WindowsApp app;
    if (!app.init("L-System Tree", 1600, 900, !capture)) return 1;
    if (capture) {
        app.setWindSpeed(wind);
        const bool ok = sakura ? app.captureSakura(dir) : app.captureReview(dir);
        app.shutdown(); return ok ? 0 : 1;
    }
    app.run();
    app.shutdown();
    return 0;
}
