#include "UI/App.hpp"
#include <cstdlib>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <filesystem>
#elif defined(__linux__)
#include <unistd.h>
#include <filesystem>
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    snake::ui::AppOptions opts;
    if (argc > 0 && argv[0]) {
        opts.executablePath = argv[0];
    }
    bool hasDataFlag = false;
    bool hasAssetsFlag = false;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--test-bridge" && i + 1 < argc) {
            opts.testBridgePort = std::atoi(argv[++i]);
        } else if (arg == "--headless") {
            opts.headless = true;
        } else if (arg == "--data-dir" && i + 1 < argc) {
            opts.dataDir = argv[++i];
            hasDataFlag = true;
        } else if (arg == "--assets-dir" && i + 1 < argc) {
            opts.assetsDir = argv[++i];
            hasAssetsFlag = true;
        } else if (arg == "--discovery-port" && i + 1 < argc) {
            opts.discoveryPort = static_cast<uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--update-url" && i + 1 < argc) {
            opts.updateUrl = argv[++i];
        }
    }

#ifdef __APPLE__
    {
        uint32_t sz = 0;
        _NSGetExecutablePath(nullptr, &sz);
        std::string exeBuf(sz, '\0');
        if (_NSGetExecutablePath(exeBuf.data(), &sz) == 0) {
            namespace fs = std::filesystem;
            std::error_code ec;
            fs::path exePath = fs::weakly_canonical(fs::path(exeBuf.c_str()), ec);
            if (!ec) {
                opts.executablePath = exePath.string();
                fs::path bundleAssets = exePath.parent_path() / ".." / "Resources" / "assets";
                if (fs::exists(bundleAssets, ec)) {
                    if (!hasAssetsFlag) {
                        opts.assetsDir = fs::weakly_canonical(bundleAssets, ec).string();
                    }
                    if (!hasDataFlag) {
                        const char* home = std::getenv("HOME");
                        if (home && *home) {
                            fs::path appSupport = fs::path(home) / "Library" / "Application Support" / "SnakeArena";
                            fs::create_directories(appSupport, ec);
                            opts.dataDir = appSupport.string();
                        }
                    }
                }
            }
        }
    }
#endif

    snake::ui::App app(opts);
    return app.run();
}
