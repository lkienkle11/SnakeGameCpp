#pragma once

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/System/Vector2.hpp>
#include <string>
#include <vector>

namespace snake::ui {

enum class TextAlign { Left, Center, Right };

class TextRenderer {
public:
    bool init(const std::string& assetsDir);

    void draw(sf::RenderTarget& target,
              const std::string& utf8Text,
              sf::Vector2f pos,
              unsigned int fontSize,
              sf::Color color,
              bool bold = false,
              TextAlign align = TextAlign::Left) const;

    float measureWidth(const std::string& utf8Text, unsigned int fontSize, bool bold = false) const;

    // Truncates with "..." if wider than maxWidth
    std::string ellipsize(const std::string& utf8Text, unsigned int fontSize, float maxWidth, bool bold = false) const;

private:
    const sf::Font& pickFontForCodepoint(char32_t cp, bool bold) const;

    sf::Font primaryReg_;
    sf::Font primaryBold_;
    sf::Font fallbackKrCjk_;
    sf::Font fallbackJp_;
    bool hasReg_ = false;
    bool hasBold_ = false;
    bool hasKrCjk_ = false;
    bool hasJp_ = false;
};

} // namespace snake::ui
