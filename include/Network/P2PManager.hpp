#pragma once

#include "Core/Types.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace snake {

enum class P2PRole : uint8_t { None = 0, Host = 1, Guest = 2 };

enum class P2PStatus : uint8_t {
    Idle = 0,
    Hosting = 1,
    Searching = 2,
    InLobby = 3,
    InMatch = 4,
    Error = 5
};

struct RemoteGameState {
    bool valid = false;
    std::vector<Vec2i> body;
    Vec2i food{};
    bool hasFood = true;
    int score = 0;
    float remainingSeconds = 0.0f;
    GameOutcome outcome = GameOutcome::Playing;
    Direction dir = Direction::Right;
    int pingMs = 0;
};

struct P2PSnapshot {
    P2PRole role = P2PRole::None;
    P2PStatus status = P2PStatus::Idle;
    std::string roomCode;
    std::string localIpSummary;
    std::string myName;
    std::string myPlatform;
    std::string opponentName;
    std::string opponentPlatform;
    bool opponentConnected = false;
    int myPingMs = 0;
    int opponentPingMs = 0;
    int searchElapsedMs = 0;
    int searchTimeoutMs = 10000;
    std::string errorMessage;
    MatchConfig lobbyConfig{};
    bool matchStarted = false;
    bool returnToLobbyRequested = false;
    bool peerLeft = false;
    RemoteGameState remoteState{};
};

class P2PManager {
public:
    static constexpr int kProtocolVersion = 2;
    static constexpr unsigned short kDiscoveryPortBase = 54000;
    static constexpr int kDiscoveryPortRange = 6;
    static constexpr int kMaxAllowedPingMs = 600;
    static constexpr int kDefaultSearchTimeoutMs = 10000;

    static std::string currentPlatformName();
    static std::vector<std::string> getLocalIPv4Addresses();
    static std::vector<std::string> getDirectedBroadcastAddresses();

    // Compact MTU-safe snake body serialization helpers (shared & unit-tested)
    static std::string encodeCompactSteps(const std::vector<Vec2i>& body);
    static std::vector<Vec2i> decodeCompactSteps(int hx, int hy, const std::string& steps);

    P2PManager();
    ~P2PManager();

    // Host creates a room with a random 6-digit code
    bool createRoom(const std::string& myName, uint16_t preferredDiscoveryPort = 0);

    // Guest joins a room by 6-digit code on LAN/WiFi, or optional direct Host IP
    bool joinRoom(const std::string& myName,
                  const std::string& roomCode,
                  uint16_t targetDiscoveryPort = 0,
                  const std::string& optionalHostIp = "",
                  int searchTimeoutMs = kDefaultSearchTimeoutMs);

    void leaveRoom();

    // Host updates lobby config; synced to guest
    void updateLobbyConfig(const MatchConfig& cfg);

    // Host starts match (generates shared seed if 0)
    void startMatch(const MatchConfig& cfg);

    // Update local player's in-game state to broadcast to opponent
    void publishLocalGameState(const std::vector<Vec2i>& body,
                               Vec2i food,
                               bool hasFood,
                               int score,
                               float remainingSeconds,
                               GameOutcome outcome,
                               Direction dir);

    // Request returning both players to lobby after match ends
    void requestReturnToLobby();

    // Acknowledge one-shot flags
    void consumeMatchStartedFlag();
    void consumeReturnToLobbyFlag();
    void consumePeerLeftFlag();

    // Optional latency simulation for deterministic testing (>600ms lag test)
    void setSimulatedExtraLatencyMs(int ms);

    // Thread-safe snapshot for UI thread
    P2PSnapshot snapshot() const;

    unsigned short hostDiscoveryPort() const;
    unsigned short localGamePort() const;

private:
    void startWorker();
    void stopWorker();
    void workerLoop();

    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace snake
