#include "Core/SnakeEngine.hpp"
#include <algorithm>

namespace snake {

void SnakeEngine::init(const MatchConfig& config) {
    config_ = config;
    uint32_t seed = config.seed;
    if (seed == 0) {
        std::random_device rd;
        seed = rd();
        config_.seed = seed;
    }
    rng_.seed(seed ^ 0x9E3779B9u);

    map_ = MapGenerator::generate(config_.mapSize, config_.mapLevel, config_.seed);
    snake_.assign(map_.initialSnake.begin(), map_.initialSnake.end());
    prevSnake_ = snake_;
    currentDir_ = map_.initialDirection;
    inputQueue_.clear();

    score_ = 0;
    stepInterval_ = getStepIntervalSeconds(config_.snakeLevel);
    stepAccumulator_ = 0.0f;
    outcome_ = GameOutcome::Playing;

    if (config_.timeMode == TimeMode::Timed) {
        totalDurationSeconds_ = static_cast<float>(computeMatchDurationSeconds(config_));
        remainingSeconds_ = totalDurationSeconds_;
    } else {
        totalDurationSeconds_ = 0.0f;
        remainingSeconds_ = 0.0f;
    }

    hasFood_ = spawnFood();
}

SnakeSnapshotData SnakeEngine::exportSnapshot() const {
    SnakeSnapshotData d;
    d.config = config_;
    d.snake.assign(snake_.begin(), snake_.end());
    d.currentDir = currentDir_;
    d.food = food_;
    d.hasFood = hasFood_;
    d.score = score_;
    d.stepAccumulator = stepAccumulator_;
    d.remainingSeconds = remainingSeconds_;
    d.totalDurationSeconds = totalDurationSeconds_;
    d.outcome = outcome_;
    return d;
}

bool SnakeEngine::restoreFromSnapshot(const SnakeSnapshotData& data) {
    if (data.snake.empty()) return false;
    config_ = data.config;
    uint32_t seed = config_.seed != 0 ? config_.seed : 133742u;
    config_.seed = seed;
    rng_.seed(seed ^ 0x9E3779B9u ^ static_cast<uint32_t>(data.score));

    map_ = MapGenerator::generate(config_.mapSize, config_.mapLevel, config_.seed);
    snake_.assign(data.snake.begin(), data.snake.end());
    prevSnake_ = snake_;
    inputQueue_.clear();
    currentDir_ = data.currentDir;
    food_ = data.food;
    hasFood_ = data.hasFood;
    score_ = data.score;
    stepInterval_ = getStepIntervalSeconds(config_.snakeLevel);
    stepAccumulator_ = std::max(0.0f, std::min(stepInterval_ * 0.99f, data.stepAccumulator));
    remainingSeconds_ = data.remainingSeconds;
    totalDurationSeconds_ = data.totalDurationSeconds;
    outcome_ = data.outcome;
    return true;
}

void SnakeEngine::queueDirection(Direction dir) {
    if (outcome_ != GameOutcome::Playing) return;
    Direction lastPlanned = inputQueue_.empty() ? currentDir_ : inputQueue_.back();
    if (dir == lastPlanned || isOpposite(dir, lastPlanned)) return;
    if (inputQueue_.size() < 2) {
        inputQueue_.push_back(dir);
    }
}

StepEvents SnakeEngine::update(float dt) {
    StepEvents events;
    if (outcome_ != GameOutcome::Playing) return events;

    if (config_.timeMode == TimeMode::Timed) {
        remainingSeconds_ -= dt;
        if (remainingSeconds_ <= 0.0f) {
            remainingSeconds_ = 0.0f;
            outcome_ = GameOutcome::Timeout;
            events.timedOut = true;
            return events;
        }
    }

    stepAccumulator_ += dt;
    while (stepAccumulator_ >= stepInterval_ && outcome_ == GameOutcome::Playing) {
        stepAccumulator_ -= stepInterval_;
        executeStep(events);
    }
    return events;
}

void SnakeEngine::executeStep(StepEvents& events) {
    if (!inputQueue_.empty()) {
        Direction nextDir = inputQueue_.front();
        inputQueue_.pop_front();
        if (!isOpposite(nextDir, currentDir_)) {
            currentDir_ = nextDir;
        }
    }

    prevSnake_ = snake_;

    Vec2i nextHead = snake_.front();
    switch (currentDir_) {
        case Direction::Up:    nextHead.y -= 1; break;
        case Direction::Down:  nextHead.y += 1; break;
        case Direction::Left:  nextHead.x -= 1; break;
        case Direction::Right: nextHead.x += 1; break;
    }

    // Check wall bounds
    if (nextHead.x < 0 || nextHead.x >= map_.width ||
        nextHead.y < 0 || nextHead.y >= map_.height) {
        outcome_ = GameOutcome::Crashed;
        events.crashed = true;
        return;
    }

    // Check obstacle collision
    if (map_.obstacles[nextHead.y * map_.width + nextHead.x]) {
        outcome_ = GameOutcome::Crashed;
        events.crashed = true;
        return;
    }

    bool willEat = hasFood_ && (nextHead == food_);

    // Check self collision (tail vacates unless eating)
    size_t checkCount = willEat ? snake_.size() : (snake_.size() > 0 ? snake_.size() - 1 : 0);
    for (size_t i = 0; i < checkCount; ++i) {
        if (snake_[i] == nextHead) {
            outcome_ = GameOutcome::Crashed;
            events.crashed = true;
            return;
        }
    }

    events.moved = true;
    snake_.push_front(nextHead);
    if (!willEat) {
        snake_.pop_back();
        return;
    }

    // Ate food!
    events.ateFood = true;
    events.eatenPos = food_;
    score_ += computeFoodPoints(config_.snakeLevel, config_.mapLevel);

    if (config_.timeMode == TimeMode::Timed && config_.foodMode == FoodMode::Special) {
        float bonus = computeSpecialFoodBonusSeconds(config_.snakeLevel, config_.mapLevel);
        remainingSeconds_ += bonus;
        if (remainingSeconds_ > 99.0f * 60.0f + 99.0f) {
            remainingSeconds_ = 99.0f * 60.0f + 99.0f;
        }
        events.bonusTimeAdded = bonus;
    }

    // Check win condition (max length reached!)
    if (static_cast<int>(snake_.size()) >= map_.maxSnakeLength) {
        hasFood_ = false;
        outcome_ = GameOutcome::Won;
        events.won = true;
        return;
    }

    hasFood_ = spawnFood();
    if (!hasFood_) {
        outcome_ = GameOutcome::Won;
        events.won = true;
    }
}

bool SnakeEngine::spawnFood() {
    std::vector<Vec2i> freeCells;
    freeCells.reserve(map_.maxSnakeLength);

    std::vector<bool> occupied(map_.width * map_.height, false);
    for (int i = 0; i < map_.width * map_.height; ++i) {
        if (map_.obstacles[i]) occupied[i] = true;
    }
    for (const auto& s : snake_) {
        occupied[s.y * map_.width + s.x] = true;
    }
    for (int y = 0; y < map_.height; ++y) {
        for (int x = 0; x < map_.width; ++x) {
            if (!occupied[y * map_.width + x]) {
                freeCells.push_back({x, y});
            }
        }
    }
    if (freeCells.empty()) return false;
    food_ = freeCells[rng_() % freeCells.size()];
    return true;
}

int SnakeEngine::maxPossibleScore() const {
    int initialLen = static_cast<int>(map_.initialSnake.size());
    int foodsToWin = std::max(0, map_.maxSnakeLength - initialLen);
    return foodsToWin * computeFoodPoints(config_.snakeLevel, config_.mapLevel);
}

float SnakeEngine::moveProgress() const {
    if (stepInterval_ <= 0.0f || outcome_ != GameOutcome::Playing) return 1.0f;
    float t = stepAccumulator_ / stepInterval_;
    return std::max(0.0f, std::min(1.0f, t));
}

void SnakeEngine::applyRemoteSnapshot(const std::vector<Vec2i>& body,
                                      Vec2i foodPos,
                                      bool foodExists,
                                      int remoteScore,
                                      float remoteRemainingSec,
                                      GameOutcome remoteOutcome,
                                      Direction remoteDir) {
    prevSnake_ = snake_;
    snake_.assign(body.begin(), body.end());
    if (prevSnake_.size() != snake_.size()) {
        prevSnake_ = snake_;
    }
    food_ = foodPos;
    hasFood_ = foodExists;
    score_ = remoteScore;
    remainingSeconds_ = remoteRemainingSec;
    outcome_ = remoteOutcome;
    currentDir_ = remoteDir;
    stepAccumulator_ = stepInterval_;
}

} // namespace snake
