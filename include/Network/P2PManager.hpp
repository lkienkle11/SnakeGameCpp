#pragma once

#include "Core/SessionStore.hpp"
#include "Core/SnakeEngine.hpp"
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
    Error = 5,
    SelectRoom = 6,
    WaitingReconnect = 7,
    MatchAborted = 8,
    Reconnecting = 9,
    ReconnectFailed = 10
};

enum class P2PPausePhase : uint8_t {
    None = 0,
    WaitingConfirm = 1,
    Paused = 2
};

enum class P2PDisconnectReason : uint8_t {
    None = 0,
    PeerLeftNoWait = 1,
    ReconnectTimeout = 2
};

struct DiscoveredRoom {
    std::string roomUid;
    std::string roomCode;
    std::string hostName;
    std::string hostPlatform;
    std::string hostIp;
    std::string appVersion;
    unsigned short hostGamePort = 0;
    int pingMs = 0;
    bool isFull = false;
    bool dupName = false;
    bool versionMismatch = false;
    MatchConfig config{};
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
    std::string roomUid;
    std::string localIpSummary;
    std::string myName;
    std::string myPlatform;
    std::string opponentName;
    std::string opponentPlatform;
    std::string peerIpStr;
    unsigned short peerGamePort = 0;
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

    // v2.1.0: version mismatch guard
    bool versionMismatchError = false;
    std::string mismatchOpponentVersion;
    std::string peerVersionMismatchNotice;

    // v2.0.0: room collision disambiguation
    std::vector<DiscoveredRoom> discoveredRooms;

    // v2.0.0: mutual pause state
    P2PPausePhase pausePhase = P2PPausePhase::None;
    bool pauseRequestedByMe = false;
    bool pauseRequestedByOpp = false;
    float pauseConfirmRemainingSec = 0.0f;
    bool myResumeReady = false;
    bool oppResumeReady = false;
    bool pauseJustResumed = false;

    // v2.0.0: disconnect & reconnect state
    P2PDisconnectReason disconnectReason = P2PDisconnectReason::None;
    float reconnectRemainingSec = 0.0f;
    bool reconnectedFlag = false;
    bool hasRestoredEngines = false;
    SnakeSnapshotData restoredMyEngine{};
    SnakeSnapshotData restoredOppEngine{};
};

class P2PManager {
public:
    static constexpr int kProtocolVersion = 3;
    static constexpr unsigned short kDiscoveryPortBase = 54000;
    static constexpr int kDiscoveryPortRange = 6;
    static constexpr int kMaxAllowedPingMs = 600;
    static constexpr int kDefaultSearchTimeoutMs = 10000;
    static constexpr int kMatchPeerTimeoutMs = 3200;
    static constexpr int kLobbyPeerTimeoutMs = 8000;

    static std::string currentPlatformName();
    static std::vector<std::string> getLocalIPv4Addresses();
    static std::vector<std::string> getDirectedBroadcastAddresses();

    // Compact MTU-safe snake body serialization helpers (shared & unit-tested)
    static std::string encodeCompactSteps(const std::vector<Vec2i>& body);
    static std::vector<Vec2i> decodeCompactSteps(int hx, int hy, const std::string& steps);

    P2PManager();
    ~P2PManager();

    // Host creates a room with a random 6-digit code (optional forcedRoomCode for deterministic collision tests)
    bool createRoom(const std::string& myName,
                    uint16_t preferredDiscoveryPort = 0,
                    const std::string& forcedRoomCode = "");

    // Guest joins a room by 6-digit code on LAN/WiFi, or optional direct Host IP
    bool joinRoom(const std::string& myName,
                  const std::string& roomCode,
                  uint16_t targetDiscoveryPort = 0,
                  const std::string& optionalHostIp = "",
                  int searchTimeoutMs = kDefaultSearchTimeoutMs);

    // When multiple hosts on the same LAN share the 6-digit roomCode, pick a specific roomUid
    bool selectDiscoveredRoom(const std::string& roomUid);

    void leaveRoom();
    void notifyAbruptExitDuringMatch();

    // Reconnect after abrupt exit/crash in 2P when reconnectWaitSec > 0
    bool attemptReconnect(const MultiReconnectRecord& rec, int probeTimeoutMs = 2200);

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
                               Direction dir,
                               float stepAccum = 0.0f);

    // 2P Mutual Pause controls
    void requestOrConfirmPause();
    void confirmResume();
    void consumePauseResumedFlag();

    // Request returning both players to lobby after match ends
    void requestReturnToLobby();

    // Acknowledge one-shot flags
    void consumeMatchStartedFlag();
    void consumeReturnToLobbyFlag();
    void consumePeerLeftFlag();
    void consumeReconnectedFlag();

    // Optional latency simulation & app version override for deterministic testing
    void setSimulatedExtraLatencyMs(int ms);
    void setAppVersionOverrideForTest(const std::string& ver);
    void consumeVersionMismatchNotice();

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
