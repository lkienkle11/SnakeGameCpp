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
                        float alphaScale,
                        float scale) {
    uint8_t a = static_cast<uint8_t>(std::clamp(alphaScale, 0.0f, 1.0f) * 255.0f);
    if (a == 0) return;

    float s = std::clamp(scale, 0.5f, 1.5f);
    const float bob = std::sin(animTime * 2.2f) * 2.5f * s;
    unsigned int titleFont = static_cast<unsigned int>(std::max(16.0f, std::round(32.0f * s)));
    unsigned int subFont = static_cast<unsigned int>(std::max(9.0f, std::round(12.0f * s)));
    const float badgeSz = 56.0f * s;
    const float gap = 16.0f * s;
    const float titleW = text.measureWidth("SNAKE ARENA", titleFont, true);
    const float subW = text.measureWidth(tr("logo.subtitle"), subFont, true);
    const float textBlockW = std::max(titleW, subW);
    const float totalLogoW = badgeSz + gap + textBlockW;
    const float startX = centerTop.x - totalLogoW * 0.5f;
    const sf::Vector2f badgeCenter{startX + badgeSz * 0.5f, centerTop.y + 34.0f * s + bob};

    // Emblem card
    sf::RectangleShape card({badgeSz, badgeSz});
    card.setOrigin({badgeSz * 0.5f, badgeSz * 0.5f});
    card.setPosition(badgeCenter);
    card.setFillColor(sf::Color(16, 185, 129, static_cast<uint8_t>(38 * alphaScale)));
    card.setOutlineColor(sf::Color(16, 185, 129, a));
    card.setOutlineThickness(std::max(1.4f, 2.0f * s));
    target.draw(card);

    // Coiled geometric snake path inside emblem
    const sf::Vector2f pts[] = {
        {badgeCenter.x - 15.0f * s, badgeCenter.y + 12.0f * s},
        {badgeCenter.x - 6.0f * s, badgeCenter.y + 12.0f * s},
        {badgeCenter.x - 2.0f * s, badgeCenter.y + 2.0f * s},
        {badgeCenter.x + 6.0f * s, badgeCenter.y - 6.0f * s},
        {badgeCenter.x + 14.0f * s, badgeCenter.y - 6.0f * s},
    };
    for (size_t i = 0; i < 5; ++i) {
        float rad = ((i == 4) ? 6.5f : 5.2f) * s;
        sf::CircleShape seg(rad);
        seg.setOrigin({rad, rad});
        seg.setPosition(pts[i]);
        seg.setFillColor(sf::Color(52, 211, 153, a));
        target.draw(seg);
    }
    // Snake eye
    sf::CircleShape eye(2.0f * s);
    eye.setOrigin({2.0f * s, 2.0f * s});
    eye.setPosition({pts[4].x + 2.0f * s, pts[4].y - 1.5f * s});
    eye.setFillColor(sf::Color(11, 17, 32, a));
    target.draw(eye);

    // Pulsing food orb in emblem
    float pulse = 1.0f + 0.14f * std::sin(animTime * 4.2f);
    sf::CircleShape orb(4.2f * pulse * s);
    orb.setOrigin({4.2f * pulse * s, 4.2f * pulse * s});
    orb.setPosition({badgeCenter.x - 12.0f * s, badgeCenter.y - 11.0f * s});
    orb.setFillColor(sf::Color(56, 189, 248, a));
    target.draw(orb);

    // Title & subtitle
    text.draw(target,
              "SNAKE ARENA",
              {badgeCenter.x + (badgeSz * 0.5f + gap), centerTop.y + 8.0f * s + bob * 0.4f},
              titleFont,
              sf::Color(248, 250, 252, a),
              true,
              TextAlign::Left);
    text.draw(target,
              tr("logo.subtitle"),
              {badgeCenter.x + (badgeSz * 0.5f + gap) + 1.0f, centerTop.y + 47.0f * s + bob * 0.4f},
              subFont,
              sf::Color(16, 185, 129, static_cast<uint8_t>(220 * alphaScale)),
              true,
              TextAlign::Left);
}

} // namespace snake::ui
