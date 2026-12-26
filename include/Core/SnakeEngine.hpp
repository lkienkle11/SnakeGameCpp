#pragma once

#include "Core/MapGenerator.hpp"
#include "Core/Types.hpp"
#include <deque>
#include <random>
#include <vector>

namespace snake {

struct StepEvents {
    bool moved = false;
    bool ateFood = false;
    bool crashed = false;
    bool won = false;
    bool timedOut = false;
    Vec2i eatenPos{};
    float bonusTimeAdded = 0.0f;
};

struct SnakeSnapshotData {
    MatchConfig config{};
    std::vector<Vec2i> snake;
    Direction currentDir = Direction::Right;
    Vec2i food{};
    bool hasFood = true;
    int score = 0;
    float stepAccumulator = 0.0f;
    float remainingSeconds = 0.0f;
    float totalDurationSeconds = 0.0f;
    GameOutcome outcome = GameOutcome::Playing;
};

class SnakeEngine {
public:
    void init(const MatchConfig& config);
    SnakeSnapshotData exportSnapshot() const;
    bool restoreFromSnapshot(const SnakeSnapshotData& data);

    void queueDirection(Direction dir);
    StepEvents update(float dt);

    // State getters
    const MatchConfig& config() const { return config_; }
    const GeneratedMap& map() const { return map_; }
    const std::deque<Vec2i>& snake() const { return snake_; }
    const std::deque<Vec2i>& prevSnake() const { return prevSnake_; }
    Direction currentDirection() const { return currentDir_; }
    Vec2i food() const { return food_; }
    bool hasFood() const { return hasFood_; }
    int score() const { return score_; }
    int maxLength() const { return map_.maxSnakeLength; }
    int maxPossibleScore() const;
    float remainingSeconds() const { return remainingSeconds_; }
    float totalDurationSeconds() const { return totalDurationSeconds_; }
    float moveProgress() const;
    GameOutcome outcome() const { return outcome_; }
    bool isFinished() const { return outcome_ != GameOutcome::Playing; }

    // For network sync / spectator view
    void applyRemoteSnapshot(const std::vector<Vec2i>& body,
                             Vec2i foodPos,
                             bool foodExists,
                             int remoteScore,
                             float remoteRemainingSec,
                             GameOutcome remoteOutcome,
                             Direction remoteDir);

private:
    void executeStep(StepEvents& events);
    bool spawnFood();

    MatchConfig config_{};
    GeneratedMap map_{};
    std::deque<Vec2i> snake_{};
    std::deque<Vec2i> prevSnake_{};
    std::deque<Direction> inputQueue_{};
    Direction currentDir_ = Direction::Right;

    Vec2i food_{};
    bool hasFood_ = false;
    int score_ = 0;

    float stepInterval_ = 0.11f;
    float stepAccumulator_ = 0.0f;
    float remainingSeconds_ = 0.0f;
    float totalDurationSeconds_ = 0.0f;
    GameOutcome outcome_ = GameOutcome::Playing;

    std::mt19937 rng_{};
};

} // namespace snake
