#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace snake {

struct Vec2i {
    int x = 0;
    int y = 0;
    bool operator==(const Vec2i& o) const { return x == o.x && y == o.y; }
    bool operator!=(const Vec2i& o) const { return !(*this == o); }
};

struct ColorRGBA {
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
    uint8_t a = 255;

    bool operator==(const ColorRGBA& o) const {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }

    std::string toHex() const;
    static bool fromHex(const std::string& hex, ColorRGBA& out);
};

enum class Direction : uint8_t { Up = 0, Down = 1, Left = 2, Right = 3 };

inline bool isOpposite(Direction a, Direction b) {
    return (a == Direction::Up && b == Direction::Down) ||
           (a == Direction::Down && b == Direction::Up) ||
           (a == Direction::Left && b == Direction::Right) ||
           (a == Direction::Right && b == Direction::Left);
}

enum class Difficulty : uint8_t { Easy = 0, Medium = 1, Hard = 2 };
enum class MapSize : uint8_t { Small = 0, Medium = 1, Large = 2 };
enum class FoodShape : uint8_t { Circle = 0, Square = 1 };
enum class ScorePosition : uint8_t { TopRight = 0, TopLeft = 1 };
enum class TimeMode : uint8_t { Untimed = 0, Timed = 1 };
enum class TimeSource : uint8_t { ByLevel = 0, Custom = 1 };
enum class FoodMode : uint8_t { Normal = 0, Special = 1 };
enum class GameOutcome : uint8_t { Playing = 0, Won = 1, Crashed = 2, Timeout = 3 };

struct GridDimensions {
    int width;
    int height;
};

inline GridDimensions getMapDimensions(MapSize size) {
    switch (size) {
        case MapSize::Small: return {16, 12};
        case MapSize::Medium: return {24, 18};
        case MapSize::Large: return {32, 24};
    }
    return {24, 18};
}

struct MatchConfig {
    TimeMode timeMode = TimeMode::Untimed;
    TimeSource timeSource = TimeSource::ByLevel;
    int customMinutes = 2;
    int customSeconds = 0;
    FoodMode foodMode = FoodMode::Normal;
    Difficulty snakeLevel = Difficulty::Medium;
    MapSize mapSize = MapSize::Medium;
    Difficulty mapLevel = Difficulty::Easy;
    uint32_t seed = 0;

    // v2.0.0 settings
    int startDelaySec = 0;        // 0, 3, 5, 10, 15
    int pauseConfirmWaitSec = 0;  // 2P only: 0 = not set, or 10..180
    int reconnectWaitSec = 0;     // 2P only: 0 = none, or 60..600
};

inline int computeLevelTimeSeconds(Difficulty snakeLvl, MapSize mapSize, Difficulty mapLvl) {
    int base = 90;
    if (mapSize == MapSize::Medium) base = 135;
    if (mapSize == MapSize::Large) base = 180;
    if (snakeLvl == Difficulty::Easy) base += 30;
    if (snakeLvl == Difficulty::Hard) base -= 15;
    if (mapLvl == Difficulty::Medium) base += 15;
    if (mapLvl == Difficulty::Hard) base += 30;
    return base < 45 ? 45 : base;
}

inline int computeMatchDurationSeconds(const MatchConfig& cfg) {
    if (cfg.timeMode == TimeMode::Untimed) return 0;
    if (cfg.timeSource == TimeSource::Custom) {
        int m = cfg.customMinutes < 0 ? 0 : (cfg.customMinutes > 99 ? 99 : cfg.customMinutes);
        int s = cfg.customSeconds < 0 ? 0 : (cfg.customSeconds > 99 ? 99 : cfg.customSeconds);
        int total = m * 60 + s;
        return total > 0 ? total : 60;
    }
    return computeLevelTimeSeconds(cfg.snakeLevel, cfg.mapSize, cfg.mapLevel);
}

inline float getStepIntervalSeconds(Difficulty snakeLevel) {
    switch (snakeLevel) {
        case Difficulty::Easy: return 0.230f;
        case Difficulty::Medium: return 0.155f;
        case Difficulty::Hard: return 0.105f;
    }
    return 0.155f;
}

inline int computeFoodPoints(Difficulty snakeLevel, Difficulty mapLevel) {
    // Snake speed contributes strictly more than map level bonus (per spec)
    double speedMult = (snakeLevel == Difficulty::Easy) ? 1.0
                     : (snakeLevel == Difficulty::Medium ? 1.5 : 2.2);
    double mapMult = (mapLevel == Difficulty::Easy) ? 1.0
                   : (mapLevel == Difficulty::Medium ? 1.25 : 1.6);
    return static_cast<int>(100.0 * speedMult * mapMult);
}

inline float computeSpecialFoodBonusSeconds(Difficulty snakeLevel, Difficulty mapLevel) {
    // Higher snake & map level -> larger bonus seconds when eating special food
    float s = (snakeLevel == Difficulty::Easy) ? 1.5f
            : (snakeLevel == Difficulty::Medium ? 3.0f : 5.0f);
    float m = (mapLevel == Difficulty::Easy) ? 0.5f
            : (mapLevel == Difficulty::Medium ? 1.5f : 3.0f);
    return s + m; // 2.0s .. 8.0s
}

} // namespace snake
