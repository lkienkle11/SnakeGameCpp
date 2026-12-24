#include "Core/Leaderboard.hpp"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
#include <sstream>

namespace snake {

std::string Leaderboard::currentIsoTimestamp() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &t);
#else
    localtime_r(&t, &tmBuf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

std::vector<ScoreEntry1P> Leaderboard::load1P(const std::string& path) {
    std::vector<ScoreEntry1P> list;
    std::ifstream in(path);
    if (!in.is_open()) return list;
    try {
        nlohmann::json j;
        in >> j;
        if (!j.is_array()) return list;
        for (const auto& item : j) {
            ScoreEntry1P e;
            if (item.contains("playerName") && item["playerName"].is_string())
                e.playerName = item["playerName"].get<std::string>();
            if (item.contains("score") && item["score"].is_number_integer())
                e.score = item["score"].get<int>();
            if (item.contains("timestamp") && item["timestamp"].is_string())
                e.timestamp = item["timestamp"].get<std::string>();
            if (item.contains("won") && item["won"].is_boolean())
                e.won = item["won"].get<bool>();
            list.push_back(std::move(e));
        }
    } catch (...) {
    }
    return list;
}

RankedResult1P Leaderboard::recordAndRank1P(const std::string& path,
                                            const std::string& playerName,
                                            int score,
                                            bool won) {
    auto all = load1P(path);
    std::stable_sort(all.begin(), all.end(), [](const ScoreEntry1P& a, const ScoreEntry1P& b) {
        return a.score > b.score;
    });

    // Do not persist 0-point runs in 1P mode
    if (score <= 0) {
        RankedResult1P res;
        res.playerRank = 0; // unranked
        res.playerScore = score;
        res.inTop5 = false;
        size_t topCount = std::min<size_t>(5, all.size());
        res.top5.assign(all.begin(), all.begin() + topCount);
        return res;
    }

    ScoreEntry1P current{playerName, score, currentIsoTimestamp(), won};
    all.push_back(current);

    // Stable sort descending by score; newer entries win ties or keep relative order
    std::stable_sort(all.begin(), all.end(), [](const ScoreEntry1P& a, const ScoreEntry1P& b) {
        return a.score > b.score;
    });

    // Find current entry's 1-indexed rank (match exact timestamp+score+name)
    int rank = 1;
    for (size_t i = 0; i < all.size(); ++i) {
        if (all[i].score == current.score &&
            all[i].playerName == current.playerName &&
            all[i].timestamp == current.timestamp) {
            rank = static_cast<int>(i + 1);
            break;
        }
    }

    // Persist sorted list (keep up to 200 entries)
    if (all.size() > 200) all.resize(200);
    nlohmann::json outArr = nlohmann::json::array();
    for (const auto& e : all) {
        outArr.push_back({
            {"playerName", e.playerName},
            {"score", e.score},
            {"timestamp", e.timestamp},
            {"won", e.won},
        });
    }
    std::ofstream out(path);
    if (out.is_open()) {
        out << outArr.dump(2) << std::endl;
    }

    RankedResult1P res;
    res.playerRank = rank;
    res.playerScore = score;
    res.inTop5 = (rank <= 5);
    size_t topCount = std::min<size_t>(5, all.size());
    res.top5.assign(all.begin(), all.begin() + topCount);
    return res;
}

std::vector<OnlineMatchRecord> Leaderboard::loadOnlineHistory(const std::string& path) {
    std::vector<OnlineMatchRecord> list;
    std::ifstream in(path);
    if (!in.is_open()) return list;
    try {
        nlohmann::json j;
        in >> j;
        if (!j.is_array()) return list;
        for (const auto& item : j) {
            OnlineMatchRecord r;
            r.timestamp = item.value("timestamp", "");
            r.myName = item.value("myName", "");
            r.opponentName = item.value("opponentName", "");
            r.myScore = item.value("myScore", 0);
            r.opponentScore = item.value("opponentScore", 0);
            r.winnerName = item.value("winnerName", "");
            r.modeSummary = item.value("modeSummary", "");
            list.push_back(std::move(r));
        }
    } catch (...) {
    }
    return list;
}

bool Leaderboard::appendOnlineMatch(const std::string& path, const OnlineMatchRecord& record) {
    auto list = loadOnlineHistory(path);
    OnlineMatchRecord copy = record;
    if (copy.timestamp.empty()) copy.timestamp = currentIsoTimestamp();
    list.push_back(std::move(copy));

    nlohmann::json outArr = nlohmann::json::array();
    for (const auto& r : list) {
        outArr.push_back({
            {"timestamp", r.timestamp},
            {"myName", r.myName},
            {"opponentName", r.opponentName},
            {"myScore", r.myScore},
            {"opponentScore", r.opponentScore},
            {"winnerName", r.winnerName},
            {"modeSummary", r.modeSummary},
        });
    }
    std::ofstream out(path);
    if (!out.is_open()) return false;
    out << outArr.dump(2) << std::endl;
    return out.good();
}

} // namespace snake
