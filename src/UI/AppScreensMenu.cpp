#include "UI/App.hpp"
#include "Core/Utf8Utils.hpp"
#include "UI/Theme.hpp"
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Window/Clipboard.hpp>
#include <algorithm>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace snake::ui {

namespace {

sf::FloatRect centeredPanelRect(float w, float h, float topY = 126.0f) {
    return {{(theme::kWindowW - w) * 0.5f, topY}, {w, h}};
}

} // namespace

void App::renderMainMenu(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(440.0f, 360.0f, 150.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float bx = card.position.x + 28.0f;
    float bw = card.size.x - 56.0f;
    float by = card.position.y + 32.0f;

    if (drawButton(target, text_, {{bx, by}, {bw, 56.0f}}, "Bắt đầu",
                   {ButtonStyle::Variant::Primary, IconType::Play, false, 18},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        if (validateIngameName(settings_.ingameName).valid) {
            switchScreen(Screen::ModeSelect);
        } else {
            firstTimeNameInput_.value.clear();
            firstTimeNameInput_.focused = true;
            firstTimeNameError_.clear();
            switchScreen(Screen::EnterName);
        }
    }

    if (drawButton(target, text_, {{bx, by + 74.0f}, {bw, 54.0f}}, "Cài đặt",
                   {ButtonStyle::Variant::Secondary, IconType::Settings, false, 16},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        nameInput_.value = settings_.ingameName;
        nameError_.clear();
        switchScreen(Screen::Settings);
    }

    if (drawButton(target, text_, {{bx, by + 144.0f}, {bw, 54.0f}}, "Thông tin chi tiết",
                   {ButtonStyle::Variant::Secondary, IconType::Info, false, 16},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        switchScreen(Screen::About);
    }

    if (drawButton(target, text_, {{bx, by + 224.0f}, {bw, 50.0f}}, "Thoát game",
                   {ButtonStyle::Variant::Danger, IconType::Exit, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        shouldQuit_ = true;
    }

    if (validateIngameName(settings_.ingameName).valid) {
        std::string greeting = "Người chơi: " + settings_.ingameName;
        text_.draw(target, greeting, {theme::kWindowW * 0.5f, card.position.y + card.size.y + 18.0f},
                   14, theme::TextSecondary, false, TextAlign::Center);
    }
}

void App::renderAbout(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(540.0f, 340.0f, 155.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 32.0f;
    float y = card.position.y + 28.0f;
    text_.draw(target, "Thông tin chi tiết game", {x, y}, 22, theme::TextPrimary, true);

    auto drawInfoRow = [&](float ry, const std::string& k, const std::string& v, sf::Color valCol) {
        sf::FloatRect row{{x, ry}, {card.size.x - 64.0f, 44.0f}};
        drawRoundedRect(target, row, 10.0f, theme::BgInput, theme::BorderSubtle, 1.0f);
        text_.draw(target, k, {row.position.x + 14.0f, ry + 11.0f}, 14, theme::TextSecondary, false);
        text_.draw(target, v, {row.position.x + row.size.x - 14.0f, ry + 11.0f}, 15, valCol, true, TextAlign::Right);
    };

    drawInfoRow(y + 52.0f, "Số phiên bản", "v1.0.0", theme::EmeraldBright);
    drawInfoRow(y + 106.0f, "Tác giả sáng tác", "Lê Kiên", theme::TextPrimary);

    // GitHub clickable link row
    sf::FloatRect ghRow{{x, y + 160.0f}, {card.size.x - 64.0f, 44.0f}};
    bool ghHov = ghRow.contains(mousePos_);
    drawRoundedRect(target, ghRow, 10.0f, theme::BgInput, ghHov ? theme::Sky : theme::BorderSubtle, 1.2f);
    text_.draw(target, "GitHub", {ghRow.position.x + 14.0f, ghRow.position.y + 11.0f}, 14, theme::TextSecondary, false);
    text_.draw(target, "https://github.com/lkienkle11", {ghRow.position.x + ghRow.size.x - 14.0f, ghRow.position.y + 11.0f},
               14, theme::Sky, true, TextAlign::Right);
    if (ghHov && mousePressedEdge_) {
        sf::Clipboard::setString("https://github.com/lkienkle11");
        toastText_ = "Đã sao chép & mở GitHub";
        toastTimer_ = 2.0f;
#ifdef _WIN32
        ShellExecuteA(nullptr, "open", "https://github.com/lkienkle11", nullptr, nullptr, SW_SHOWNORMAL);
#endif
    }

    if (drawButton(target, text_, {{x, card.position.y + card.size.y - 72.0f}, {160.0f, 46.0f}}, "Quay lại",
                   {ButtonStyle::Variant::Secondary, IconType::Back, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        switchScreen(Screen::MainMenu);
    }
}

void App::renderSettings(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(860.0f, 520.0f, 130.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 28.0f;
    float y = card.position.y + 22.0f;
    float innerW = card.size.x - 56.0f;

    text_.draw(target, "Cài đặt hệ thống", {x, y}, 22, theme::TextPrimary, true);
    text_.draw(target, "Tự động lưu realtime vào setting.json",
               {x + innerW, y + 4.0f}, 13, theme::EmeraldBright, true, TextAlign::Right);

    // 4 clean tabs
    const char* tabLabels[4] = {"Tên & Âm thanh", "Hiển thị", "Màu sắc", "Điều khiển"};
    const IconType tabIcons[4] = {IconType::Volume, IconType::Grid, IconType::Palette, IconType::Keyboard};
    float tabW = (innerW - 24.0f) / 4.0f;
    for (int t = 0; t < 4; ++t) {
        sf::FloatRect tr{{x + t * (tabW + 8.0f), y + 40.0f}, {tabW, 42.0f}};
        ButtonStyle::Variant var = (settingsTab_ == t) ? ButtonStyle::Variant::Primary : ButtonStyle::Variant::Ghost;
        if (drawButton(target, text_, tr, tabLabels[t], {var, tabIcons[t], false, 14},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            sound_.playClick();
            settingsTab_ = t;
            fpsDrop_.open = scorePosDrop_.open = foodShapeDrop_.open = false;
            for (auto& d : colorDrops_) d.open = false;
        }
    }

    float cy = y + 102.0f;

    if (settingsTab_ == 0) {
        // Ingame Name
        text_.draw(target, "Tên ingame (≥ 3 ký tự, không khoảng trắng đầu/cuối, hỗ trợ UTF-8)",
                   {x, cy}, 14, theme::TextSecondary, false);
        sf::FloatRect nameRect{{x, cy + 26.0f}, {innerW, 44.0f}};
        drawTextInput(target, text_, nameRect, nameInput_, "Nhập tên ingame (ví dụ: Lê Kiên, 桜, 민수)...",
                      mousePos_, mousePressedEdge_, dt, !nameError_.empty());
        if (!nameError_.empty()) {
            text_.draw(target, nameError_, {x, cy + 75.0f}, 13, theme::Rose, false);
        } else if (!settings_.ingameName.empty()) {
            text_.draw(target, "Hợp lệ & đã lưu: " + settings_.ingameName,
                       {x, cy + 75.0f}, 13, theme::EmeraldBright, false);
        }

        // 4 Audio Sliders
        struct VolItem { const char* label; int* val; int idx; };
        VolItem vols[4] = {
            {"Nhạc nền game", &settings_.musicVolume, 0},
            {"Âm thanh khi di chuyển", &settings_.moveVolume, 1},
            {"Âm thanh khi ăn mồi", &settings_.eatVolume, 2},
            {"Âm thanh khi đụng chướng ngại", &settings_.crashVolume, 3},
        };
        float sy = cy + 114.0f;
        for (auto& v : vols) {
            text_.draw(target, v.label, {x, sy + 8.0f}, 15, theme::TextPrimary, false);
            sf::FloatRect sRect{{x + 300.0f, sy}, {innerW - 300.0f, 36.0f}};
            if (drawSlider(target, text_, sRect, *v.val, sliderDrag_[v.idx], mousePos_, mousePressedEdge_, mouseDown_)) {
                saveSettingsNow();
            }
            sy += 52.0f;
        }
    } else if (settingsTab_ == 1) {
        // Refresh Rate
        sf::FloatRect r1{{x + 380.0f, cy + 8.0f}, {innerW - 380.0f, 40.0f}};
        sf::FloatRect r2{{x + 380.0f, cy + 72.0f}, {innerW - 380.0f, 40.0f}};
        sf::FloatRect r3{{x + 380.0f, cy + 136.0f}, {innerW - 380.0f, 40.0f}};

        text_.draw(target, "Tốc độ Refresh (FPS)", {x, cy + 17.0f}, 15, theme::TextPrimary, false);
        drawDropdownHeader(target, text_, r1, settings_.targetFps == 60 ? "60 FPS" : "30 FPS (Mặc định)",
                           fpsDrop_, mousePos_, mousePressedEdge_);

        text_.draw(target, "Vị trí thanh điểm & thời gian", {x, cy + 81.0f}, 15, theme::TextPrimary, false);
        drawDropdownHeader(target, text_, r2,
                           settings_.scorePosition == ScorePosition::TopLeft ? "Góc trên bên trái" : "Góc trên bên phải",
                           scorePosDrop_, mousePos_, mousePressedEdge_);

        text_.draw(target, "Hình dạng thức ăn", {x, cy + 145.0f}, 15, theme::TextPrimary, false);
        drawDropdownHeader(target, text_, r3,
                           settings_.foodShape == FoodShape::Square ? "Vuông" : "Tròn",
                           foodShapeDrop_, mousePos_, mousePressedEdge_);

        // Popups drawn on top!
        int fpsPick = drawDropdownPopup(target, text_, r1, {"30 FPS (Mặc định)", "60 FPS"},
                                        settings_.targetFps == 60 ? 1 : 0, fpsDrop_, mousePos_, mousePressedEdge_);
        if (fpsPick >= 0) {
            settings_.targetFps = (fpsPick == 1) ? 60 : 30;
            saveSettingsNow();
        }
        int posPick = drawDropdownPopup(target, text_, r2, {"Góc trên bên phải", "Góc trên bên trái"},
                                        settings_.scorePosition == ScorePosition::TopLeft ? 1 : 0,
                                        scorePosDrop_, mousePos_, mousePressedEdge_);
        if (posPick >= 0) {
            settings_.scorePosition = (posPick == 1) ? ScorePosition::TopLeft : ScorePosition::TopRight;
            saveSettingsNow();
        }
        int shapePick = drawDropdownPopup(target, text_, r3, {"Tròn", "Vuông"},
                                          settings_.foodShape == FoodShape::Square ? 1 : 0,
                                          foodShapeDrop_, mousePos_, mousePressedEdge_);
        if (shapePick >= 0) {
            settings_.foodShape = (shapePick == 1) ? FoodShape::Square : FoodShape::Circle;
            saveSettingsNow();
        }
    } else if (settingsTab_ == 2) {
        const auto& presets = GameSettings::getColorPresets();
        std::vector<std::string> presetNames;
        std::vector<sf::Color> presetSfColors;
        for (const auto& p : presets) {
            presetNames.push_back(p.name);
            presetSfColors.push_back(toSf(p.color));
        }
        const char* rowLabels[5] = {
            "Màu của rắn", "Màu thành bản đồ", "Màu thức ăn", "Màu thanh điểm", "Màu thời gian"};
        ColorRGBA* targets[5] = {
            &settings_.snakeColor, &settings_.wallColor, &settings_.foodColor,
            &settings_.scoreColor, &settings_.timerColor};

        sf::FloatRect dropRects[5];
        for (int i = 0; i < 5; ++i) {
            float ry = cy + i * 62.0f;
            text_.draw(target, rowLabels[i], {x, ry + 10.0f}, 15, theme::TextPrimary, false);

            // Quick preset swatches (first 7 presets)
            float swX = x + 195.0f;
            for (size_t p = 0; p < presets.size(); ++p) {
                sf::FloatRect swRect{{swX + p * 28.0f, ry + 8.0f}, {22.0f, 22.0f}};
                bool sel = (*targets[i] == presets[p].color);
                drawRoundedRect(target, swRect, 5.0f, toSf(presets[p].color),
                                sel ? sf::Color::White : theme::BorderSubtle, sel ? 2.2f : 1.0f);
                if (swRect.contains(mousePos_) && mousePressedEdge_) {
                    *targets[i] = presets[p].color;
                    colorHexInputs_[i].value = targets[i]->toHex();
                    saveSettingsNow();
                }
            }

            // Dropdown list for named colors
            dropRects[i] = {{x + 468.0f, ry + 2.0f}, {180.0f, 36.0f}};
            std::string selName = "Tùy chỉnh";
            for (const auto& p : presets) {
                if (*targets[i] == p.color) { selName = p.name; break; }
            }
            drawDropdownHeader(target, text_, dropRects[i], selName, colorDrops_[i],
                               mousePos_, mousePressedEdge_, toSf(*targets[i]));

            // Direct Hex Input box
            sf::FloatRect hexRect{{x + 662.0f, ry + 2.0f}, {116.0f, 36.0f}};
            ColorRGBA tmp;
            bool hexInvalid = !ColorRGBA::fromHex(colorHexInputs_[i].value, tmp);
            drawTextInput(target, text_, hexRect, colorHexInputs_[i], "#RRGGBB",
                          mousePos_, mousePressedEdge_, dt, hexInvalid);
        }

        // Render open color dropdown popups last (reverse order for z-index)
        for (int i = 4; i >= 0; --i) {
            int curIdx = -1;
            for (size_t p = 0; p < presets.size(); ++p) {
                if (*targets[i] == presets[p].color) { curIdx = static_cast<int>(p); break; }
            }
            int pick = drawDropdownPopup(target, text_, dropRects[i], presetNames, curIdx,
                                         colorDrops_[i], mousePos_, mousePressedEdge_, &presetSfColors);
            if (pick >= 0) {
                *targets[i] = presets[pick].color;
                colorHexInputs_[i].value = targets[i]->toHex();
                saveSettingsNow();
            }
        }
    } else if (settingsTab_ == 3) {
        const char* labels[4] = {"Phím Left (Sang trái)", "Phím Right (Sang phải)",
                                 "Phím Up (Đi lên)", "Phím Down (Đi xuống)"};
        KeyBinding* kbs[4] = {&settings_.keyLeft, &settings_.keyRight, &settings_.keyUp, &settings_.keyDown};
        for (int i = 0; i < 4; ++i) {
            float ry = cy + i * 66.0f;
            sf::FloatRect row{{x, ry}, {innerW, 52.0f}};
            drawRoundedRect(target, row, 10.0f, theme::BgInput, theme::BorderSubtle, 1.0f);
            text_.draw(target, labels[i], {x + 16.0f, ry + 15.0f}, 15, theme::TextPrimary, false);
            sf::FloatRect btnR{{x + innerW - 210.0f, ry + 6.0f}, {198.0f, 40.0f}};
            if (drawButton(target, text_, btnR, kbs[i]->label,
                           {ButtonStyle::Variant::Secondary, IconType::Keyboard, true, 14},
                           nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, activeKeybindTarget_ < 0)) {
                sound_.playClick();
                activeKeybindTarget_ = i;
                capturedKeyCode_ = kbs[i]->keyCode;
                capturedKeyLabel_ = kbs[i]->label;
            }
        }
    }

    // Back button at bottom-left
    if (drawButton(target, text_, {{x, card.position.y + card.size.y - 62.0f}, {160.0f, 44.0f}}, "Quay lại",
                   {ButtonStyle::Variant::Secondary, IconType::Back, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, activeKeybindTarget_ < 0)) {
        sound_.playClick();
        switchScreen(Screen::MainMenu);
    }

    // Keybind Dialog Modal
    if (activeKeybindTarget_ >= 0) {
        sf::RectangleShape dim({theme::kWindowW, theme::kWindowH});
        dim.setFillColor(sf::Color(5, 10, 20, 200));
        target.draw(dim);

        sf::FloatRect dlg{{(theme::kWindowW - 440.0f) * 0.5f, 200.0f}, {440.0f, 260.0f}};
        drawRoundedRect(target, dlg, 16.0f, theme::BgSurface, theme::Emerald, 1.8f);
        text_.draw(target, "Chọn phím điều khiển", {dlg.position.x + 220.0f, dlg.position.y + 24.0f},
                   20, theme::TextPrimary, true, TextAlign::Center);
        text_.draw(target, "Hãy nhấn một phím bất kỳ trên bàn phím...",
                   {dlg.position.x + 220.0f, dlg.position.y + 58.0f},
                   14, theme::TextSecondary, false, TextAlign::Center);

        sf::FloatRect keyBox{{dlg.position.x + 60.0f, dlg.position.y + 98.0f}, {320.0f, 64.0f}};
        drawRoundedRect(target, keyBox, 12.0f, theme::BgInput, theme::EmeraldBright, 1.5f);
        text_.draw(target, capturedKeyLabel_, {keyBox.position.x + 160.0f, keyBox.position.y + 18.0f},
                   22, theme::EmeraldBright, true, TextAlign::Center);

        if (drawButton(target, text_, {{dlg.position.x + 36.0f, dlg.position.y + 190.0f}, {172.0f, 44.0f}}, "Hủy",
                       {ButtonStyle::Variant::Secondary, IconType::Close, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            activeKeybindTarget_ = -1;
        }
        if (drawButton(target, text_, {{dlg.position.x + 232.0f, dlg.position.y + 190.0f}, {172.0f, 44.0f}}, "Xác nhận",
                       {ButtonStyle::Variant::Primary, IconType::Check, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            KeyBinding* kbs[4] = {&settings_.keyLeft, &settings_.keyRight, &settings_.keyUp, &settings_.keyDown};
            KeyBinding prev = *kbs[activeKeybindTarget_];
            // Swap if another direction already uses capturedKeyCode_
            for (int j = 0; j < 4; ++j) {
                if (j != activeKeybindTarget_ && kbs[j]->keyCode == capturedKeyCode_) {
                    *kbs[j] = prev;
                }
            }
            kbs[activeKeybindTarget_]->keyCode = capturedKeyCode_;
            kbs[activeKeybindTarget_]->label = capturedKeyLabel_;
            saveSettingsNow();
            activeKeybindTarget_ = -1;
        }
    }
}

void App::renderEnterName(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(520.0f, 290.0f, 165.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 30.0f;
    float w = card.size.x - 60.0f;
    text_.draw(target, "Đặt tên ingame", {x, card.position.y + 26.0f}, 22, theme::TextPrimary, true);
    text_.draw(target, "Tên tối thiểu 3 ký tự (không khoảng trắng đầu/cuối, hỗ trợ UTF-8).",
               {x, card.position.y + 60.0f}, 13, theme::TextSecondary, false);

    drawTextInput(target, text_, {{x, card.position.y + 96.0f}, {w, 46.0f}}, firstTimeNameInput_,
                  "Nhập tên của bạn...", mousePos_, mousePressedEdge_, dt, !firstTimeNameError_.empty());
    if (!firstTimeNameError_.empty()) {
        text_.draw(target, firstTimeNameError_, {x, card.position.y + 150.0f}, 13, theme::Rose, false);
    }

    if (drawButton(target, text_, {{x, card.position.y + 210.0f}, {150.0f, 46.0f}}, "Quay lại",
                   {ButtonStyle::Variant::Secondary, IconType::Back, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        switchScreen(Screen::MainMenu);
    }
    if (drawButton(target, text_, {{x + w - 190.0f, card.position.y + 210.0f}, {190.0f, 46.0f}}, "Tiếp tục",
                   {ButtonStyle::Variant::Primary, IconType::Check, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        auto vr = validateIngameName(firstTimeNameInput_.value);
        if (vr.valid) {
            settings_.ingameName = firstTimeNameInput_.value;
            nameInput_.value = settings_.ingameName;
            saveSettingsNow();
            switchScreen(Screen::ModeSelect);
        } else {
            firstTimeNameError_ = vr.errorMessage;
        }
    }
}

void App::renderModeSelect(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(480.0f, 300.0f, 165.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 28.0f;
    float w = card.size.x - 56.0f;
    text_.draw(target, "Chọn chế độ chơi", {x, card.position.y + 26.0f}, 22, theme::TextPrimary, true);

    if (drawButton(target, text_, {{x, card.position.y + 76.0f}, {w, 58.0f}}, "Chế độ 1 người chơi",
                   {ButtonStyle::Variant::Primary, IconType::User, false, 17},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        pending1PConfig_ = MatchConfig{};
        switchScreen(Screen::SingleTimeMode);
    }

    if (drawButton(target, text_, {{x, card.position.y + 150.0f}, {w, 58.0f}}, "Chế độ hai người chơi",
                   {ButtonStyle::Variant::Secondary, IconType::Users, false, 17},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        multiError_.clear();
        switchScreen(Screen::MultiMenu);
    }

    if (drawButton(target, text_, {{x, card.position.y + 228.0f}, {150.0f, 44.0f}}, "Quay lại",
                   {ButtonStyle::Variant::Ghost, IconType::Back, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        switchScreen(Screen::MainMenu);
    }
}

void App::renderSingleSetup(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(540.0f, 380.0f, 150.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 30.0f;
    float w = card.size.x - 60.0f;
    float y = card.position.y + 26.0f;

    auto backBtn = [&](Screen dest) {
        if (drawButton(target, text_, {{x, card.position.y + card.size.y - 66.0f}, {150.0f, 44.0f}}, "Quay lại",
                       {ButtonStyle::Variant::Ghost, IconType::Back, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            sound_.playClick();
            switchScreen(dest);
        }
    };

    if (screen_ == Screen::SingleTimeMode) {
        text_.draw(target, "Chế độ 1 người chơi · Thời gian", {x, y}, 20, theme::TextPrimary, true);
        if (drawButton(target, text_, {{x, y + 60.0f}, {w, 60.0f}}, "Có thời gian (Giới hạn đếm ngược)",
                       {ButtonStyle::Variant::Primary, IconType::Clock, false, 16},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            pending1PConfig_.timeMode = TimeMode::Timed;
            switchScreen(Screen::SingleTimeSource);
        }
        if (drawButton(target, text_, {{x, y + 136.0f}, {w, 60.0f}}, "Không thời gian (Chinh phục độ dài tối đa)",
                       {ButtonStyle::Variant::Secondary, IconType::Infinity, false, 16},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            pending1PConfig_.timeMode = TimeMode::Untimed;
            switchScreen(Screen::SingleSnakeLevel);
        }
        backBtn(Screen::ModeSelect);
    } else if (screen_ == Screen::SingleTimeSource) {
        text_.draw(target, "Thiết lập thời gian", {x, y}, 20, theme::TextPrimary, true);
        if (drawButton(target, text_, {{x, y + 48.0f}, {w, 54.0f}}, "Thời gian theo Level (Tự động cân bằng)",
                       {ButtonStyle::Variant::Primary, IconType::Zap, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            pending1PConfig_.timeSource = TimeSource::ByLevel;
            switchScreen(Screen::SingleFoodMode);
        }
        text_.draw(target, "Hoặc nhập thời gian Custom (mm:ss, tối đa 99:99):",
                   {x, y + 118.0f}, 14, theme::TextSecondary, false);
        drawTextInput(target, text_, {{x, y + 146.0f}, {90.0f, 42.0f}}, customMinInput_, "mm",
                      mousePos_, mousePressedEdge_, dt);
        text_.draw(target, ":", {x + 98.0f, y + 153.0f}, 20, theme::TextPrimary, true);
        drawTextInput(target, text_, {{x + 114.0f, y + 146.0f}, {90.0f, 42.0f}}, customSecInput_, "ss",
                      mousePos_, mousePressedEdge_, dt);
        if (drawButton(target, text_, {{x + 220.0f, y + 146.0f}, {w - 220.0f, 42.0f}}, "Dùng thời gian Custom",
                       {ButtonStyle::Variant::Secondary, IconType::Clock, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            int m = customMinInput_.value.empty() ? 0 : std::stoi(customMinInput_.value);
            int s = customSecInput_.value.empty() ? 0 : std::stoi(customSecInput_.value);
            if (m > 99 || s > 99 || (m == 0 && s == 0)) {
                customTimeError_ = "Thời gian phải từ 00:01 đến 99:99";
            } else {
                customTimeError_.clear();
                pending1PConfig_.timeSource = TimeSource::Custom;
                pending1PConfig_.customMinutes = m;
                pending1PConfig_.customSeconds = s;
                switchScreen(Screen::SingleFoodMode);
            }
        }
        if (!customTimeError_.empty()) {
            text_.draw(target, customTimeError_, {x, y + 196.0f}, 13, theme::Rose, false);
        }
        backBtn(Screen::SingleTimeMode);
    } else if (screen_ == Screen::SingleFoodMode) {
        text_.draw(target, "Chọn loại thức ăn", {x, y}, 20, theme::TextPrimary, true);
        if (drawButton(target, text_, {{x, y + 58.0f}, {w, 60.0f}}, "Mồi bình thường (Mặc định · không cộng giờ)",
                       {ButtonStyle::Variant::Secondary, IconType::Check, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            pending1PConfig_.foodMode = FoodMode::Normal;
            switchScreen(Screen::SingleSnakeLevel);
        }
        if (drawButton(target, text_, {{x, y + 134.0f}, {w, 60.0f}}, "Mồi đặc biệt (Ăn mồi cộng thêm thời gian)",
                       {ButtonStyle::Variant::Primary, IconType::Star, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            pending1PConfig_.foodMode = FoodMode::Special;
            switchScreen(Screen::SingleSnakeLevel);
        }
        backBtn(Screen::SingleTimeSource);
    } else if (screen_ == Screen::SingleSnakeLevel) {
        text_.draw(target, "Chọn Level tốc độ Rắn", {x, y}, 20, theme::TextPrimary, true);
        const char* opts[3] = {"Dễ (Chậm · 1.0x điểm)", "Trung bình (Vừa · 1.5x điểm)", "Khó (Nhanh · 2.2x điểm)"};
        for (int i = 0; i < 3; ++i) {
            if (drawButton(target, text_, {{x, y + 52.0f + i * 66.0f}, {w, 54.0f}}, opts[i],
                           {i == 1 ? ButtonStyle::Variant::Primary : ButtonStyle::Variant::Secondary, IconType::Zap, false, 15},
                           nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
                pending1PConfig_.snakeLevel = static_cast<Difficulty>(i);
                switchScreen(Screen::SingleMapSize);
            }
        }
        backBtn(pending1PConfig_.timeMode == TimeMode::Timed ? Screen::SingleFoodMode : Screen::SingleTimeMode);
    } else if (screen_ == Screen::SingleMapSize) {
        text_.draw(target, "Chọn Diện tích Map", {x, y}, 20, theme::TextPrimary, true);
        const char* opts[3] = {"Nhỏ (16 × 12 ô)", "Vừa (24 × 18 ô)", "Rộng (32 × 24 ô)"};
        for (int i = 0; i < 3; ++i) {
            if (drawButton(target, text_, {{x, y + 52.0f + i * 66.0f}, {w, 54.0f}}, opts[i],
                           {i == 1 ? ButtonStyle::Variant::Primary : ButtonStyle::Variant::Secondary, IconType::Grid, false, 15},
                           nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
                pending1PConfig_.mapSize = static_cast<MapSize>(i);
                switchScreen(Screen::SingleMapLevel);
            }
        }
        backBtn(Screen::SingleSnakeLevel);
    } else if (screen_ == Screen::SingleMapLevel) {
        text_.draw(target, "Chọn Level bản đồ (Chướng ngại vật)", {x, y}, 20, theme::TextPrimary, true);
        const char* opts[3] = {
            "Dễ (Không chướng ngại · 1.0x)",
            "Trung bình (Chướng ngại vừa · 1.25x)",
            "Khó (Nhiều chướng ngại · 1.6x)"};
        for (int i = 0; i < 3; ++i) {
            if (drawButton(target, text_, {{x, y + 52.0f + i * 66.0f}, {w, 54.0f}}, opts[i],
                           {i == 0 ? ButtonStyle::Variant::Primary : ButtonStyle::Variant::Secondary, IconType::Shield, false, 15},
                           nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
                pending1PConfig_.mapLevel = static_cast<Difficulty>(i);
                pending1PConfig_.seed = 0;
                startSinglePlayerMatch();
            }
        }
        backBtn(Screen::SingleMapSize);
    }
}

void App::renderMultiMenu(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(520.0f, 320.0f, 160.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 30.0f;
    float w = card.size.x - 60.0f;
    text_.draw(target, "Nhiều người chơi (LAN / WiFi P2P)", {x, card.position.y + 24.0f}, 20, theme::TextPrimary, true);
    text_.draw(target, "Chơi trực tiếp P2P cùng mạng LAN/WiFi, không cần máy chủ.",
               {x, card.position.y + 54.0f}, 13, theme::TextSecondary, false);

    if (drawButton(target, text_, {{x, card.position.y + 92.0f}, {w, 58.0f}}, "Tạo phòng (Tạo mã 6 chữ số)",
                   {ButtonStyle::Variant::Primary, IconType::Users, false, 16},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        multiError_.clear();
        if (p2p_.createRoom(settings_.ingameName, opts_.discoveryPort)) {
            lobbyDraftConfig_ = MatchConfig{};
            switchScreen(Screen::MultiLobby);
        } else {
            multiError_ = p2p_.snapshot().errorMessage;
        }
    }

    if (drawButton(target, text_, {{x, card.position.y + 166.0f}, {w, 58.0f}}, "Gia nhập phòng (Nhập mã 6 chữ số)",
                   {ButtonStyle::Variant::Secondary, IconType::Play, false, 16},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        joinCodeInput_.value.clear();
        joinCodeInput_.focused = true;
        multiError_.clear();
        switchScreen(Screen::MultiJoinCode);
    }

    if (!multiError_.empty()) {
        text_.draw(target, multiError_, {x, card.position.y + 234.0f}, 13, theme::Rose, false);
    }

    if (drawButton(target, text_, {{x, card.position.y + 256.0f}, {150.0f, 44.0f}}, "Quay lại",
                   {ButtonStyle::Variant::Ghost, IconType::Back, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        switchScreen(Screen::ModeSelect);
    }
}

void App::renderMultiJoinCode(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(520.0f, 310.0f, 160.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 30.0f;
    float w = card.size.x - 60.0f;
    auto snap = p2p_.snapshot();
    bool searching = (snap.status == P2PStatus::Searching);

    text_.draw(target, "Gia nhập phòng LAN", {x, card.position.y + 24.0f}, 22, theme::TextPrimary, true);
    text_.draw(target, "Nhập mã phòng 6 chữ số từ đối phương (cùng mạng LAN/WiFi):",
               {x, card.position.y + 58.0f}, 13, theme::TextSecondary, false);

    drawTextInput(target, text_, {{x, card.position.y + 92.0f}, {w, 48.0f}}, joinCodeInput_,
                  "Ví dụ: 482910", mousePos_, mousePressedEdge_, dt, !multiError_.empty());

    if (searching) {
        text_.draw(target, "Đang tìm phòng trên mạng LAN...", {x, card.position.y + 150.0f}, 14, theme::Sky, true);
    } else if (!multiError_.empty()) {
        text_.draw(target, multiError_, {x, card.position.y + 150.0f}, 13, theme::Rose, false);
    }

    if (drawButton(target, text_, {{x, card.position.y + 236.0f}, {150.0f, 46.0f}}, "Quay lại",
                   {ButtonStyle::Variant::Ghost, IconType::Back, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        p2p_.leaveRoom();
        switchScreen(Screen::MultiMenu);
    }

    if (drawButton(target, text_, {{x + w - 200.0f, card.position.y + 236.0f}, {200.0f, 46.0f}}, "Vào phòng",
                   {ButtonStyle::Variant::Primary, IconType::Check, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   !searching && joinCodeInput_.value.size() == 6)) {
        multiError_.clear();
        p2p_.joinRoom(settings_.ingameName, joinCodeInput_.value, opts_.discoveryPort);
    }
}

void App::renderMultiLobby(sf::RenderTarget& target, float dt) {
    // Logo is HIDDEN here to maximize room setup space!
    auto snap = p2p_.snapshot();
    sf::FloatRect card{{80.0f, 44.0f}, {theme::kWindowW - 160.0f, theme::kWindowH - 88.0f}};
    drawRoundedRect(target, card, 20.0f, theme::BgSurface, theme::BorderSubtle, 1.4f);

    float x = card.position.x + 32.0f;
    float y = card.position.y + 28.0f;
    float innerW = card.size.x - 64.0f;

    text_.draw(target, "Phòng chờ 2 người chơi", {x, y}, 26, theme::TextPrimary, true);
    text_.draw(target, "Mã phòng: " + snap.roomCode, {x, y + 36.0f}, 20, theme::EmeraldBright, true);

    // Top-right: Settings gear button, and Exit button directly below it!
    float topBtnW = 160.0f;
    float topBtnX = x + innerW - topBtnW;
    if (drawButton(target, text_, {{topBtnX, y}, {topBtnW, 44.0f}}, "Cài đặt",
                   {ButtonStyle::Variant::Secondary, IconType::Settings, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   !showLobbySettingsModal_ && !showExitConfirmModal_)) {
        sound_.playClick();
        lobbyDraftConfig_ = snap.lobbyConfig;
        lobbyMinInput_.value = std::to_string(lobbyDraftConfig_.customMinutes);
        lobbySecInput_.value = std::to_string(lobbyDraftConfig_.customSeconds);
        showLobbySettingsModal_ = true;
    }
    if (drawButton(target, text_, {{topBtnX, y + 54.0f}, {topBtnW, 44.0f}}, "Thoát",
                   {ButtonStyle::Variant::Danger, IconType::Exit, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   !showLobbySettingsModal_ && !showExitConfirmModal_)) {
        sound_.playClick();
        showExitConfirmModal_ = true;
    }

    // Player cards
    float pCardY = y + 122.0f;
    float pCardW = (innerW - 24.0f) * 0.5f;

    sf::FloatRect myCard{{x, pCardY}, {pCardW, 130.0f}};
    drawRoundedRect(target, myCard, 14.0f, theme::BgInput, theme::Emerald, 1.4f);
    text_.draw(target, snap.role == P2PRole::Host ? "BẠN (CHỦ PHÒNG)" : "BẠN",
               {myCard.position.x + 18.0f, myCard.position.y + 16.0f}, 12, theme::EmeraldBright, true);
    text_.draw(target, snap.myName, {myCard.position.x + 18.0f, myCard.position.y + 44.0f}, 20, theme::TextPrimary, true);
    text_.draw(target, "Ping: " + std::to_string(snap.myPingMs) + " ms",
               {myCard.position.x + 18.0f, myCard.position.y + 88.0f}, 15, sf::Color(34, 197, 94), true);

    sf::FloatRect oppCard{{x + pCardW + 24.0f, pCardY}, {pCardW, 130.0f}};
    drawRoundedRect(target, oppCard, 14.0f, theme::BgInput,
                    snap.opponentConnected ? theme::Sky : theme::BorderSubtle, 1.4f);
    text_.draw(target, snap.role == P2PRole::Host ? "ĐỐI PHƯƠNG" : "CHỦ PHÒNG",
               {oppCard.position.x + 18.0f, oppCard.position.y + 16.0f}, 12, theme::Sky, true);
    text_.draw(target, snap.opponentConnected ? snap.opponentName : "Đang chờ đối phương tham gia...",
               {oppCard.position.x + 18.0f, oppCard.position.y + 44.0f},
               snap.opponentConnected ? 20 : 15,
               snap.opponentConnected ? theme::TextPrimary : theme::TextMuted, true);
    if (snap.opponentConnected) {
        text_.draw(target, "Ping: " + std::to_string(snap.opponentPingMs) + " ms",
                   {oppCard.position.x + 18.0f, oppCard.position.y + 88.0f}, 15, sf::Color(34, 197, 94), true);
    }

    // Current match config summary bar
    const auto& mc = snap.lobbyConfig;
    std::string timeDesc = (mc.timeMode == TimeMode::Untimed)
                               ? "Không thời gian"
                               : ("Có thời gian (" + std::to_string(computeMatchDurationSeconds(mc)) + "s · " +
                                  (mc.foodMode == FoodMode::Special ? "Mồi đặc biệt" : "Mồi mặc định") + ")");
    auto diffStr = [](Difficulty d) {
        return d == Difficulty::Easy ? "Dễ" : (d == Difficulty::Medium ? "Trung bình" : "Khó");
    };
    auto sizeStr = [](MapSize s) {
        return s == MapSize::Small ? "Nhỏ" : (s == MapSize::Medium ? "Vừa" : "Lớn");
    };
    std::string summary = timeDesc + "  |  Rắn: " + diffStr(mc.snakeLevel) +
                          "  |  Map: " + sizeStr(mc.mapSize) + " (" + diffStr(mc.mapLevel) + ")";
    sf::FloatRect sumRect{{x, pCardY + 154.0f}, {innerW, 56.0f}};
    drawRoundedRect(target, sumRect, 12.0f, theme::BgInput, theme::BorderSubtle, 1.0f);
    text_.draw(target, summary, {x + innerW * 0.5f, sumRect.position.y + 18.0f}, 14, theme::TextSecondary, true, TextAlign::Center);

    // Start button
    if (snap.role == P2PRole::Host) {
        if (drawButton(target, text_, {{x + (innerW - 300.0f) * 0.5f, card.position.y + card.size.y - 84.0f}, {300.0f, 54.0f}},
                       "Bắt đầu trận đấu", {ButtonStyle::Variant::Primary, IconType::Play, true, 17},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                       snap.opponentConnected && !showLobbySettingsModal_ && !showExitConfirmModal_)) {
            sound_.playClick();
            p2p_.startMatch(snap.lobbyConfig);
        }
    } else {
        text_.draw(target, "Đang chờ chủ phòng bấm Bắt đầu trận đấu...",
                   {x + innerW * 0.5f, card.position.y + card.size.y - 68.0f}, 16, theme::TextSecondary, true, TextAlign::Center);
    }

    // In-game Lobby Settings Modal
    if (showLobbySettingsModal_) {
        sf::RectangleShape dim({theme::kWindowW, theme::kWindowH});
        dim.setFillColor(sf::Color(5, 10, 20, 200));
        target.draw(dim);

        sf::FloatRect dlg{{(theme::kWindowW - 680.0f) * 0.5f, 80.0f}, {680.0f, 540.0f}};
        drawRoundedRect(target, dlg, 16.0f, theme::BgSurface, theme::Emerald, 1.6f);
        float dx = dlg.position.x + 28.0f;
        float dw = dlg.size.x - 56.0f;
        float dy = dlg.position.y + 22.0f;
        bool isHost = (snap.role == P2PRole::Host);

        text_.draw(target, isHost ? "Cài đặt trận đấu 2P" : "Cài đặt trận đấu (Chỉ chủ phòng chỉnh)",
                   {dx, dy}, 20, theme::TextPrimary, true);

        auto toggleRow = [&](float ry, const char* lbl, const std::vector<std::string>& opts, int cur, auto onPick) {
            text_.draw(target, lbl, {dx, ry + 8.0f}, 14, theme::TextSecondary, false);
            float optW = 132.0f;
            float ox = dx + dw - opts.size() * (optW + 8.0f) + 8.0f;
            for (size_t i = 0; i < opts.size(); ++i) {
                ButtonStyle::Variant v = (static_cast<int>(i) == cur) ? ButtonStyle::Variant::Primary : ButtonStyle::Variant::Ghost;
                if (drawButton(target, text_, {{ox + i * (optW + 8.0f), ry}, {optW, 38.0f}}, opts[i],
                               {v, IconType::None, true, 13}, nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, isHost)) {
                    onPick(static_cast<int>(i));
                }
            }
        };

        toggleRow(dy + 46.0f, "Chế độ thời gian", {"Không giới hạn", "Có thời gian"},
                  lobbyDraftConfig_.timeMode == TimeMode::Timed ? 1 : 0,
                  [&](int idx) { lobbyDraftConfig_.timeMode = idx == 1 ? TimeMode::Timed : TimeMode::Untimed; });

        if (lobbyDraftConfig_.timeMode == TimeMode::Timed) {
            toggleRow(dy + 96.0f, "Nguồn thời gian", {"Theo Level", "Custom mm:ss"},
                      lobbyDraftConfig_.timeSource == TimeSource::Custom ? 1 : 0,
                      [&](int idx) { lobbyDraftConfig_.timeSource = idx == 1 ? TimeSource::Custom : TimeSource::ByLevel; });
            if (lobbyDraftConfig_.timeSource == TimeSource::Custom) {
                text_.draw(target, "Phút : Giây (max 99:99)", {dx, dy + 150.0f}, 14, theme::TextSecondary, false);
                drawTextInput(target, text_, {{dx + dw - 180.0f, dy + 144.0f}, {80.0f, 36.0f}}, lobbyMinInput_, "mm",
                              mousePos_, mousePressedEdge_, dt);
                drawTextInput(target, text_, {{dx + dw - 86.0f, dy + 144.0f}, {80.0f, 36.0f}}, lobbySecInput_, "ss",
                              mousePos_, mousePressedEdge_, dt);
            }
            toggleRow(dy + 194.0f, "Loại thức ăn", {"Mồi mặc định", "Mồi đặc biệt"},
                      lobbyDraftConfig_.foodMode == FoodMode::Special ? 1 : 0,
                      [&](int idx) { lobbyDraftConfig_.foodMode = idx == 1 ? FoodMode::Special : FoodMode::Normal; });
        }

        toggleRow(dy + 252.0f, "Level Snake", {"Dễ", "Trung bình", "Khó"},
                  static_cast<int>(lobbyDraftConfig_.snakeLevel),
                  [&](int idx) { lobbyDraftConfig_.snakeLevel = static_cast<Difficulty>(idx); });

        toggleRow(dy + 306.0f, "Diện tích Map", {"Nhỏ", "Trung bình", "Lớn"},
                  static_cast<int>(lobbyDraftConfig_.mapSize),
                  [&](int idx) { lobbyDraftConfig_.mapSize = static_cast<MapSize>(idx); });

        toggleRow(dy + 360.0f, "Level của Map", {"Nhỏ (Dễ)", "Trung bình", "Lớn (Khó)"},
                  static_cast<int>(lobbyDraftConfig_.mapLevel),
                  [&](int idx) { lobbyDraftConfig_.mapLevel = static_cast<Difficulty>(idx); });

        if (drawButton(target, text_, {{dx, dlg.position.y + dlg.size.y - 64.0f}, {160.0f, 44.0f}}, "Đóng",
                       {ButtonStyle::Variant::Secondary, IconType::Close, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            showLobbySettingsModal_ = false;
        }
        if (isHost && drawButton(target, text_, {{dx + dw - 190.0f, dlg.position.y + dlg.size.y - 64.0f}, {190.0f, 44.0f}}, "Lưu & Đồng bộ",
                                 {ButtonStyle::Variant::Primary, IconType::Check, true, 15},
                                 nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            if (lobbyDraftConfig_.timeSource == TimeSource::Custom) {
                int m = lobbyMinInput_.value.empty() ? 2 : std::stoi(lobbyMinInput_.value);
                int s = lobbySecInput_.value.empty() ? 0 : std::stoi(lobbySecInput_.value);
                lobbyDraftConfig_.customMinutes = std::clamp(m, 0, 99);
                lobbyDraftConfig_.customSeconds = std::clamp(s, 0, 99);
            }
            p2p_.updateLobbyConfig(lobbyDraftConfig_);
            showLobbySettingsModal_ = false;
        }
    }

    // Exit Confirmation Dialog
    if (showExitConfirmModal_) {
        sf::RectangleShape dim({theme::kWindowW, theme::kWindowH});
        dim.setFillColor(sf::Color(5, 10, 20, 205));
        target.draw(dim);

        sf::FloatRect dlg{{(theme::kWindowW - 440.0f) * 0.5f, 220.0f}, {440.0f, 210.0f}};
        drawRoundedRect(target, dlg, 16.0f, theme::BgSurface, theme::Rose, 1.6f);
        text_.draw(target, "Bạn có xác nhận muốn thoát không?",
                   {dlg.position.x + 220.0f, dlg.position.y + 48.0f}, 18, theme::TextPrimary, true, TextAlign::Center);
        if (drawButton(target, text_, {{dlg.position.x + 40.0f, dlg.position.y + 132.0f}, {165.0f, 46.0f}}, "Không",
                       {ButtonStyle::Variant::Secondary, IconType::Close, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            showExitConfirmModal_ = false;
        }
        if (drawButton(target, text_, {{dlg.position.x + 235.0f, dlg.position.y + 132.0f}, {165.0f, 46.0f}}, "Có",
                       {ButtonStyle::Variant::Danger, IconType::Exit, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            showExitConfirmModal_ = false;
            p2p_.leaveRoom();
            switchScreen(Screen::MultiMenu);
        }
    }
}

} // namespace snake::ui
