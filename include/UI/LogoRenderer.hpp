#pragma once

#include "UI/TextRenderer.hpp"
#include <SFML/Graphics/RenderTarget.hpp>

namespace snake::ui {

class LogoRenderer {
public:
    static void draw(sf::RenderTarget& target,
                     const TextRenderer& text,
                     sf::Vector2f centerTop,
                     float animTime,
                     float alphaScale = 1.0f,
                     float scale = 1.0f);
};

} // namespace snake::ui
