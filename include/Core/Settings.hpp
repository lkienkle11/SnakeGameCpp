#pragma once

#include "Core/Types.hpp"
#include <array>
#include <string>

namespace snake {

struct PresetColor {
    std::string name;
    ColorRGBA color;
};

struct KeyBinding {
    // Store SFML Key code as integer + human-readable short Vietnamese/universal title
    int keyCode = -1;
    std::string label;
};

struct GameSettings {
    std::string ingameName; // Empty until user sets it (first launch or settings)

    // Language ("vi" default, "en", or any added locale)
    std::string language = "vi";

    // Audio volumes 0..100 (default 50)
    int musicVolume = 50;
    int moveVolume = 50;
    int eatVolume = 50;
    int crashVolume = 50;

    // Visuals
    int targetFps = 30; // 30 or 60 (default 30)
    ColorRGBA snakeColor{34, 197, 94, 255};      // Xanh lá cây
    ColorRGBA wallColor{51, 65, 85, 255};        // Xám đậm
    ColorRGBA foodColor{59, 130, 246, 255};      // Xanh dương
    ColorRGBA scoreColor{236, 72, 153, 255};     // Hồng
    ColorRGBA timerColor{234, 179, 8, 255};      // Vàng
    ScorePosition scorePosition = ScorePosition::TopRight;
    FoodShape foodShape = FoodShape::Circle;

    // Controls (default arrow keys + P for Pause)
    // SFML 3 sf::Keyboard::Key indices: Left=71, Right=72, Up=73, Down=74, P=15
    KeyBinding keyLeft{71, "Mũi tên trái"};
    KeyBinding keyRight{72, "Mũi tên phải"};
    KeyBinding keyUp{73, "Mũi tên lên"};
    KeyBinding keyDown{74, "Mũi tên xuống"};
    KeyBinding keyPause{15, "P"};

    // System (v2.0.0)
    bool restoreSinglePlayer = true;

    std::array<bool, 5> duplicateControlFlags() const;
    bool hasDuplicateControls() const;
    bool wouldKeyConflict(int targetIdx, int keyCode) const;

    static const std::vector<PresetColor>& getColorPresets();
    static GameSettings defaults();

    bool loadFromFile(const std::string& path);
    bool saveToFile(const std::string& path) const;
};

} // namespace snake
