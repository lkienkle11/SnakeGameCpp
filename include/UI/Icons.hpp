#pragma once

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/System/Vector2.hpp>

namespace snake::ui {

enum class IconType {
    None,
    Play,
    Settings,
    Info,
    Back,
    Exit,
    User,
    Users,
    Clock,
    Infinity,
    Star,
    Zap,
    Grid,
    Shield,
    Volume,
    Keyboard,
    Trophy,
    Eye,
    Check,
    Close,
    Palette,
    Pause,
    WarningTriangle,
    System
};

// Draws crisp vector geometric icons centered around `center` inside `size x size`.
void drawIcon(sf::RenderTarget& target,
              IconType icon,
              sf::Vector2f center,
              float size,
              sf::Color color);

} // namespace snake::ui
