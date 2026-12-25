#include "UI/App.hpp"
#include <cstdlib>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    snake::ui::AppOptions opts;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--test-bridge" && i + 1 < argc) {
            opts.testBridgePort = std::atoi(argv[++i]);
        } else if (arg == "--headless") {
            opts.headless = true;
        } else if (arg == "--data-dir" && i + 1 < argc) {
            opts.dataDir = argv[++i];
        } else if (arg == "--assets-dir" && i + 1 < argc) {
            opts.assetsDir = argv[++i];
        } else if (arg == "--discovery-port" && i + 1 < argc) {
            opts.discoveryPort = static_cast<uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--update-url" && i + 1 < argc) {
            opts.updateUrl = argv[++i];
        }
    }
    snake::ui::App app(opts);
    return app.run();
}
