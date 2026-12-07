#include "WindowsApp.h"

int main() {
    WindowsApp app;
    if (!app.init("L-System Tree", 1600, 900)) return 1;
    app.run();
    app.shutdown();
    return 0;
}
