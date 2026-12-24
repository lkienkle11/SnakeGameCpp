#include "UI/TextRenderer.hpp"
#include "Core/Utf8Utils.hpp"
#include <SFML/Graphics/Text.hpp>
#include <algorithm>

namespace snake::ui {

bool TextRenderer::init(const std::string& assetsDir) {
    hasReg_ = primaryReg_.openFromFile(assetsDir + "/fonts/segoeui.ttf");
    hasBold_ = primaryBold_.openFromFile(assetsDir + "/fonts/segoeuib.ttf");
    hasKrCjk_ = fallbackKrCjk_.openFromFile(assetsDir + "/fonts/malgun.ttf");
    hasJp_ = fallbackJp_.openFromFile(assetsDir + "/fonts/YuGothR.ttc");
    if (!hasBold_ && hasReg_) {
        primaryBold_ = primaryReg_;
        hasBold_ = true;
    }
    return hasReg_;
}

const sf::Font& TextRenderer::pickFontForCodepoint(char32_t cp, bool bold) const {
    const sf::Font& primary = (bold && hasBold_) ? primaryBold_ : primaryReg_;
    if (cp <= 0x20 || primary.hasGlyph(cp)) {
        return primary;
    }
    if (hasKrCjk_ && fallbackKrCjk_.hasGlyph(cp)) {
        return fallbackKrCjk_;
    }
    if (hasJp_ && fallbackJp_.hasGlyph(cp)) {
        return fallbackJp_;
    }
    return primary;
}

float TextRenderer::measureWidth(const std::string& utf8Text, unsigned int fontSize, bool bold) const {
    if (!hasReg_ || utf8Text.empty()) return 0.0f;
    std::vector<char32_t> cps;
    if (!decodeUtf8(utf8Text, cps)) return 0.0f;

    float x = 0.0f;
    char32_t prev = 0;
    const sf::Font* prevFont = nullptr;
    for (char32_t cp : cps) {
        const sf::Font& f = pickFontForCodepoint(cp, bold);
        if (prevFont == &f && prev != 0) {
            x += f.getKerning(prev, cp, fontSize, false);
        }
        const auto& g = f.getGlyph(cp, fontSize, false);
        x += g.advance;
        prev = cp;
        prevFont = &f;
    }
    return x;
}

std::string TextRenderer::ellipsize(const std::string& utf8Text,
                                    unsigned int fontSize,
                                    float maxWidth,
                                    bool bold) const {
    if (measureWidth(utf8Text, fontSize, bold) <= maxWidth) return utf8Text;
    std::vector<char32_t> cps;
    if (!decodeUtf8(utf8Text, cps)) return utf8Text;
    while (!cps.empty()) {
        cps.pop_back();
        std::string cand;
        for (char32_t cp : cps) cand += encodeUtf8Codepoint(cp);
        cand += "...";
        if (measureWidth(cand, fontSize, bold) <= maxWidth) return cand;
    }
    return "...";
}

void TextRenderer::draw(sf::RenderTarget& target,
                        const std::string& utf8Text,
                        sf::Vector2f pos,
                        unsigned int fontSize,
                        sf::Color color,
                        bool bold,
                        TextAlign align) const {
    if (!hasReg_ || utf8Text.empty() || color.a == 0) return;

    std::vector<char32_t> cps;
    if (!decodeUtf8(utf8Text, cps) || cps.empty()) return;

    float totalW = measureWidth(utf8Text, fontSize, bold);
    float startX = pos.x;
    if (align == TextAlign::Center) startX -= totalW * 0.5f;
    else if (align == TextAlign::Right) startX -= totalW;

    // Group consecutive codepoints sharing the same selected font into runs for fast batching
    size_t i = 0;
    float curX = std::round(startX);
    float curY = std::round(pos.y);

    while (i < cps.size()) {
        const sf::Font* runFont = &pickFontForCodepoint(cps[i], bold);
        std::string runUtf8;
        size_t j = i;
        while (j < cps.size()) {
            const sf::Font* f = &pickFontForCodepoint(cps[j], bold);
            if (f != runFont) break;
            runUtf8 += encodeUtf8Codepoint(cps[j]);
            ++j;
        }

        sf::Text t(*runFont, sf::String::fromUtf8(runUtf8.begin(), runUtf8.end()), fontSize);
        t.setFillColor(color);
        t.setPosition({curX, curY});
        target.draw(t);

        curX += measureWidth(runUtf8, fontSize, bold);
        i = j;
    }
}

} // namespace snake::ui
