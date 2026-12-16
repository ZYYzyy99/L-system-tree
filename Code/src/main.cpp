#include "WindowsApp.h"
#include <cstdio>
#include <cstdlib>
#include <string>

int main(int argc, char** argv) {
    std::string mode;          // 空 = 交互运行；否则为某个 capture 模式
    std::string dir;
    float wind = -1.0f;        // --wind <m/s>：固定风相位下的风对比（<0 保留默认轻风）
    bool  decor = true;        // --no-decor：关掉环境点缀，便于 A/B 对比

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--capture-demo" || arg == "--capture-review" || arg == "--capture-sakura" ||
            arg == "--capture-decor" || arg == "--capture-lighting" || arg == "--capture-daynight" ||
            arg == "--capture-godrays" || arg == "--capture-leafpile" || arg == "--capture-rain" ||
            arg == "--capture-forest") {
            if (i + 1 >= argc) { std::fprintf(stderr, "[Args] %s needs an output directory\n", arg.c_str()); return 2; }
            mode = arg;
            dir = argv[++i];
        } else if (arg == "--wind" && i + 1 < argc) {
            wind = (float)std::atof(argv[++i]);
        } else if (arg == "--no-decor") {
            decor = false;
        } else {
            std::fprintf(stderr,
                "usage: LSystemTree [--capture-demo|--capture-review|--capture-sakura|--capture-decor|"
                "--capture-lighting|--capture-daynight|--capture-godrays|--capture-leafpile|--capture-rain|"
                "--capture-forest <dir>] "
                "[--wind <m/s>] [--no-decor]\n");
            return 2;
        }
    }

    WindowsApp app;
    if (!app.init("L-System 三维分形树", 1600, 900, mode.empty())) return 1;
    if (wind >= 0.0f) app.setWindSpeed(wind);
    else if (!mode.empty() && mode != "--capture-leafpile") app.setWindSpeed(0.0f);
    app.setDecorEnabled(decor);

    if (!mode.empty()) {
        const bool ok = mode == "--capture-demo" ? app.captureDemo(dir)
                      : mode == "--capture-review" ? app.captureReview(dir)
                      : mode == "--capture-sakura" ? app.captureSakura(dir)
                      : mode == "--capture-lighting" ? app.captureLighting(dir)
                      : mode == "--capture-daynight" ? app.captureDayNight(dir)
                      : mode == "--capture-godrays" ? app.captureGodRays(dir)
                      : mode == "--capture-leafpile" ? app.captureLeafPile(dir)
                      : mode == "--capture-rain" ? app.captureRain(dir)
                      : mode == "--capture-forest" ? app.captureForest(dir)
                                                   : app.captureDecor(dir);
        app.shutdown();
        return ok ? 0 : 1;
    }

    app.run();
    app.shutdown();
    return 0;
}
