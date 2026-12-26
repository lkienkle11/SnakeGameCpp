#include "UI/App.hpp"
#include "Core/SingleInstance.hpp"
#include "Core/VersionInfo.hpp"
#include <cstdlib>
#include <filesystem>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    snake::ui::AppOptions opts;
    std::string resolvedExe = snake::resolveCurrentExecutablePath();
    if (!resolvedExe.empty()) {
        opts.executablePath = resolvedExe;
    } else if (argc > 0 && argv[0]) {
        opts.executablePath = argv[0];
    }
    bool hasDataFlag = false;
    bool hasAssetsFlag = false;
    bool enforceSingleInstanceFlag = false;
    std::string instanceKeyOverride;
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
        } else if (arg == "--enforce-single-instance") {
            enforceSingleInstanceFlag = true;
        } else if (arg == "--instance-key" && i + 1 < argc) {
            instanceKeyOverride = argv[++i];
        }
    }

#ifdef __APPLE__
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::path exePath = fs::path(opts.executablePath);
        if (!exePath.empty()) {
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
#endif

    // Enforce single running instance across Windows, macOS, and Linux
    // regardless of executable/bundle rename or working directory.
    // Only headless Playwright multi-peer test launches (--test-bridge without --enforce-single-instance) bypass.
    bool bypassSingleInstance = (opts.testBridgePort > 0) && !enforceSingleInstanceFlag;
    snake::SingleInstanceGuard singleGuard(instanceKeyOverride.empty()
                                               ? snake::SingleInstanceGuard::defaultKey()
                                               : instanceKeyOverride);
    if (!bypassSingleInstance) {
        if (!singleGuard.acquireOrActivateExisting()) {
            return 0;
        }
        opts.singleInstance = &singleGuard;
    }

    snake::ui::App app(opts);
    return app.run();
}
