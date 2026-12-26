#include "UI/Widgets.hpp"
#include "Core/I18n.hpp"
#include "Core/Utf8Utils.hpp"
#include "UI/Theme.hpp"
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/ConvexShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/System/String.hpp>
#include <SFML/Window/Clipboard.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>

namespace snake::ui {

namespace {

sf::Color lerpColor(sf::Color a, sf::Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return sf::Color(
        static_cast<uint8_t>(a.r + (b.r - a.r) * t),
        static_cast<uint8_t>(a.g + (b.g - a.g) * t),
        static_cast<uint8_t>(a.b + (b.b - a.b) * t),
        static_cast<uint8_t>(a.a + (b.a - a.a) * t));
}

std::vector<char32_t> toCodepoints(const std::string& utf8) {
    std::vector<char32_t> cps;
    if (!decodeUtf8(utf8, cps)) {
        for (unsigned char c : utf8) cps.push_back(static_cast<char32_t>(c));
    }
    return cps;
}

std::string fromCodepoints(const std::vector<char32_t>& cps, size_t start = 0, size_t count = std::string::npos) {
    std::string out;
    size_t end = (count == std::string::npos) ? cps.size() : std::min(cps.size(), start + count);
    for (size_t i = start; i < end; ++i) {
        out += encodeUtf8Codepoint(cps[i]);
    }
    return out;
}

bool isCodepointAllowed(char32_t cp, TextFilterMode mode) {
    if (cp < 0x20 || cp == 0x7F) return false;
    switch (mode) {
        case TextFilterMode::AnyUtf8:
            return true;
        case TextFilterMode::DigitsOnly:
            return unicodeDecimalDigit(cp) >= 0;
        case TextFilterMode::HexColor:
            return cp == '#' || (cp >= '0' && cp <= '9') ||
                   (cp >= 'a' && cp <= 'f') || (cp >= 'A' && cp <= 'F');
        case TextFilterMode::IpAddress:
            return (cp >= '0' && cp <= '9') || cp == '.';
    }
    return true;
}

size_t hitTestCursorIndex(const TextRenderer& text,
                          const std::vector<char32_t>& cps,
                          unsigned int fontSize,
                          float relX) {
    if (relX <= 0.0f || cps.empty()) return 0;
    float prevW = 0.0f;
    std::string prefix;
    for (size_t i = 0; i < cps.size(); ++i) {
        prefix += encodeUtf8Codepoint(cps[i]);
        float w = text.measureWidth(prefix, fontSize, false);
        float mid = (prevW + w) * 0.5f;
        if (relX < mid) return i;
        prevW = w;
    }
    return cps.size();
}

} // namespace

void TextInputState::setValue(const std::string& v) {
    value = v;
    size_t len = utf8Length(value);
    cursorCp = len;
    anchorCp = len;
}

void TextInputState::focusAndSelectAll() {
    focused = true;
    caretTimer = 0.0f;
    anchorCp = 0;
    cursorCp = utf8Length(value);
}

std::pair<size_t, size_t> TextInputState::selectionRange() const {
    return {std::min(cursorCp, anchorCp), std::max(cursorCp, anchorCp)};
}

bool handleTextInputKey(TextInputState& state, int sfmlKeyCode, bool ctrl, bool shift) {
    using K = sf::Keyboard::Key;
    K key = static_cast<K>(sfmlKeyCode);
    std::vector<char32_t> cps = toCodepoints(state.value);
    state.cursorCp = std::min(state.cursorCp, cps.size());
    state.anchorCp = std::min(state.anchorCp, cps.size());
    state.caretTimer = 0.0f;

    if (ctrl) {
        if (key == K::A) {
            state.anchorCp = 0;
            state.cursorCp = cps.size();
            return false;
        }
        if (key == K::C || key == K::X) {
            if (state.hasSelection()) {
                auto [s, e] = state.selectionRange();
                std::string sel = fromCodepoints(cps, s, e - s);
                sf::Clipboard::setString(sf::String::fromUtf8(sel.begin(), sel.end()));
                if (key == K::X) {
                    cps.erase(cps.begin() + static_cast<std::ptrdiff_t>(s),
                              cps.begin() + static_cast<std::ptrdiff_t>(e));
                    state.cursorCp = state.anchorCp = s;
                    state.value = fromCodepoints(cps);
                    return true;
                }
            }
            return false;
        }
        if (key == K::V) {
            auto u8 = sf::Clipboard::getString().toUtf8();
            std::string clip(reinterpret_cast<const char*>(u8.data()), u8.size());
            return handleTextInputText(state, clip);
        }
        return false;
    }

    if (key == K::Left) {
        if (!shift && state.hasSelection()) {
            state.cursorCp = state.selectionRange().first;
            state.anchorCp = state.cursorCp;
        } else {
            if (state.cursorCp > 0) --state.cursorCp;
            if (!shift) state.anchorCp = state.cursorCp;
        }
        return false;
    }
    if (key == K::Right) {
        if (!shift && state.hasSelection()) {
            state.cursorCp = state.selectionRange().second;
            state.anchorCp = state.cursorCp;
        } else {
            if (state.cursorCp < cps.size()) ++state.cursorCp;
            if (!shift) state.anchorCp = state.cursorCp;
        }
        return false;
    }
    if (key == K::Home) {
        state.cursorCp = 0;
        if (!shift) state.anchorCp = 0;
        return false;
    }
    if (key == K::End) {
        state.cursorCp = cps.size();
        if (!shift) state.anchorCp = state.cursorCp;
        return false;
    }
    if (key == K::Backspace) {
        if (state.hasSelection()) {
            auto [s, e] = state.selectionRange();
            cps.erase(cps.begin() + static_cast<std::ptrdiff_t>(s),
                      cps.begin() + static_cast<std::ptrdiff_t>(e));
            state.cursorCp = state.anchorCp = s;
            state.value = fromCodepoints(cps);
            return true;
        }
        if (state.cursorCp > 0) {
            cps.erase(cps.begin() + static_cast<std::ptrdiff_t>(state.cursorCp - 1));
            --state.cursorCp;
            state.anchorCp = state.cursorCp;
            state.value = fromCodepoints(cps);
            return true;
        }
        return false;
    }
    if (key == K::Delete) {
        if (state.hasSelection()) {
            auto [s, e] = state.selectionRange();
            cps.erase(cps.begin() + static_cast<std::ptrdiff_t>(s),
                      cps.begin() + static_cast<std::ptrdiff_t>(e));
            state.cursorCp = state.anchorCp = s;
            state.value = fromCodepoints(cps);
            return true;
        }
        if (state.cursorCp < cps.size()) {
            cps.erase(cps.begin() + static_cast<std::ptrdiff_t>(state.cursorCp));
            state.anchorCp = state.cursorCp;
            state.value = fromCodepoints(cps);
            return true;
        }
        return false;
    }
    return false;
}

bool handleTextInputText(TextInputState& state, const std::string& utf8Text) {
    if (utf8Text.empty()) return false;
    std::vector<char32_t> incoming = toCodepoints(utf8Text);
    std::vector<char32_t> filtered;
    for (char32_t cp : incoming) {
        if (isCodepointAllowed(cp, state.filter)) {
            if (state.filter == TextFilterMode::DigitsOnly) {
                int d = unicodeDecimalDigit(cp);
                filtered.push_back(static_cast<char32_t>('0' + d));
            } else {
                filtered.push_back(cp);
            }
        }
    }
    if (filtered.empty()) return false;

    std::vector<char32_t> cps = toCodepoints(state.value);
    state.cursorCp = std::min(state.cursorCp, cps.size());
    state.anchorCp = std::min(state.anchorCp, cps.size());

    if (state.hasSelection()) {
        auto [s, e] = state.selectionRange();
        cps.erase(cps.begin() + static_cast<std::ptrdiff_t>(s),
                  cps.begin() + static_cast<std::ptrdiff_t>(e));
        state.cursorCp = state.anchorCp = s;
    }

    size_t room = (state.maxChars > cps.size()) ? (state.maxChars - cps.size()) : 0;
    if (room == 0) return false;
    if (filtered.size() > room) filtered.resize(room);

    cps.insert(cps.begin() + static_cast<std::ptrdiff_t>(state.cursorCp),
               filtered.begin(), filtered.end());
    state.cursorCp += filtered.size();
    state.anchorCp = state.cursorCp;
    state.caretTimer = 0.0f;
    state.value = fromCodepoints(cps);
    return true;
}

void drawRoundedRect(sf::RenderTarget& target,
                     sf::FloatRect rect,
                     float radius,
                     sf::Color fill,
                     sf::Color outline,
                     float outlineThickness) {
    float r = std::min({radius, rect.size.x * 0.5f, rect.size.y * 0.5f});
    if (r < 1.0f) {
        sf::RectangleShape box(rect.size);
        box.setPosition(rect.position);
        box.setFillColor(fill);
        if (outlineThickness > 0.0f) {
            box.setOutlineColor(outline);
            box.setOutlineThickness(outlineThickness);
        }
        target.draw(box);
        return;
    }

    constexpr int kCornerPts = 6;
    sf::ConvexShape shape(kCornerPts * 4);
    const float x = rect.position.x;
    const float y = rect.position.y;
    const float w = rect.size.x;
    const float h = rect.size.y;
    const float pi = 3.14159265f;

    const sf::Vector2f centers[4] = {
        {x + w - r, y + r},
        {x + w - r, y + h - r},
        {x + r, y + h - r},
        {x + r, y + r},
    };
    const float startAngles[4] = {-pi * 0.5f, 0.0f, pi * 0.5f, pi};

    int ptIdx = 0;
    for (int c = 0; c < 4; ++c) {
        for (int i = 0; i < kCornerPts; ++i) {
            float ang = startAngles[c] + (pi * 0.5f) * (static_cast<float>(i) / (kCornerPts - 1));
            shape.setPoint(ptIdx++, {
                centers[c].x + std::cos(ang) * r,
                centers[c].y + std::sin(ang) * r,
            });
        }
    }
    shape.setFillColor(fill);
    if (outlineThickness > 0.0f && outline.a > 0) {
        shape.setOutlineColor(outline);
        shape.setOutlineThickness(outlineThickness);
    }
    target.draw(shape);
}

bool drawButton(sf::RenderTarget& target,
                const TextRenderer& text,
                sf::FloatRect rect,
                const std::string& label,
                const ButtonStyle& style,
                ButtonState& state,
                sf::Vector2f mousePos,
                bool mousePressedEdge,
                bool mouseDown,
                float dt,
                bool enabled) {
    bool hovered = enabled && rect.contains(mousePos);
    bool clicked = hovered && mousePressedEdge;
    state.hovered = hovered;
    state.pressed = hovered && mouseDown;

    float speed = 12.0f;
    state.hoverT += ((hovered ? 1.0f : 0.0f) - state.hoverT) * std::min(1.0f, dt * speed);
    state.pressT += ((state.pressed ? 1.0f : 0.0f) - state.pressT) * std::min(1.0f, dt * 18.0f);

    float lift = -2.0f * state.hoverT + 2.0f * state.pressT;
    sf::FloatRect drawRect = {{rect.position.x, rect.position.y + lift}, rect.size};

    sf::Color baseFill = theme::BgElevated;
    sf::Color hoverFill = theme::BgHover;
    sf::Color baseBorder = theme::BorderSubtle;
    sf::Color hoverBorder = sf::Color(16, 185, 129, 170);
    sf::Color labelColor = theme::TextPrimary;

    if (style.variant == ButtonStyle::Variant::Primary) {
        baseFill = theme::Emerald;
        hoverFill = theme::EmeraldBright;
        baseBorder = sf::Color(52, 211, 153, 180);
        hoverBorder = sf::Color(255, 255, 255, 140);
        labelColor = theme::EmeraldText;
    } else if (style.variant == ButtonStyle::Variant::Danger) {
        baseFill = sf::Color(127, 29, 49, 110);
        hoverFill = sf::Color(190, 18, 60, 165);
        baseBorder = sf::Color(244, 63, 94, 130);
        hoverBorder = theme::Rose;
        labelColor = theme::RoseSoft;
    } else if (style.variant == ButtonStyle::Variant::Ghost) {
        baseFill = sf::Color(19, 28, 49, 160);
        hoverFill = theme::BgElevated;
    }

    if (!enabled) {
        baseFill.a = 110;
        hoverFill.a = 110;
        labelColor.a = 120;
    }

    if (style.activeGlow && enabled) {
        baseFill = sf::Color(245, 158, 11, 210);
        hoverFill = sf::Color(251, 191, 36, 235);
        baseBorder = sf::Color(253, 224, 71, 220);
        hoverBorder = sf::Color::White;
        labelColor = sf::Color(15, 23, 42);
    }

    sf::Color fill = lerpColor(baseFill, hoverFill, state.hoverT);
    sf::Color border = lerpColor(baseBorder, hoverBorder, state.hoverT);

    if ((style.variant == ButtonStyle::Variant::Primary || style.activeGlow) && enabled) {
        sf::Color glowCol = style.activeGlow
                                ? sf::Color(245, 158, 11, static_cast<uint8_t>(55 + 40 * state.hoverT))
                                : sf::Color(16, 185, 129, static_cast<uint8_t>(36 + 30 * state.hoverT));
        sf::FloatRect glowRect{{drawRect.position.x - 2, drawRect.position.y + 2},
                               {drawRect.size.x + 4, drawRect.size.y + 4}};
        drawRoundedRect(target, glowRect, 14.0f, glowCol);
    }

    drawRoundedRect(target, drawRect, 12.0f, fill, border, 1.3f);

    const float padX = 16.0f;
    const float iconSize = 18.0f;
    const float rightReserve = style.warningBadge ? 26.0f : 0.0f;
    float textY = drawRect.position.y + (drawRect.size.y - static_cast<float>(style.fontSize) * 1.25f) * 0.5f;

    if (style.icon != IconType::None) {
        sf::Vector2f iconPos{drawRect.position.x + padX + iconSize * 0.5f,
                             drawRect.position.y + drawRect.size.y * 0.5f};
        drawIcon(target, style.icon, iconPos, iconSize, labelColor);
        float textX = drawRect.position.x + padX + iconSize + 12.0f;
        std::string fitted = text.ellipsize(label, style.fontSize, drawRect.size.x - (padX * 2 + iconSize + 14.0f + rightReserve), true);
        text.draw(target, fitted, {textX, textY}, style.fontSize, labelColor, true, TextAlign::Left);
    } else {
        TextAlign align = style.centeredText ? TextAlign::Center : TextAlign::Left;
        float textX = style.centeredText ? (drawRect.position.x + (drawRect.size.x - rightReserve) * 0.5f)
                                         : (drawRect.position.x + padX);
        std::string fitted = text.ellipsize(label, style.fontSize, drawRect.size.x - padX * 2.0f - rightReserve, true);
        text.draw(target, fitted, {textX, textY}, style.fontSize, labelColor, true, align);
    }

    if (style.warningBadge) {
        drawIcon(target, IconType::WarningTriangle,
                 {drawRect.position.x + drawRect.size.x - 18.0f, drawRect.position.y + drawRect.size.y * 0.5f},
                 17.0f, theme::Rose);
    }

    return clicked;
}

void drawTextInput(sf::RenderTarget& target,
                   const TextRenderer& text,
                   sf::FloatRect rect,
                   TextInputState& state,
                   const std::string& placeholder,
                   sf::Vector2f mousePos,
                   bool mousePressedEdge,
                   bool mouseDown,
                   float dt,
                   bool isError) {
    state.totalTime += dt;
    state.caretTimer += dt;

    const unsigned int fontSize = 15;
    const float padX = 12.0f;
    const float textX = rect.position.x + padX;
    const float textY = rect.position.y + (rect.size.y - fontSize * 1.25f) * 0.5f;
    const float availW = std::max(20.0f, rect.size.x - padX * 2.0f);

    std::vector<char32_t> cps = toCodepoints(state.value);
    state.cursorCp = std::min(state.cursorCp, cps.size());
    state.anchorCp = std::min(state.anchorCp, cps.size());

    // Compute horizontal scroll offset if text exceeds availW
    float fullW = text.measureWidth(state.value, fontSize, false);
    float cursorOffsetPx = text.measureWidth(fromCodepoints(cps, 0, state.cursorCp), fontSize, false);
    float scrollX = 0.0f;
    if (fullW > availW) {
        if (cursorOffsetPx > availW - 6.0f) {
            scrollX = cursorOffsetPx - (availW - 6.0f);
        }
        scrollX = std::clamp(scrollX, 0.0f, std::max(0.0f, fullW - availW + 6.0f));
    }

    if (mousePressedEdge) {
        state.focused = rect.contains(mousePos);
        if (state.focused) {
            state.caretTimer = 0.0f;
            float relX = (mousePos.x - textX) + scrollX;
            size_t hit = hitTestCursorIndex(text, cps, fontSize, relX);
            if (state.totalTime - state.lastClickTime < 0.35f) {
                // Double click selects all
                state.anchorCp = 0;
                state.cursorCp = cps.size();
                state.mouseSelecting = false;
            } else {
                state.cursorCp = hit;
                state.anchorCp = hit;
                state.mouseSelecting = true;
            }
            state.lastClickTime = state.totalTime;
        } else {
            state.mouseSelecting = false;
            state.anchorCp = state.cursorCp;
        }
    } else if (!mouseDown) {
        state.mouseSelecting = false;
    } else if (state.mouseSelecting && state.focused) {
        float relX = (mousePos.x - textX) + scrollX;
        state.cursorCp = hitTestCursorIndex(text, cps, fontSize, relX);
        state.caretTimer = 0.0f;
    }

    sf::Color border = isError ? theme::Rose : (state.focused ? theme::Emerald : theme::BorderSubtle);
    drawRoundedRect(target, rect, 10.0f, theme::BgInput, border, state.focused || isError ? 1.8f : 1.2f);

    if (state.value.empty() && !state.focused) {
        text.draw(target, text.ellipsize(placeholder, fontSize, availW, false),
                  {textX, textY}, fontSize, theme::TextMuted, false, TextAlign::Left);
        return;
    }

    // Clip visible substring cleanly if scrolled horizontally
    size_t visStart = 0;
    float accStart = 0.0f;
    while (visStart < cps.size()) {
        float nextW = text.measureWidth(fromCodepoints(cps, 0, visStart + 1), fontSize, false);
        if (nextW > scrollX + 1.0f) break;
        accStart = nextW;
        ++visStart;
    }
    size_t visEnd = visStart;
    while (visEnd < cps.size()) {
        float endW = text.measureWidth(fromCodepoints(cps, visStart, (visEnd + 1) - visStart), fontSize, false);
        if (endW > availW) break;
        ++visEnd;
    }
    (void)accStart;

    // Selection highlight
    if (state.focused && state.hasSelection()) {
        auto [s, e] = state.selectionRange();
        size_t cs = std::max(s, visStart);
        size_t ce = std::min(e, visEnd);
        if (ce > cs) {
            float x0 = textX + text.measureWidth(fromCodepoints(cps, visStart, cs - visStart), fontSize, false);
            float x1 = textX + text.measureWidth(fromCodepoints(cps, visStart, ce - visStart), fontSize, false);
            sf::RectangleShape selBox({std::max(4.0f, x1 - x0), rect.size.y * 0.62f});
            selBox.setPosition({x0, rect.position.y + rect.size.y * 0.19f});
            selBox.setFillColor(sf::Color(16, 185, 129, 95));
            target.draw(selBox);
        }
    }

    std::string visStr = fromCodepoints(cps, visStart, visEnd - visStart);
    if (!visStr.empty()) {
        text.draw(target, visStr, {textX, textY}, fontSize, theme::TextPrimary, false, TextAlign::Left);
    }

    if (state.focused && std::fmod(state.caretTimer, 1.0f) < 0.55f) {
        size_t clampedCur = std::clamp(state.cursorCp, visStart, visEnd);
        float w = text.measureWidth(fromCodepoints(cps, visStart, clampedCur - visStart), fontSize, false);
        float cx = std::min(rect.position.x + rect.size.x - 8.0f, textX + w + 1.0f);
        sf::RectangleShape caret({2.0f, rect.size.y * 0.54f});
        caret.setPosition({cx, rect.position.y + rect.size.y * 0.23f});
        caret.setFillColor(theme::EmeraldBright);
        target.draw(caret);
    }
}

bool drawSlider(sf::RenderTarget& target,
                const TextRenderer& text,
                sf::FloatRect rect,
                int& value0to100,
                bool& dragging,
                sf::Vector2f mousePos,
                bool mousePressedEdge,
                bool mouseDown) {
    sf::FloatRect trackArea{{rect.position.x, rect.position.y}, {rect.size.x - 46.0f, rect.size.y}};
    if (mousePressedEdge && trackArea.contains(mousePos)) {
        dragging = true;
    }
    if (!mouseDown) {
        dragging = false;
    }

    bool changed = false;
    if (dragging) {
        float t = (mousePos.x - trackArea.position.x) / std::max(1.0f, trackArea.size.x);
        t = std::clamp(t, 0.0f, 1.0f);
        int nv = static_cast<int>(std::round(t * 100.0f));
        if (nv != value0to100) {
            value0to100 = nv;
            changed = true;
        }
    }

    float pct = std::clamp(value0to100, 0, 100) / 100.0f;
    float trackY = rect.position.y + rect.size.y * 0.5f - 3.0f;
    drawRoundedRect(target, {{trackArea.position.x, trackY}, {trackArea.size.x, 6.0f}}, 3.0f, theme::BgInput);
    drawRoundedRect(target, {{trackArea.position.x, trackY}, {trackArea.size.x * pct, 6.0f}}, 3.0f, theme::Emerald);

    sf::CircleShape knob(8.0f);
    knob.setOrigin({8.0f, 8.0f});
    knob.setPosition({trackArea.position.x + trackArea.size.x * pct, rect.position.y + rect.size.y * 0.5f});
    knob.setFillColor(theme::TextPrimary);
    knob.setOutlineColor(theme::Emerald);
    knob.setOutlineThickness(2.2f);
    target.draw(knob);

    text.draw(target,
              std::to_string(value0to100) + "%",
              {rect.position.x + rect.size.x, rect.position.y + (rect.size.y - 18.0f) * 0.5f},
              14,
              theme::TextSecondary,
              true,
              TextAlign::Right);

    return changed;
}

void drawDropdownHeader(sf::RenderTarget& target,
                        const TextRenderer& text,
                        sf::FloatRect rect,
                        const std::string& selectedLabel,
                        DropdownState& state,
                        sf::Vector2f mousePos,
                        bool mousePressedEdge,
                        sf::Color swatchPreview) {
    bool hovered = rect.contains(mousePos);
    if (hovered && mousePressedEdge) {
        state.open = !state.open;
    }

    sf::Color border = state.open ? theme::Emerald : (hovered ? theme::BorderStrong : theme::BorderSubtle);
    drawRoundedRect(target, rect, 10.0f, theme::BgInput, border, 1.3f);

    float textX = rect.position.x + 12.0f;
    if (swatchPreview.a > 0) {
        sf::RectangleShape sw({16.0f, 16.0f});
        sw.setPosition({rect.position.x + 10.0f, rect.position.y + (rect.size.y - 16.0f) * 0.5f});
        sw.setFillColor(swatchPreview);
        sw.setOutlineColor(sf::Color(255, 255, 255, 110));
        sw.setOutlineThickness(1.0f);
        target.draw(sw);
        textX += 24.0f;
    }

    float ty = rect.position.y + (rect.size.y - 18.0f) * 0.5f;
    std::string fitted = text.ellipsize(selectedLabel, 14, rect.size.x - (textX - rect.position.x) - 24.0f, false);
    text.draw(target, fitted, {textX, ty}, 14, theme::TextPrimary, false, TextAlign::Left);

    float ax = rect.position.x + rect.size.x - 16.0f;
    float ay = rect.position.y + rect.size.y * 0.5f;
    sf::ConvexShape tri(3);
    if (state.open) {
        tri.setPoint(0, {ax - 5, ay + 3});
        tri.setPoint(1, {ax + 5, ay + 3});
        tri.setPoint(2, {ax, ay - 3});
    } else {
        tri.setPoint(0, {ax - 5, ay - 3});
        tri.setPoint(1, {ax + 5, ay - 3});
        tri.setPoint(2, {ax, ay + 3});
    }
    tri.setFillColor(theme::TextSecondary);
    target.draw(tri);
}

int drawDropdownPopup(sf::RenderTarget& target,
                      const TextRenderer& text,
                      sf::FloatRect headerRect,
                      const std::vector<std::string>& options,
                      int currentIndex,
                      DropdownState& state,
                      sf::Vector2f mousePos,
                      bool mousePressedEdge,
                      const std::vector<sf::Color>* swatchColors) {
    if (!state.open || options.empty()) return -1;

    const float itemH = 32.0f;
    float popH = static_cast<float>(options.size()) * itemH + 8.0f;
    float popY = headerRect.position.y + headerRect.size.y + 4.0f;
    if (popY + popH > theme::kWindowH - 12.0f) {
        popY = std::max(12.0f, headerRect.position.y - popH - 4.0f);
    }
    sf::FloatRect popRect{{headerRect.position.x, popY}, {headerRect.size.x, popH}};

    drawRoundedRect(target, popRect, 10.0f, sf::Color(15, 23, 42, 250), theme::Emerald, 1.4f);

    int chosen = -1;
    for (size_t i = 0; i < options.size(); ++i) {
        sf::FloatRect itemRect{{popRect.position.x + 4.0f, popRect.position.y + 4.0f + i * itemH},
                               {popRect.size.x - 8.0f, itemH}};
        bool hov = itemRect.contains(mousePos);
        if (hov || static_cast<int>(i) == currentIndex) {
            sf::Color bg = hov ? theme::BgHover : sf::Color(16, 185, 129, 42);
            drawRoundedRect(target, itemRect, 6.0f, bg);
        }

        float tx = itemRect.position.x + 10.0f;
        if (swatchColors && i < swatchColors->size()) {
            sf::RectangleShape sw({14.0f, 14.0f});
            sw.setPosition({tx, itemRect.position.y + (itemH - 14.0f) * 0.5f});
            sw.setFillColor((*swatchColors)[i]);
            sw.setOutlineColor(sf::Color(255, 255, 255, 100));
            sw.setOutlineThickness(1.0f);
            target.draw(sw);
            tx += 22.0f;
        }
        text.draw(target,
                  options[i],
                  {tx, itemRect.position.y + (itemH - 18.0f) * 0.5f},
                  14,
                  static_cast<int>(i) == currentIndex ? theme::EmeraldBright : theme::TextPrimary,
                  static_cast<int>(i) == currentIndex,
                  TextAlign::Left);

        if (hov && mousePressedEdge) {
            chosen = static_cast<int>(i);
            state.open = false;
        }
    }

    if (mousePressedEdge && !popRect.contains(mousePos) && !headerRect.contains(mousePos)) {
        state.open = false;
    }

    return chosen;
}

std::string keyCodeToShortLabel(int sfmlKeyCode) {
    using K = sf::Keyboard::Key;
    K key = static_cast<K>(sfmlKeyCode);
    if (key >= K::A && key <= K::Z) {
        char c = static_cast<char>('A' + (sfmlKeyCode - static_cast<int>(K::A)));
        return std::string(1, c);
    }
    if (key >= K::Num0 && key <= K::Num9) {
        char c = static_cast<char>('0' + (sfmlKeyCode - static_cast<int>(K::Num0)));
        return std::string(1, c);
    }
    if (key >= K::Numpad0 && key <= K::Numpad9) {
        return "Num " + std::to_string(sfmlKeyCode - static_cast<int>(K::Numpad0));
    }
    if (key >= K::F1 && key <= K::F15) {
        return "F" + std::to_string(1 + (sfmlKeyCode - static_cast<int>(K::F1)));
    }
    switch (key) {
        case K::Left: return tr("key.left");
        case K::Right: return tr("key.right");
        case K::Up: return tr("key.up");
        case K::Down: return tr("key.down");
        case K::Space: return "Space";
        case K::Enter: return "Enter";
        case K::Escape: return "Esc";
        case K::Backspace: return "Backspace";
        case K::Tab: return "Tab";
        case K::LShift:
        case K::RShift: return "Shift";
        case K::LControl:
        case K::RControl: return "Ctrl";
        case K::LAlt:
        case K::RAlt: return "Alt";
        case K::PageUp: return "PgUp";
        case K::PageDown: return "PgDn";
        case K::Home: return "Home";
        case K::End: return "End";
        case K::Insert: return "Ins";
        case K::Delete: return "Del";
        case K::Comma: return ",";
        case K::Period: return ".";
        case K::Slash: return "/";
        case K::Semicolon: return ";";
        case K::LBracket: return "[";
        case K::RBracket: return "]";
        default: return "Key#" + std::to_string(sfmlKeyCode);
    }
}

} // namespace snake::ui
