#include "WindowsApp.h"

int main(int argc, char** argv) {
    const bool capture = argc == 3 && std::string(argv[1]) == "--capture-review";
    WindowsApp app;
    if (!app.init("L-System Tree", 1600, 900, !capture)) return 1;
    if (capture) {
        const bool ok = app.captureReview(argv[2]);
        app.shutdown(); return ok ? 0 : 1;
    }
    app.run();
    app.shutdown();
    return 0;
}
