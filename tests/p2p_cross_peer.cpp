#include "Core/SnakeEngine.hpp"
#include "Network/P2PManager.hpp"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

using namespace snake;

int main(int argc, char** argv) {
#ifdef _WIN32
    int wargc = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    std::vector<std::string> utf8Args;
    std::vector<char*> utf8Ptrs;
    if (wargv && wargc > 0) {
        for (int i = 0; i < wargc; ++i) {
            int len = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s(len > 0 ? len - 1 : 0, '\0');
            if (len > 1) WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, s.data(), len, nullptr, nullptr);
            utf8Args.push_back(std::move(s));
        }
        LocalFree(wargv);
        for (auto& s : utf8Args) utf8Ptrs.push_back(s.data());
        argc = wargc;
        argv = utf8Ptrs.data();
    }
#endif
    if (argc < 4) {
        std::cerr << "Usage: p2p_cross_peer <host|guest> <name> <discPort> [code] [hostIp]\n";
        return 2;
    }
    std::string mode = argv[1];
    std::string name = argv[2];
    uint16_t discPort = static_cast<uint16_t>(std::atoi(argv[3]));

    P2PManager p2p;
    if (mode == "host") {
        if (!p2p.createRoom(name, discPort)) {
            std::cerr << "HOST_ERR: " << p2p.snapshot().errorMessage << "\n";
            return 1;
        }
        auto s0 = p2p.snapshot();
        std::cout << "ROOM_CODE=" << s0.roomCode << " PLATFORM=" << s0.myPlatform << std::endl;

        // Wait up to 15s for guest to join
        for (int i = 0; i < 300; ++i) {
            auto s = p2p.snapshot();
            if (s.status == P2PStatus::InLobby) {
                std::cout << "HOST_JOINED_BY=" << s.opponentName << " OPP_PLATFORM=" << s.opponentPlatform << std::endl;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        if (p2p.snapshot().status != P2PStatus::InLobby) {
            std::cerr << "HOST_TIMEOUT_WAIT_GUEST\n";
            return 1;
        }

        MatchConfig cfg;
        cfg.timeMode = TimeMode::Timed;
        cfg.timeSource = TimeSource::Custom;
        cfg.customMinutes = 1;
        cfg.customSeconds = 0;
        cfg.snakeLevel = Difficulty::Medium;
        cfg.mapSize = MapSize::Small;
        cfg.mapLevel = Difficulty::Medium;
        cfg.seed = 424242;
        p2p.updateLobbyConfig(cfg);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        p2p.startMatch(cfg);

        SnakeEngine eng;
        eng.init(cfg);
        for (int step = 0; step < 12; ++step) {
            eng.update(0.12f);
            std::vector<Vec2i> body(eng.snake().begin(), eng.snake().end());
            p2p.publishLocalGameState(body, eng.food(), eng.hasFood(), eng.score(),
                                      eng.remainingSeconds(), eng.outcome(), eng.currentDirection());
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
        }

        // Wait for guest state
        for (int i = 0; i < 40; ++i) {
            auto s = p2p.snapshot();
            if (s.remoteState.valid) {
                std::cout << "HOST_GOT_REMOTE_STATE=1 BODY_LEN=" << s.remoteState.body.size()
                          << " PING_MS=" << s.myPingMs << std::endl;
                return 0;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        std::cerr << "HOST_NO_REMOTE_STATE\n";
        return 1;
    } else if (mode == "guest") {
        std::string code = (argc >= 5) ? argv[4] : "";
        std::string hostIp = (argc >= 6) ? argv[5] : "";
        if (!p2p.joinRoom(name, code, discPort, hostIp)) {
            std::cerr << "GUEST_INIT_ERR: " << p2p.snapshot().errorMessage << "\n";
            return 1;
        }
        for (int i = 0; i < 160; ++i) {
            auto s = p2p.snapshot();
            if (s.status == P2PStatus::InLobby) {
                std::cout << "GUEST_CONNECTED_TO=" << s.opponentName
                          << " OPP_PLATFORM=" << s.opponentPlatform
                          << " MY_PLATFORM=" << s.myPlatform << std::endl;
                break;
            }
            if (s.status == P2PStatus::Error) {
                std::cerr << "GUEST_ERR: " << s.errorMessage << "\n";
                return 1;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        if (p2p.snapshot().status != P2PStatus::InLobby) {
            std::cerr << "GUEST_TIMEOUT\n";
            return 1;
        }
        for (int i = 0; i < 100; ++i) {
            auto s = p2p.snapshot();
            if (s.matchStarted) {
                std::cout << "GUEST_MATCH_STARTED=1 SEED=" << s.lobbyConfig.seed << std::endl;
                SnakeEngine eng;
                eng.init(s.lobbyConfig);
                for (int k = 0; k < 10; ++k) {
                    eng.update(0.12f);
                    std::vector<Vec2i> body(eng.snake().begin(), eng.snake().end());
                    p2p.publishLocalGameState(body, eng.food(), eng.hasFood(), eng.score(),
                                              eng.remainingSeconds(), eng.outcome(), eng.currentDirection());
                    std::this_thread::sleep_for(std::chrono::milliseconds(60));
                }
                for (int w = 0; w < 40; ++w) {
                    auto s2 = p2p.snapshot();
                    if (s2.remoteState.valid) {
                        std::cout << "GUEST_GOT_REMOTE_STATE=1 BODY_LEN=" << s2.remoteState.body.size()
                                  << " PING_MS=" << s2.myPingMs << std::endl;
                        return 0;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
                std::cerr << "GUEST_NO_REMOTE_STATE\n";
                return 1;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        std::cerr << "GUEST_NO_START\n";
        return 1;
    }
    return 2;
}
