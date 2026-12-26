#include "Core/SessionStore.hpp"
#include <filesystem>
#include <fstream>

namespace snake {

nlohmann::json matchConfigToJson(const MatchConfig& c) {
    return {
        {"timeMode", static_cast<int>(c.timeMode)},
        {"timeSource", static_cast<int>(c.timeSource)},
        {"customMinutes", c.customMinutes},
        {"customSeconds", c.customSeconds},
        {"foodMode", static_cast<int>(c.foodMode)},
        {"snakeLevel", static_cast<int>(c.snakeLevel)},
        {"mapSize", static_cast<int>(c.mapSize)},
        {"mapLevel", static_cast<int>(c.mapLevel)},
        {"seed", c.seed},
        {"startDelaySec", c.startDelaySec},
        {"pauseConfirmWaitSec", c.pauseConfirmWaitSec},
        {"reconnectWaitSec", c.reconnectWaitSec},
    };
}

MatchConfig jsonToMatchConfig(const nlohmann::json& j) {
    MatchConfig c;
    if (!j.is_object()) return c;
    c.timeMode = static_cast<TimeMode>(j.value("timeMode", 0));
    c.timeSource = static_cast<TimeSource>(j.value("timeSource", 0));
    c.customMinutes = j.value("customMinutes", 2);
    c.customSeconds = j.value("customSeconds", 0);
    c.foodMode = static_cast<FoodMode>(j.value("foodMode", 0));
    c.snakeLevel = static_cast<Difficulty>(j.value("snakeLevel", 1));
    c.mapSize = static_cast<MapSize>(j.value("mapSize", 1));
    c.mapLevel = static_cast<Difficulty>(j.value("mapLevel", 0));
    c.seed = j.value("seed", 0u);
    c.startDelaySec = j.value("startDelaySec", 0);
    c.pauseConfirmWaitSec = j.value("pauseConfirmWaitSec", 0);
    c.reconnectWaitSec = j.value("reconnectWaitSec", 0);
    return c;
}

nlohmann::json snakeSnapshotToJson(const SnakeSnapshotData& s) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& pt : s.snake) {
        arr.push_back({pt.x, pt.y});
    }
    return {
        {"config", matchConfigToJson(s.config)},
        {"snake", arr},
        {"currentDir", static_cast<int>(s.currentDir)},
        {"fx", s.food.x},
        {"fy", s.food.y},
        {"hasFood", s.hasFood},
        {"score", s.score},
        {"stepAccum", s.stepAccumulator},
        {"rem", s.remainingSeconds},
        {"totalDur", s.totalDurationSeconds},
        {"outcome", static_cast<int>(s.outcome)},
    };
}

bool jsonToSnakeSnapshot(const nlohmann::json& j, SnakeSnapshotData& out) {
    if (!j.is_object()) return false;
    if (!j.contains("snake") || !j["snake"].is_array() || j["snake"].empty()) return false;
    out = SnakeSnapshotData{};
    if (j.contains("config")) {
        out.config = jsonToMatchConfig(j["config"]);
    }
    for (const auto& pt : j["snake"]) {
        if (pt.is_array() && pt.size() == 2) {
            out.snake.push_back({pt[0].get<int>(), pt[1].get<int>()});
        }
    }
    if (out.snake.empty()) return false;
    out.currentDir = static_cast<Direction>(j.value("currentDir", 3));
    out.food = {j.value("fx", 0), j.value("fy", 0)};
    out.hasFood = j.value("hasFood", true);
    out.score = j.value("score", 0);
    out.stepAccumulator = j.value("stepAccum", 0.0f);
    out.remainingSeconds = j.value("rem", 0.0f);
    out.totalDurationSeconds = j.value("totalDur", 0.0f);
    out.outcome = static_cast<GameOutcome>(j.value("outcome", 0));
    return true;
}

bool SessionStore::save1P(const std::string& path, const SingleSessionRecord& rec) {
    nlohmann::json j = {
        {"savedAtIso", rec.savedAtIso},
        {"startedAtIso", rec.startedAtIso},
        {"paused", rec.paused},
        {"delayRemaining", rec.delayRemaining},
        {"engineData", snakeSnapshotToJson(rec.engineData)},
    };
    std::string tmpPath = path + ".tmp";
    {
        std::ofstream out(tmpPath);
        if (!out.is_open()) return false;
        out << j.dump(2) << std::endl;
        if (!out.good()) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmpPath, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(tmpPath, path, ec);
        if (ec) return false;
    }
    return true;
}

bool SessionStore::load1P(const std::string& path, SingleSessionRecord& out) {
    std::ifstream in(path);
    if (!in.is_open()) return false;
    try {
        nlohmann::json j;
        in >> j;
        out = SingleSessionRecord{};
        out.savedAtIso = j.value("savedAtIso", "");
        out.startedAtIso = j.value("startedAtIso", "");
        out.paused = j.value("paused", false);
        out.delayRemaining = j.value("delayRemaining", 0.0f);
        if (!j.contains("engineData") || !jsonToSnakeSnapshot(j["engineData"], out.engineData)) {
            return false;
        }
        if (out.engineData.outcome != GameOutcome::Playing) return false;
        return true;
    } catch (...) {
        return false;
    }
}

void SessionStore::clear1P(const std::string& path) {
    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::filesystem::remove(path + ".tmp", ec);
}

bool SessionStore::save2P(const std::string& path, const MultiReconnectRecord& rec) {
    nlohmann::json j = {
        {"role", rec.role},
        {"roomCode", rec.roomCode},
        {"roomUid", rec.roomUid},
        {"myName", rec.myName},
        {"opponentName", rec.opponentName},
        {"peerIp", rec.peerIp},
        {"discoveryPort", rec.discoveryPort},
        {"peerGamePort", rec.peerGamePort},
        {"savedAtEpochMs", rec.savedAtEpochMs},
        {"reconnectWaitSec", rec.reconnectWaitSec},
        {"config", matchConfigToJson(rec.config)},
        {"myEngine", snakeSnapshotToJson(rec.myEngine)},
        {"oppEngine", snakeSnapshotToJson(rec.oppEngine)},
    };
    std::string tmpPath = path + ".tmp";
    {
        std::ofstream out(tmpPath);
        if (!out.is_open()) return false;
        out << j.dump(2) << std::endl;
        if (!out.good()) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmpPath, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(tmpPath, path, ec);
        if (ec) return false;
    }
    return true;
}

bool SessionStore::load2P(const std::string& path, MultiReconnectRecord& out) {
    std::ifstream in(path);
    if (!in.is_open()) return false;
    try {
        nlohmann::json j;
        in >> j;
        out = MultiReconnectRecord{};
        out.role = j.value("role", 0);
        out.roomCode = j.value("roomCode", "");
        out.roomUid = j.value("roomUid", "");
        out.myName = j.value("myName", "");
        out.opponentName = j.value("opponentName", "");
        out.peerIp = j.value("peerIp", "");
        out.discoveryPort = j.value("discoveryPort", static_cast<uint16_t>(0));
        out.peerGamePort = j.value("peerGamePort", static_cast<uint16_t>(0));
        out.savedAtEpochMs = j.value("savedAtEpochMs", int64_t(0));
        out.reconnectWaitSec = j.value("reconnectWaitSec", 0);
        if (j.contains("config")) out.config = jsonToMatchConfig(j["config"]);
        if (!j.contains("myEngine") || !jsonToSnakeSnapshot(j["myEngine"], out.myEngine)) return false;
        if (!j.contains("oppEngine") || !jsonToSnakeSnapshot(j["oppEngine"], out.oppEngine)) return false;
        return !out.roomUid.empty() && !out.roomCode.empty();
    } catch (...) {
        return false;
    }
}

void SessionStore::clear2P(const std::string& path) {
    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::filesystem::remove(path + ".tmp", ec);
}

} // namespace snake
