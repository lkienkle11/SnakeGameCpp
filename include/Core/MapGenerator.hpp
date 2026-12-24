#pragma once

#include "Core/Types.hpp"
#include <vector>

namespace snake {

struct GeneratedMap {
    int width = 0;
    int height = 0;
    std::vector<bool> obstacles; // size width * height; true = obstacle
    std::vector<Vec2i> initialSnake; // head at index 0, body follows
    Direction initialDirection = Direction::Right;
    int obstacleCount = 0;
    int maxSnakeLength = 0; // width * height - obstacleCount
};

class MapGenerator {
public:
    // Generates a map guaranteed to have a Hamiltonian cycle through ALL free cells,
    // ensuring the snake can always reach maxSnakeLength = width * height - obstacleCount.
    static GeneratedMap generate(MapSize size, Difficulty mapLevel, uint32_t seed);

    // Verification utility (used in tests & debug assertions):
    // Checks that all free cells are connected, none are dead-ends, and spawn is clear.
    static bool verifyFreeGridConnectedAndSolvable(const GeneratedMap& map);
};

} // namespace snake
