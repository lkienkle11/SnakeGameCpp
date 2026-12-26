#include "Core/DataMigrator.hpp"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>

namespace snake {

namespace {

namespace fs = std::filesystem;

bool writeJsonAtomic(const std::string& path, const nlohmann::json& j) {
    std::string tmp = path + ".migrate.tmp";
    {
        std::ofstream out(tmp);
        if (!out.is_open()) return false;
        out << j.dump(2) << std::endl;
        if (!out.good()) return false;
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) {
        fs::remove(path, ec);
        ec.clear();
        fs::rename(tmp, path, ec);
        if (ec) {
            fs::remove(tmp, ec);
            return false;
        }
    }
    return true;
}

void backupIfMissing(const std::string& path) {
    std::error_code ec;
    std::string bak = path + ".bak";
    if (fs::exists(path, ec) && !fs::exists(bak, ec)) {
        fs::copy_file(path, bak, fs::copy_options::overwrite_existing, ec);
    }
}

} // namespace

MigrationSummary DataMigrator::migrateAll(const std::string& dataDir) {
    MigrationSummary sum;
    std::error_code ec;
    if (dataDir.empty() || !fs::exists(dataDir, ec)) {
        return sum;
    }

    // 1. Migrate setting.json (preserve all user preferences, add new defaults if absent)
    std::string settingPath = dataDir + "/setting.json";
    if (fs::exists(settingPath, ec)) {
        try {
            nlohmann::json j;
            {
                std::ifstream in(settingPath);
                if (in.is_open()) in >> j;
            }
            if (j.is_object()) {
                int oldSchema = j.value("schemaVersion", 1);
                sum.previousSchemaVersion = oldSchema;
                if (oldSchema < kCurrentSchemaVersion) {
                    backupIfMissing(settingPath);
                    if (!j.contains("language") || !j["language"].is_string()) {
                        j["language"] = "vi";
                    }
                    if (!j.contains("controls") || !j["controls"].is_object()) {
                        j["controls"] = nlohmann::json::object();
                    }
                    auto& ctrl = j["controls"];
                    if (!ctrl.contains("pause") || !ctrl["pause"].is_object()) {
                        std::set<int> usedCodes;
                        for (const char* k : {"left", "right", "up", "down"}) {
                            if (ctrl.contains(k) && ctrl[k].is_object() &&
                                ctrl[k].contains("keyCode") && ctrl[k]["keyCode"].is_number_integer()) {
                                usedCodes.insert(ctrl[k]["keyCode"].get<int>());
                            }
                        }
                        struct Cand { int code; const char* label; };
                        const Cand cands[] = {
                            {15, "P"}, {36, "Esc"}, {57, "Space"}, {93, "F9"}, {94, "F10"}
                        };
                        int pickedCode = 15;
                        std::string pickedLabel = "P";
                        for (const auto& c : cands) {
                            if (usedCodes.find(c.code) == usedCodes.end()) {
                                pickedCode = c.code;
                                pickedLabel = c.label;
                                break;
                            }
                        }
                        ctrl["pause"] = {{"keyCode", pickedCode}, {"label", pickedLabel}};
                    }
                    if (!j.contains("system") || !j["system"].is_object()) {
                        j["system"] = nlohmann::json::object();
                    }
                    if (!j["system"].contains("restoreSinglePlayer") ||
                        !j["system"]["restoreSinglePlayer"].is_boolean()) {
                        j["system"]["restoreSinglePlayer"] = true;
                    }
                    j["schemaVersion"] = kCurrentSchemaVersion;
                    if (writeJsonAtomic(settingPath, j)) {
                        sum.migratedSettings = true;
                    }
                }
            }
        } catch (...) {
        }
    }

    // 2. Migrate scores_1p.json (preserve all historical high scores & normalize missing fields)
    std::string scoresPath = dataDir + "/scores_1p.json";
    if (fs::exists(scoresPath, ec)) {
        try {
            nlohmann::json arr;
            {
                std::ifstream in(scoresPath);
                if (in.is_open()) in >> arr;
            }
            if (arr.is_array()) {
                bool changed = false;
                for (auto& item : arr) {
                    if (!item.is_object()) continue;
                    if (!item.contains("timestamp") || !item["timestamp"].is_string()) {
                        item["timestamp"] = "";
                        changed = true;
                    }
                    if (!item.contains("won") || !item["won"].is_boolean()) {
                        item["won"] = false;
                        changed = true;
                    }
                }
                if (changed) {
                    backupIfMissing(scoresPath);
                    if (writeJsonAtomic(scoresPath, arr)) {
                        sum.migratedScores1P = true;
                    }
                }
            }
        } catch (...) {
        }
    }

    // 3. Migrate online_history.json (preserve all 2P match records)
    std::string onlinePath = dataDir + "/online_history.json";
    if (fs::exists(onlinePath, ec)) {
        try {
            nlohmann::json arr;
            {
                std::ifstream in(onlinePath);
                if (in.is_open()) in >> arr;
            }
            if (arr.is_array()) {
                bool changed = false;
                for (auto& item : arr) {
                    if (!item.is_object()) continue;
                    if (!item.contains("modeSummary") || !item["modeSummary"].is_string()) {
                        item["modeSummary"] = "Untimed";
                        changed = true;
                    }
                    if (!item.contains("winnerName") || !item["winnerName"].is_string()) {
                        item["winnerName"] = "";
                        changed = true;
                    }
                }
                if (changed) {
                    backupIfMissing(onlinePath);
                    if (writeJsonAtomic(onlinePath, arr)) {
                        sum.migratedOnlineHistory = true;
                    }
                }
            }
        } catch (...) {
        }
    }

    // 4. Migrate session_1p.json (add new v2.0+ config defaults while preserving saved game)
    std::string sess1pPath = dataDir + "/session_1p.json";
    if (fs::exists(sess1pPath, ec)) {
        try {
            nlohmann::json j;
            {
                std::ifstream in(sess1pPath);
                if (in.is_open()) in >> j;
            }
            if (j.is_object() && j.contains("engineData") && j["engineData"].is_object()) {
                auto& ed = j["engineData"];
                if (ed.contains("config") && ed["config"].is_object()) {
                    auto& cfg = ed["config"];
                    bool changed = false;
                    if (!cfg.contains("startDelaySec")) { cfg["startDelaySec"] = 0; changed = true; }
                    if (!cfg.contains("pauseConfirmWaitSec")) { cfg["pauseConfirmWaitSec"] = 0; changed = true; }
                    if (!cfg.contains("reconnectWaitSec")) { cfg["reconnectWaitSec"] = 0; changed = true; }
                    if (changed && writeJsonAtomic(sess1pPath, j)) {
                        sum.migratedSession1P = true;
                    }
                }
            }
        } catch (...) {
        }
    }

    return sum;
}

} // namespace snake
