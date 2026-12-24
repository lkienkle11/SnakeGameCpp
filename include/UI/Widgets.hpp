#pragma once

#include "Core/Settings.hpp"
#include "UI/Icons.hpp"
#include "UI/TextRenderer.hpp"
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <string>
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

struct TextInputState {
    std::string value;
    bool focused = false;
    float caretTimer = 0.0f;
};

void drawTextInput(sf::RenderTarget& target,
                   const TextRenderer& text,
                   sf::FloatRect rect,
                   TextInputState& state,
                   const std::string& placeholder,
                   sf::Vector2f mousePos,
                   bool mousePressedEdge,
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

// Draws closed dropdown button; if open, caller should call drawDropdownPopup after other widgets!
void drawDropdownHeader(sf::RenderTarget& target,
                        const TextRenderer& text,
                        sf::FloatRect rect,
                        const std::string& selectedLabel,
                        DropdownState& state,
                        sf::Vector2f mousePos,
                        bool mousePressedEdge,
                        sf::Color swatchPreview = sf::Color::Transparent);

// Returns selected index (>= 0) if user picked an option, or -1 otherwise
int drawDropdownPopup(sf::RenderTarget& target,
                      const TextRenderer& text,
                      sf::FloatRect headerRect,
                      const std::vector<std::string>& options,
                      int currentIndex,
                      DropdownState& state,
                      sf::Vector2f mousePos,
                      bool mousePressedEdge,
                      const std::vector<sf::Color>* swatchColors = nullptr);

// Key name helper (Vietnamese short titles per spec, e.g., "Mũi tên xuống", "K")
std::string keyCodeToShortLabel(int sfmlKeyCode);

} // namespace snake::ui
