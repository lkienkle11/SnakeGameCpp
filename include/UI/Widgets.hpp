#pragma once

#include "Core/Settings.hpp"
#include "UI/Icons.hpp"
#include "UI/TextRenderer.hpp"
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <string>
#include <utility>
#include <vector>

namespace snake::ui {

void drawRoundedRect(sf::RenderTarget& target,
                     sf::FloatRect rect,
                     float radius,
                     sf::Color fill,
                     sf::Color outline = sf::Color::Transparent,
                     float outlineThickness = 0.0f);

struct ButtonStyle {
    enum class Variant { Secondary, Primary, Danger, Ghost };
    Variant variant = Variant::Secondary;
    IconType icon = IconType::None;
    bool centeredText = false;
    unsigned int fontSize = 16;
    bool warningBadge = false;
    bool activeGlow = false;
};

struct ButtonState {
    float hoverT = 0.0f;
    float pressT = 0.0f;
    bool hovered = false;
    bool pressed = false;
};

// Returns true if clicked this frame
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
                bool enabled = true);

enum class TextFilterMode { AnyUtf8, DigitsOnly, HexColor, IpAddress };

struct TextInputState {
    std::string value;
    bool focused = false;
    float caretTimer = 0.0f;
    size_t cursorCp = 0;
    size_t anchorCp = 0;
    bool mouseSelecting = false;
    float totalTime = 0.0f;
    float lastClickTime = -10.0f;
    size_t maxChars = 28;
    TextFilterMode filter = TextFilterMode::AnyUtf8;

    void setValue(const std::string& v);
    void focusAndSelectAll();
    bool hasSelection() const { return cursorCp != anchorCp; }
    std::pair<size_t, size_t> selectionRange() const;
};

// Handles Ctrl+A/C/X/V, Backspace, Delete, Left/Right/Home/End (with Shift selection).
// Returns true if state.value was modified.
bool handleTextInputKey(TextInputState& state, int sfmlKeyCode, bool ctrl, bool shift);

// Inserts filtered UTF-8 text at cursor (replacing selection if active).
// Returns true if state.value was modified.
bool handleTextInputText(TextInputState& state, const std::string& utf8Text);

void drawTextInput(sf::RenderTarget& target,
                   const TextRenderer& text,
                   sf::FloatRect rect,
                   TextInputState& state,
                   const std::string& placeholder,
                   sf::Vector2f mousePos,
                   bool mousePressedEdge,
                   bool mouseDown,
                   float dt,
                   bool isError = false);

// Returns true if value changed
bool drawSlider(sf::RenderTarget& target,
                const TextRenderer& text,
                sf::FloatRect rect,
                int& value0to100,
                bool& dragging,
                sf::Vector2f mousePos,
                bool mousePressedEdge,
                bool mouseDown);

struct DropdownState {
    bool open = false;
};

void drawDropdownHeader(sf::RenderTarget& target,
                        const TextRenderer& text,
                        sf::FloatRect rect,
                        const std::string& selectedLabel,
                        DropdownState& state,
                        sf::Vector2f mousePos,
                        bool mousePressedEdge,
                        sf::Color swatchPreview = sf::Color::Transparent);

int drawDropdownPopup(sf::RenderTarget& target,
                      const TextRenderer& text,
                      sf::FloatRect headerRect,
                      const std::vector<std::string>& options,
                      int currentIndex,
                      DropdownState& state,
                      sf::Vector2f mousePos,
                      bool mousePressedEdge,
                      const std::vector<sf::Color>* swatchColors = nullptr);

std::string keyCodeToShortLabel(int sfmlKeyCode);

} // namespace snake::ui
