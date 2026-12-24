#pragma once

#include "Core/Types.hpp"
#include <SFML/Graphics/Color.hpp>

namespace snake::ui {

inline sf::Color toSf(const ColorRGBA& c, uint8_t alphaOverride = 255) {
    uint8_t a = static_cast<uint8_t>((static_cast<int>(c.a) * alphaOverride) / 255);
    return sf::Color(c.r, c.g, c.b, a);
}

namespace theme {
    inline constexpr float kWindowW = 1120.0f;
    inline constexpr float kWindowH = 700.0f;

    inline const sf::Color BgBase{11, 17, 32};          // #0B1120
    inline const sf::Color BgSurface{19, 28, 49};       // #131C31
    inline const sf::Color BgElevated{30, 41, 59};      // #1E293B
    inline const sf::Color BgHover{38, 53, 77};         // #26354D
    inline const sf::Color BgInput{15, 23, 42};         // #0F172A

    inline const sf::Color BorderSubtle{148, 163, 184, 48};
    inline const sf::Color BorderStrong{148, 163, 184, 96};

    inline const sf::Color TextPrimary{248, 250, 252};  // #F8FAFC
    inline const sf::Color TextSecondary{148, 163, 184};// #94A3B8
    inline const sf::Color TextMuted{100, 116, 139};    // #64748B

    inline const sf::Color Emerald{16, 185, 129};       // #10B981
    inline const sf::Color EmeraldBright{52, 211, 153}; // #34D399
    inline const sf::Color EmeraldDark{5, 150, 105};    // #059669
    inline const sf::Color EmeraldText{3, 34, 25};

    inline const sf::Color Sky{56, 189, 248};           // #38BDF8
    inline const sf::Color Gold{245, 158, 11};          // #F59E0B
    inline const sf::Color Rose{244, 63, 94};           // #F43F5E
    inline const sf::Color RoseSoft{253, 164, 175};
} // namespace theme

} // namespace snake::ui
