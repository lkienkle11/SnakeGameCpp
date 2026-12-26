#pragma once

#include <SFML/Graphics/RenderWindow.hpp>

namespace snake::ui {

// Restores (if minimized), unhides (if hidden via OS/Cmd+H/ShowWindow(SW_HIDE)),
// raises above other windows, and focuses the single primary app window on Windows, macOS, and Linux.
void bringAppWindowToFront(sf::RenderWindow& window);

} // namespace snake::ui
