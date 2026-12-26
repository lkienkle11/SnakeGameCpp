#pragma once

#include "Core/SnakeEngine.hpp"
#include "Core/Types.hpp"
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>

namespace snake {

struct SingleSessionRecord {
    std::string savedAtIso;
    std::string startedAtIso;
    bool paused = false;
    float delayRemaining = 0.0f;
    SnakeSnapshotData engineData;
};

struct MultiReconnectRecord {
    int role = 0; // 1 = Host, 2 = Guest
    std::string roomCode;
    std::string roomUid;
    std::string myName;
    std::string opponentName;
    std::string peerIp;
    uint16_t discoveryPort = 0;
    uint16_t peerGamePort = 0;
    int64_t savedAtEpochMs = 0;
    int reconnectWaitSec = 0;
    MatchConfig config{};
    SnakeSnapshotData myEngine;
    SnakeSnapshotData oppEngine;
};

nlohmann::json matchConfigToJson(const MatchConfig& c);
MatchConfig jsonToMatchConfig(const nlohmann::json& j);
nlohmann::json snakeSnapshotToJson(const SnakeSnapshotData& s);
bool jsonToSnakeSnapshot(const nlohmann::json& j, SnakeSnapshotData& out);

class SessionStore {
public:
    static bool save1P(const std::string& path, const SingleSessionRecord& rec);
    static bool load1P(const std::string& path, SingleSessionRecord& out);
    static void clear1P(const std::string& path);

    static bool save2P(const std::string& path, const MultiReconnectRecord& rec);
    static bool load2P(const std::string& path, MultiReconnectRecord& out);
    static void clear2P(const std::string& path);
};

} // namespace snake
