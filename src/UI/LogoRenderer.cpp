#include "UI/LogoRenderer.hpp"
#include "Core/I18n.hpp"
#include "UI/Theme.hpp"
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <algorithm>
#include <cmath>

namespace snake::ui {

void LogoRenderer::draw(sf::RenderTarget& target,
                        const TextRenderer& text,
                        sf::Vector2f centerTop,
                        float animTime,
                        float alphaScale) {
    uint8_t a = static_cast<uint8_t>(std::clamp(alphaScale, 0.0f, 1.0f) * 255.0f);
    if (a == 0) return;

    const float bob = std::sin(animTime * 2.2f) * 2.5f;
    const float titleW = text.measureWidth("SNAKE ARENA", 32, true);
    const float subW = text.measureWidth(tr("logo.subtitle"), 12, true);
    const float textBlockW = std::max(titleW, subW);
    const float totalLogoW = 56.0f + 16.0f + textBlockW;
    const float startX = centerTop.x - totalLogoW * 0.5f;
    const sf::Vector2f badgeCenter{startX + 28.0f, centerTop.y + 34.0f + bob};

    // Emblem card
    sf::RectangleShape card({56.0f, 56.0f});
    card.setOrigin({28.0f, 28.0f});
    card.setPosition(badgeCenter);
    card.setFillColor(sf::Color(16, 185, 129, static_cast<uint8_t>(38 * alphaScale)));
    card.setOutlineColor(sf::Color(16, 185, 129, a));
    card.setOutlineThickness(2.0f);
    target.draw(card);

    // Coiled geometric snake path inside emblem
    const sf::Vector2f pts[] = {
        {badgeCenter.x - 15.0f, badgeCenter.y + 12.0f},
        {badgeCenter.x - 6.0f, badgeCenter.y + 12.0f},
        {badgeCenter.x - 2.0f, badgeCenter.y + 2.0f},
        {badgeCenter.x + 6.0f, badgeCenter.y - 6.0f},
        {badgeCenter.x + 14.0f, badgeCenter.y - 6.0f},
    };
    for (size_t i = 0; i < 5; ++i) {
        float rad = (i == 4) ? 6.5f : 5.2f;
        sf::CircleShape seg(rad);
        seg.setOrigin({rad, rad});
        seg.setPosition(pts[i]);
        seg.setFillColor(sf::Color(52, 211, 153, a));
        target.draw(seg);
    }
    // Snake eye
    sf::CircleShape eye(2.0f);
    eye.setOrigin({2.0f, 2.0f});
    eye.setPosition({pts[4].x + 2.0f, pts[4].y - 1.5f});
    eye.setFillColor(sf::Color(11, 17, 32, a));
    target.draw(eye);

    // Pulsing food orb in emblem
    float pulse = 1.0f + 0.14f * std::sin(animTime * 4.2f);
    sf::CircleShape orb(4.2f * pulse);
    orb.setOrigin({4.2f * pulse, 4.2f * pulse});
    orb.setPosition({badgeCenter.x - 12.0f, badgeCenter.y - 11.0f});
    orb.setFillColor(sf::Color(56, 189, 248, a));
    target.draw(orb);

    // Title & subtitle
    text.draw(target,
              "SNAKE ARENA",
              {badgeCenter.x + 44.0f, centerTop.y + 8.0f + bob * 0.4f},
              32,
              sf::Color(248, 250, 252, a),
              true,
              TextAlign::Left);
    text.draw(target,
              tr("logo.subtitle"),
              {badgeCenter.x + 45.0f, centerTop.y + 47.0f + bob * 0.4f},
              12,
              sf::Color(16, 185, 129, static_cast<uint8_t>(220 * alphaScale)),
              true,
              TextAlign::Left);
}

} // namespace snake::ui
