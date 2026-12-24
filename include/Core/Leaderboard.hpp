#pragma once

#include <string>
#include <vector>

namespace snake {

struct ScoreEntry1P {
    std::string playerName;
    int score = 0;
    std::string timestamp;
    bool won = false;
};

struct RankedResult1P {
    std::vector<ScoreEntry1P> top5;
    int playerRank = 1; // 1-indexed
    int playerScore = 0;
    bool inTop5 = true;
};

struct OnlineMatchRecord {
    std::string timestamp;
    std::string myName;
    std::string opponentName;
    int myScore = 0;
    int opponentScore = 0;
    std::string winnerName; // empty if tie
    std::string modeSummary;
};

class Leaderboard {
public:
    static std::string currentIsoTimestamp();

    // 1P Scores
    static std::vector<ScoreEntry1P> load1P(const std::string& path);
    static RankedResult1P recordAndRank1P(const std::string& path,
                                          const std::string& playerName,
                                          int score,
                                          bool won);

    // 2P Online Match History
    static std::vector<OnlineMatchRecord> loadOnlineHistory(const std::string& path);
    static bool appendOnlineMatch(const std::string& path, const OnlineMatchRecord& record);
};

} // namespace snake
