#include "UI/App.hpp"
#include "Core/I18n.hpp"
#include "Core/Utf8Utils.hpp"
#include "UI/Theme.hpp"
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Window/Clipboard.hpp>
#include <algorithm>
#include <cstdlib>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace snake::ui {

namespace {

sf::FloatRect centeredPanelRect(float w, float h, float topY = 126.0f) {
    return {{(theme::kWindowW - w) * 0.5f, topY}, {w, h}};
}

void openUrlCrossPlatform(const char* url) {
#ifdef _WIN32
    ShellExecuteA(nullptr, "open", url, nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    std::string cmd = std::string("open \"") + url + "\" >/dev/null 2>&1 &";
    std::system(cmd.c_str());
#else
    std::string cmd = std::string("xdg-open \"") + url + "\" >/dev/null 2>&1 &";
    std::system(cmd.c_str());
#endif
}

std::vector<std::string> wrapTextLines(const TextRenderer& trnd,
                                       const std::string& text,
                                       unsigned int fontSize,
                                       float maxWidth) {
    std::vector<std::string> lines;
    std::istringstream iss(text);
    std::string word;
    std::string cur;
    while (iss >> word) {
        std::string cand = cur.empty() ? word : (cur + " " + word);
        if (trnd.measureWidth(cand, fontSize, false) <= maxWidth) {
            cur = std::move(cand);
        } else {
            if (!cur.empty()) {
                lines.push_back(std::move(cur));
            }
            cur = std::move(word);
        }
    }
    if (!cur.empty()) lines.push_back(std::move(cur));
    if (lines.empty()) lines.push_back("");
    return lines;
}

} // namespace

void App::renderMainMenu(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(440.0f, 360.0f, 150.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float bx = card.position.x + 28.0f;
    float bw = card.size.x - 56.0f;
    float by = card.position.y + 32.0f;

    if (drawButton(target, text_, {{bx, by}, {bw, 56.0f}}, tr("menu.start"),
                   {ButtonStyle::Variant::Primary, IconType::Play, false, 18},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        if (validateIngameName(settings_.ingameName).valid) {
            switchScreen(Screen::ModeSelect);
        } else {
            enterNameFromStartup_ = false;
            firstTimeNameInput_.value.clear();
            firstTimeNameInput_.focused = true;
            firstTimeNameError_.clear();
            switchScreen(Screen::EnterName);
        }
    }

    if (drawButton(target, text_, {{bx, by + 74.0f}, {bw, 54.0f}}, tr("menu.settings"),
                   {ButtonStyle::Variant::Secondary, IconType::Settings, false, 16},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        nameInput_.setValue(settings_.ingameName);
        nameError_.clear();
        switchScreen(Screen::Settings);
    }

    if (drawButton(target, text_, {{bx, by + 144.0f}, {bw, 54.0f}}, tr("menu.about"),
                   {ButtonStyle::Variant::Secondary, IconType::Info, false, 16},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        switchScreen(Screen::About);
    }

    if (drawButton(target, text_, {{bx, by + 224.0f}, {bw, 50.0f}}, tr("menu.quit"),
                   {ButtonStyle::Variant::Danger, IconType::Exit, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        shouldQuit_ = true;
    }

    if (validateIngameName(settings_.ingameName).valid) {
        std::string greeting = trFmt("menu.player_greeting", {settings_.ingameName});
        text_.draw(target, greeting, {theme::kWindowW * 0.5f, card.position.y + card.size.y + 18.0f},
                   14, theme::TextSecondary, false, TextAlign::Center);
    }
}

void App::renderAbout(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(640.0f, 386.0f, 148.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 30.0f;
    float y = card.position.y + 26.0f;
    float innerW = card.size.x - 60.0f;
    text_.draw(target, tr("about.title"), {x, y}, 22, theme::TextPrimary, true);

    auto drawInfoRow = [&](float ry, const std::string& k, const std::string& v, sf::Color valCol) {
        sf::FloatRect row{{x, ry}, {innerW, 44.0f}};
        drawRoundedRect(target, row, 10.0f, theme::BgInput, theme::BorderSubtle, 1.0f);
        text_.draw(target, k, {row.position.x + 14.0f, ry + 11.0f}, 14, theme::TextSecondary, false);
        text_.draw(target, v, {row.position.x + row.size.x - 14.0f, ry + 11.0f}, 15, valCol, true, TextAlign::Right);
    };

    drawInfoRow(y + 48.0f, tr("about.version"), std::string("v") + kAppVersion, theme::EmeraldBright);
    drawInfoRow(y + 102.0f, tr("about.author"), kAppAuthor, theme::TextPrimary);

    sf::FloatRect ghRow{{x, y + 156.0f}, {innerW, 44.0f}};
    bool ghHov = ghRow.contains(mousePos_);
    drawRoundedRect(target, ghRow, 10.0f, theme::BgInput, ghHov ? theme::Sky : theme::BorderSubtle, 1.2f);
    text_.draw(target, tr("about.github"), {ghRow.position.x + 14.0f, ghRow.position.y + 11.0f}, 14, theme::TextSecondary, false);
    text_.draw(target, kGithubProfileUrl, {ghRow.position.x + ghRow.size.x - 14.0f, ghRow.position.y + 11.0f},
               14, theme::Sky, true, TextAlign::Right);
    if (ghHov && mousePressedEdge_) {
        sf::Clipboard::setString(kGithubProfileUrl);
        toastText_ = tr("about.copied");
        toastTimer_ = 2.0f;
        openUrlCrossPlatform(kGithubProfileUrl);
    }

    auto upd = updateChecker_.snapshot();
    float btnY = card.position.y + card.size.y - 74.0f;

    if (drawButton(target, text_, {{x, btnY}, {122.0f, 46.0f}}, tr("common.back"),
                   {ButtonStyle::Variant::Secondary, IconType::Back, false, 14},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        switchScreen(Screen::MainMenu);
    }

    if (drawButton(target, text_, {{x + 134.0f, btnY}, {204.0f, 46.0f}}, tr("about.version_history"),
                   {ButtonStyle::Variant::Secondary, IconType::Info, false, 14},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        versionHistoryScrollY_ = 0.0f;
        showVersionHistoryModal_ = true;
    }

    std::string updLabel = upd.updateAvailable
                               ? tr("about.update_available_btn")
                               : (upd.checking ? tr("about.checking") : tr("about.check_update"));
    ButtonStyle::Variant updVar = upd.updateAvailable ? ButtonStyle::Variant::Primary : ButtonStyle::Variant::Secondary;
    IconType updIcon = upd.updateAvailable ? IconType::Zap : IconType::Check;

    if (drawButton(target, text_, {{x + 350.0f, btnY}, {innerW - 350.0f, 46.0f}}, updLabel,
                   {updVar, updIcon, false, 14},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, !upd.checking)) {
        sound_.playClick();
        if (upd.updateAvailable) {
            showUpdateModal_ = true;
        } else {
            manualCheckPendingToast_ = true;
            updateChecker_.startCheckAsync(opts_.updateUrl);
        }
    }
}

void App::renderVersionHistoryModal(sf::RenderTarget& target, float dt) {
    sf::RectangleShape dim({theme::kWindowW * 1.8f, theme::kWindowH * 1.8f});
    dim.setPosition({-400.0f, -200.0f});
    dim.setFillColor(sf::Color(4, 8, 18, 200));
    target.draw(dim);

    sf::FloatRect modal{{180.0f, 84.0f}, {760.0f, 532.0f}};
    drawRoundedRect(target, modal, 18.0f, theme::BgSurface, theme::Emerald, 1.5f);

    float mx = modal.position.x + 28.0f;
    float my = modal.position.y + 22.0f;
    float mw = modal.size.x - 56.0f;
    text_.draw(target, tr("about.history_title"), {mx, my}, 22, theme::TextPrimary, true);
    text_.draw(target, tr("about.scroll_hint"), {mx, my + 28.0f}, 12, theme::TextSecondary, false);

    sf::FloatRect viewportRect{{mx, my + 54.0f}, {mw, 368.0f}};
    drawRoundedRect(target, viewportRect, 12.0f, theme::BgInput, theme::BorderSubtle, 1.1f);

    const unsigned int texW = static_cast<unsigned int>(viewportRect.size.x);
    const unsigned int texH = static_cast<unsigned int>(viewportRect.size.y);
    if (versionListTarget_.getSize().x != texW || versionListTarget_.getSize().y != texH) {
        (void)versionListTarget_.resize({texW, texH});
    }

    auto entries = loadVersionHistory(opts_.assetsDir, settings_.language);

    // Measure total content height first for scrollbar clamping
    float totalH = 14.0f;
    struct PreparedEntry {
        const VersionEntry* entry;
        float boxHeight;
        std::vector<std::vector<std::string>> wrappedNotes;
    };
    std::vector<PreparedEntry> prepared;
    prepared.reserve(entries.size());
    float noteMaxW = viewportRect.size.x - 68.0f;

    for (const auto& e : entries) {
        PreparedEntry pe;
        pe.entry = &e;
        float eh = 50.0f;
        for (const auto& n : e.notes) {
            auto lines = wrapTextLines(text_, "• " + n, 13, noteMaxW);
            eh += static_cast<float>(lines.size()) * 20.0f + 4.0f;
            pe.wrappedNotes.push_back(std::move(lines));
        }
        eh += 10.0f;
        pe.boxHeight = eh;
        totalH += eh + 14.0f;
        prepared.push_back(std::move(pe));
    }

    versionHistoryMaxScrollY_ = std::max(0.0f, totalH - viewportRect.size.y);
    if (viewportRect.contains(mousePos_) && wheelDeltaAccum_ != 0.0f) {
        versionHistoryScrollY_ -= wheelDeltaAccum_ * 42.0f;
    }
    versionHistoryScrollY_ = std::clamp(versionHistoryScrollY_, 0.0f, versionHistoryMaxScrollY_);

    // Render scrollable cards into clipped RenderTexture
    versionListTarget_.clear(theme::BgInput);
    float curY = 14.0f - versionHistoryScrollY_;
    for (const auto& pe : prepared) {
        float cardW = viewportRect.size.x - 32.0f;
        bool isCur = (pe.entry->version == kAppVersion);
        sf::FloatRect eCard{{12.0f, curY}, {cardW, pe.boxHeight}};
        if (eCard.position.y + eCard.size.y >= 0.0f && eCard.position.y <= viewportRect.size.y) {
            drawRoundedRect(versionListTarget_, eCard, 10.0f, theme::BgSurface,
                            isCur ? theme::Emerald : theme::BorderSubtle, isCur ? 1.3f : 1.0f);
            text_.draw(versionListTarget_, pe.entry->title, {26.0f, curY + 12.0f}, 15,
                       isCur ? theme::EmeraldBright : theme::TextPrimary, true);
            if (!pe.entry->date.empty()) {
                text_.draw(versionListTarget_, pe.entry->date, {cardW - 4.0f, curY + 14.0f}, 12,
                           theme::TextMuted, false, TextAlign::Right);
            }
            float ny = curY + 42.0f;
            for (const auto& lines : pe.wrappedNotes) {
                for (const auto& ln : lines) {
                    text_.draw(versionListTarget_, ln, {28.0f, ny}, 13, theme::TextSecondary, false);
                    ny += 20.0f;
                }
                ny += 4.0f;
            }
        }
        curY += pe.boxHeight + 14.0f;
    }
    versionListTarget_.display();

    sf::Sprite listSprite(versionListTarget_.getTexture());
    listSprite.setPosition(viewportRect.position);
    target.draw(listSprite);

    // Draw interactive scrollbar track & thumb
    if (versionHistoryMaxScrollY_ > 0.0f) {
        sf::FloatRect track{{viewportRect.position.x + viewportRect.size.x - 12.0f, viewportRect.position.y + 8.0f},
                            {6.0f, viewportRect.size.y - 16.0f}};
        drawRoundedRect(target, track, 3.0f, sf::Color(30, 41, 59));
        float ratio = viewportRect.size.y / totalH;
        float thumbH = std::max(28.0f, track.size.y * ratio);
        float scrollFrac = versionHistoryScrollY_ / versionHistoryMaxScrollY_;
        float thumbY = track.position.y + (track.size.y - thumbH) * scrollFrac;
        sf::FloatRect thumb{{track.position.x, thumbY}, {track.size.x, thumbH}};
        drawRoundedRect(target, thumb, 3.0f, theme::Emerald);

        if (mouseDown_ && sf::FloatRect{{track.position.x - 8.0f, track.position.y},
                                        {track.size.x + 16.0f, track.size.y}}.contains(mousePos_)) {
            float rel = std::clamp((mousePos_.y - track.position.y - thumbH * 0.5f) /
                                       std::max(1.0f, track.size.y - thumbH),
                                   0.0f, 1.0f);
            versionHistoryScrollY_ = rel * versionHistoryMaxScrollY_;
        }
    }

    float footY = modal.position.y + modal.size.y - 62.0f;
    if (drawButton(target, text_, {{mx, footY}, {84.0f, 40.0f}}, "▲",
                   {ButtonStyle::Variant::Secondary, IconType::None, true, 14},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   versionHistoryScrollY_ > 0.0f)) {
        versionHistoryScrollY_ = std::max(0.0f, versionHistoryScrollY_ - 72.0f);
    }
    if (drawButton(target, text_, {{mx + 94.0f, footY}, {84.0f, 40.0f}}, "▼",
                   {ButtonStyle::Variant::Secondary, IconType::None, true, 14},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   versionHistoryScrollY_ < versionHistoryMaxScrollY_)) {
        versionHistoryScrollY_ = std::min(versionHistoryMaxScrollY_, versionHistoryScrollY_ + 72.0f);
    }

    if (drawButton(target, text_, {{mx + mw - 140.0f, footY}, {140.0f, 40.0f}}, tr("common.close"),
                   {ButtonStyle::Variant::Primary, IconType::Close, false, 14},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        showVersionHistoryModal_ = false;
    }
}

void App::renderUpdateModal(sf::RenderTarget& target, float dt) {
    auto upd = updateChecker_.snapshot();
    sf::RectangleShape dim({theme::kWindowW * 1.8f, theme::kWindowH * 1.8f});
    dim.setPosition({-400.0f, -200.0f});
    dim.setFillColor(sf::Color(4, 8, 18, 200));
    target.draw(dim);

    sf::FloatRect modal{{270.0f, 195.0f}, {580.0f, 300.0f}};
    drawRoundedRect(target, modal, 18.0f, theme::BgSurface, theme::EmeraldBright, 1.5f);

    float mx = modal.position.x + 28.0f;
    float my = modal.position.y + 26.0f;
    float mw = modal.size.x - 56.0f;

    drawIcon(target, IconType::Zap, {mx + 14.0f, my + 14.0f}, 24.0f, theme::EmeraldBright);
    text_.draw(target, tr("update.dialog_title"), {mx + 34.0f, my}, 22, theme::TextPrimary, true);

    std::string body = trFmt("update.dialog_body",
                             {upd.latestVersion.empty() ? "latest" : upd.latestVersion,
                              std::string("v") + kAppVersion});
    auto bodyLines = wrapTextLines(text_, body, 15, mw);
    float ly = my + 48.0f;
    for (const auto& ln : bodyLines) {
        text_.draw(target, ln, {mx, ly}, 15, theme::TextPrimary, false);
        ly += 24.0f;
    }

    if (!upd.releaseNotes.empty()) {
        std::string preview = upd.releaseNotes;
        std::replace(preview.begin(), preview.end(), '\n', ' ');
        auto noteLines = wrapTextLines(text_, preview, 13, mw);
        float ny = ly + 10.0f;
        for (size_t i = 0; i < noteLines.size() && i < 3; ++i) {
            text_.draw(target, noteLines[i], {mx, ny}, 13, theme::TextSecondary, false);
            ny += 20.0f;
        }
    } else if (!upd.releaseName.empty()) {
        text_.draw(target, upd.releaseName, {mx, ly + 10.0f}, 13, theme::TextSecondary, false);
    }

    float footY = modal.position.y + modal.size.y - 68.0f;
    if (drawButton(target, text_, {{mx, footY}, {180.0f, 44.0f}}, tr("update.later"),
                   {ButtonStyle::Variant::Secondary, IconType::Close, false, 14},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        showUpdateModal_ = false;
    }

    if (drawButton(target, text_, {{mx + mw - 220.0f, footY}, {220.0f, 44.0f}}, tr("update.now"),
                   {ButtonStyle::Variant::Primary, IconType::Zap, false, 14},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        std::string url = upd.releaseUrl.empty() ? kGithubReleasesUrl : upd.releaseUrl;
        sf::Clipboard::setString(url);
        openUrlCrossPlatform(url.c_str());
        toastText_ = trFmt("update.opened", {upd.latestVersion});
        toastTimer_ = 2.5f;
        showUpdateModal_ = false;
    }
}

void App::renderSettings(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(860.0f, 520.0f, 130.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 28.0f;
    float y = card.position.y + 22.0f;
    float innerW = card.size.x - 56.0f;

    text_.draw(target, tr("settings.title"), {x, y}, 22, theme::TextPrimary, true);

    const std::string tabLabels[4] = {
        tr("settings.tab.profile"), tr("settings.tab.display"),
        tr("settings.tab.colors"), tr("settings.tab.controls")};
    const IconType tabIcons[4] = {IconType::Volume, IconType::Grid, IconType::Palette, IconType::Keyboard};
    float tabW = (innerW - 24.0f) / 4.0f;
    for (int t = 0; t < 4; ++t) {
        sf::FloatRect trRect{{x + t * (tabW + 8.0f), y + 40.0f}, {tabW, 42.0f}};
        ButtonStyle::Variant var = (settingsTab_ == t) ? ButtonStyle::Variant::Primary : ButtonStyle::Variant::Ghost;
        if (drawButton(target, text_, trRect, tabLabels[t], {var, tabIcons[t], false, 14},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            sound_.playClick();
            settingsTab_ = t;
            fpsDrop_.open = scorePosDrop_.open = foodShapeDrop_.open = langDrop_.open = false;
            for (auto& d : colorDrops_) d.open = false;
        }
    }

    float cy = y + 102.0f;

    if (settingsTab_ == 0) {
        text_.draw(target, tr("settings.name_hint"), {x, cy}, 14, theme::TextSecondary, false);
        sf::FloatRect nameRect{{x, cy + 26.0f}, {innerW, 44.0f}};
        drawTextInput(target, text_, nameRect, nameInput_, tr("settings.name_placeholder"),
                      mousePos_, mousePressedEdge_, mouseDown_, dt, !nameError_.empty());
        if (!nameError_.empty()) {
            text_.draw(target, nameError_, {x, cy + 75.0f}, 13, theme::Rose, false);
        } else if (!settings_.ingameName.empty()) {
            text_.draw(target, trFmt("settings.name_saved", {settings_.ingameName}),
                       {x, cy + 75.0f}, 13, theme::EmeraldBright, false);
        }

        struct VolItem { std::string label; int* val; int idx; };
        VolItem vols[4] = {
            {tr("settings.vol.music"), &settings_.musicVolume, 0},
            {tr("settings.vol.move"), &settings_.moveVolume, 1},
            {tr("settings.vol.eat"), &settings_.eatVolume, 2},
            {tr("settings.vol.crash"), &settings_.crashVolume, 3},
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
        sf::FloatRect r1{{x + 380.0f, cy + 8.0f}, {innerW - 380.0f, 40.0f}};
        sf::FloatRect r2{{x + 380.0f, cy + 72.0f}, {innerW - 380.0f, 40.0f}};
        sf::FloatRect r3{{x + 380.0f, cy + 136.0f}, {innerW - 380.0f, 40.0f}};
        sf::FloatRect r4{{x + 380.0f, cy + 200.0f}, {innerW - 380.0f, 40.0f}};

        text_.draw(target, tr("settings.fps"), {x, cy + 17.0f}, 15, theme::TextPrimary, false);
        drawDropdownHeader(target, text_, r1, settings_.targetFps == 60 ? tr("settings.fps.60") : tr("settings.fps.30"),
                           fpsDrop_, mousePos_, mousePressedEdge_);

        text_.draw(target, tr("settings.score_pos"), {x, cy + 81.0f}, 15, theme::TextPrimary, false);
        drawDropdownHeader(target, text_, r2,
                           settings_.scorePosition == ScorePosition::TopLeft ? tr("settings.score_pos.left") : tr("settings.score_pos.right"),
                           scorePosDrop_, mousePos_, mousePressedEdge_);

        text_.draw(target, tr("settings.food_shape"), {x, cy + 145.0f}, 15, theme::TextPrimary, false);
        drawDropdownHeader(target, text_, r3,
                           settings_.foodShape == FoodShape::Square ? tr("settings.food_shape.square") : tr("settings.food_shape.circle"),
                           foodShapeDrop_, mousePos_, mousePressedEdge_);

        const auto& langs = I18n::instance().availableLanguages();
        std::vector<std::string> langNames;
        int curLangIdx = 0;
        for (size_t i = 0; i < langs.size(); ++i) {
            langNames.push_back(langs[i].displayName);
            if (langs[i].code == settings_.language) curLangIdx = static_cast<int>(i);
        }
        text_.draw(target, tr("settings.language"), {x, cy + 209.0f}, 15, theme::TextPrimary, false);
        drawDropdownHeader(target, text_, r4, langNames.empty() ? "Tiếng Việt" : langNames[curLangIdx],
                           langDrop_, mousePos_, mousePressedEdge_);

        // Render dropdown popups in reverse vertical order so lower dropdowns stay readable
        int langPick = drawDropdownPopup(target, text_, r4, langNames, curLangIdx, langDrop_, mousePos_, mousePressedEdge_);
        if (langPick >= 0 && langPick < static_cast<int>(langs.size())) {
            settings_.language = langs[langPick].code;
            I18n::instance().setLanguage(settings_.language);
            settings_.keyLeft.label = keyCodeToShortLabel(settings_.keyLeft.keyCode);
            settings_.keyRight.label = keyCodeToShortLabel(settings_.keyRight.keyCode);
            settings_.keyUp.label = keyCodeToShortLabel(settings_.keyUp.keyCode);
            settings_.keyDown.label = keyCodeToShortLabel(settings_.keyDown.keyCode);
            saveSettingsNow();
        }
        int shapePick = drawDropdownPopup(target, text_, r3,
                                          {tr("settings.food_shape.circle"), tr("settings.food_shape.square")},
                                          settings_.foodShape == FoodShape::Square ? 1 : 0,
                                          foodShapeDrop_, mousePos_, mousePressedEdge_);
        if (shapePick >= 0) {
            settings_.foodShape = (shapePick == 1) ? FoodShape::Square : FoodShape::Circle;
            saveSettingsNow();
        }
        int posPick = drawDropdownPopup(target, text_, r2,
                                        {tr("settings.score_pos.right"), tr("settings.score_pos.left")},
                                        settings_.scorePosition == ScorePosition::TopLeft ? 1 : 0,
                                        scorePosDrop_, mousePos_, mousePressedEdge_);
        if (posPick >= 0) {
            settings_.scorePosition = (posPick == 1) ? ScorePosition::TopLeft : ScorePosition::TopRight;
            saveSettingsNow();
        }
        int fpsPick = drawDropdownPopup(target, text_, r1,
                                        {tr("settings.fps.30"), tr("settings.fps.60")},
                                        settings_.targetFps == 60 ? 1 : 0, fpsDrop_, mousePos_, mousePressedEdge_);
        if (fpsPick >= 0) {
            settings_.targetFps = (fpsPick == 1) ? 60 : 30;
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
        const std::string rowLabels[5] = {
            tr("settings.color.snake"), tr("settings.color.wall"),
            tr("settings.color.food"), tr("settings.color.score"), tr("settings.color.timer")};
        ColorRGBA* targets[5] = {
            &settings_.snakeColor, &settings_.wallColor, &settings_.foodColor,
            &settings_.scoreColor, &settings_.timerColor};

        sf::FloatRect dropRects[5];
        for (int i = 0; i < 5; ++i) {
            float ry = cy + i * 62.0f;
            text_.draw(target, rowLabels[i], {x, ry + 10.0f}, 15, theme::TextPrimary, false);

            float swX = x + 195.0f;
            for (size_t p = 0; p < presets.size(); ++p) {
                sf::FloatRect swRect{{swX + p * 28.0f, ry + 8.0f}, {22.0f, 22.0f}};
                bool sel = (*targets[i] == presets[p].color);
                drawRoundedRect(target, swRect, 5.0f, toSf(presets[p].color),
                                sel ? sf::Color::White : theme::BorderSubtle, sel ? 2.2f : 1.0f);
                if (swRect.contains(mousePos_) && mousePressedEdge_) {
                    *targets[i] = presets[p].color;
                    colorHexInputs_[i].setValue(targets[i]->toHex());
                    saveSettingsNow();
                }
            }

            dropRects[i] = {{x + 468.0f, ry + 2.0f}, {180.0f, 36.0f}};
            std::string selName = tr("settings.color.custom");
            for (const auto& p : presets) {
                if (*targets[i] == p.color) { selName = p.name; break; }
            }
            drawDropdownHeader(target, text_, dropRects[i], selName, colorDrops_[i],
                               mousePos_, mousePressedEdge_, toSf(*targets[i]));

            sf::FloatRect hexRect{{x + 662.0f, ry + 2.0f}, {116.0f, 36.0f}};
            ColorRGBA tmp;
            bool hexInvalid = !ColorRGBA::fromHex(colorHexInputs_[i].value, tmp);
            drawTextInput(target, text_, hexRect, colorHexInputs_[i], "#RRGGBB",
                          mousePos_, mousePressedEdge_, mouseDown_, dt, hexInvalid);
        }

        for (int i = 4; i >= 0; --i) {
            int curIdx = -1;
            for (size_t p = 0; p < presets.size(); ++p) {
                if (*targets[i] == presets[p].color) { curIdx = static_cast<int>(p); break; }
            }
            int pick = drawDropdownPopup(target, text_, dropRects[i], presetNames, curIdx,
                                         colorDrops_[i], mousePos_, mousePressedEdge_, &presetSfColors);
            if (pick >= 0) {
                *targets[i] = presets[pick].color;
                colorHexInputs_[i].setValue(targets[i]->toHex());
                saveSettingsNow();
            }
        }
    } else if (settingsTab_ == 3) {
        const std::string labels[4] = {
            tr("settings.key.left"), tr("settings.key.right"),
            tr("settings.key.up"), tr("settings.key.down")};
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

    if (drawButton(target, text_, {{x, card.position.y + card.size.y - 62.0f}, {160.0f, 44.0f}}, tr("common.back"),
                   {ButtonStyle::Variant::Secondary, IconType::Back, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, activeKeybindTarget_ < 0)) {
        sound_.playClick();
        switchScreen(Screen::MainMenu);
    }

    if (activeKeybindTarget_ >= 0) {
        sf::RectangleShape dim({theme::kWindowW * 2.0f, theme::kWindowH * 2.0f});
        dim.setPosition({-theme::kWindowW * 0.5f, -theme::kWindowH * 0.5f});
        dim.setFillColor(sf::Color(5, 10, 20, 200));
        target.draw(dim);

        sf::FloatRect dlg{{(theme::kWindowW - 440.0f) * 0.5f, 200.0f}, {440.0f, 260.0f}};
        drawRoundedRect(target, dlg, 16.0f, theme::BgSurface, theme::Emerald, 1.8f);
        text_.draw(target, tr("settings.keybind.title"), {dlg.position.x + 220.0f, dlg.position.y + 24.0f},
                   20, theme::TextPrimary, true, TextAlign::Center);
        text_.draw(target, tr("settings.keybind.prompt"),
                   {dlg.position.x + 220.0f, dlg.position.y + 58.0f},
                   14, theme::TextSecondary, false, TextAlign::Center);

        sf::FloatRect keyBox{{dlg.position.x + 60.0f, dlg.position.y + 98.0f}, {320.0f, 64.0f}};
        drawRoundedRect(target, keyBox, 12.0f, theme::BgInput, theme::EmeraldBright, 1.5f);
        text_.draw(target, capturedKeyLabel_, {keyBox.position.x + 160.0f, keyBox.position.y + 18.0f},
                   22, theme::EmeraldBright, true, TextAlign::Center);

        if (drawButton(target, text_, {{dlg.position.x + 36.0f, dlg.position.y + 190.0f}, {172.0f, 44.0f}}, tr("common.cancel"),
                       {ButtonStyle::Variant::Secondary, IconType::Close, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            activeKeybindTarget_ = -1;
        }
        if (drawButton(target, text_, {{dlg.position.x + 232.0f, dlg.position.y + 190.0f}, {172.0f, 44.0f}}, tr("common.confirm"),
                       {ButtonStyle::Variant::Primary, IconType::Check, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            KeyBinding* kbs[4] = {&settings_.keyLeft, &settings_.keyRight, &settings_.keyUp, &settings_.keyDown};
            KeyBinding prev = *kbs[activeKeybindTarget_];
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
    text_.draw(target, tr("enter_name.title"), {x, card.position.y + 26.0f}, 22, theme::TextPrimary, true);
    text_.draw(target, tr("enter_name.desc"), {x, card.position.y + 60.0f}, 13, theme::TextSecondary, false);

    drawTextInput(target, text_, {{x, card.position.y + 96.0f}, {w, 46.0f}}, firstTimeNameInput_,
                  tr("enter_name.placeholder"), mousePos_, mousePressedEdge_, mouseDown_, dt, !firstTimeNameError_.empty());
    if (!firstTimeNameError_.empty()) {
        text_.draw(target, firstTimeNameError_, {x, card.position.y + 150.0f}, 13, theme::Rose, false);
    }

    if (!enterNameFromStartup_) {
        if (drawButton(target, text_, {{x, card.position.y + 210.0f}, {150.0f, 46.0f}}, tr("common.back"),
                       {ButtonStyle::Variant::Secondary, IconType::Back, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            switchScreen(Screen::MainMenu);
        }
    }
    float nextBtnW = enterNameFromStartup_ ? w : 190.0f;
    float nextBtnX = enterNameFromStartup_ ? x : (x + w - 190.0f);
    if (drawButton(target, text_, {{nextBtnX, card.position.y + 210.0f}, {nextBtnW, 46.0f}}, tr("common.continue"),
                   {ButtonStyle::Variant::Primary, IconType::Check, enterNameFromStartup_, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        auto vr = validateIngameName(firstTimeNameInput_.value);
        if (vr.valid) {
            settings_.ingameName = firstTimeNameInput_.value;
            nameInput_.setValue(settings_.ingameName);
            saveSettingsNow();
            bool fromStart = enterNameFromStartup_;
            enterNameFromStartup_ = false;
            switchScreen(fromStart ? Screen::MainMenu : Screen::ModeSelect);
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
    text_.draw(target, tr("mode.title"), {x, card.position.y + 26.0f}, 22, theme::TextPrimary, true);

    if (drawButton(target, text_, {{x, card.position.y + 76.0f}, {w, 58.0f}}, tr("mode.1p"),
                   {ButtonStyle::Variant::Primary, IconType::User, false, 17},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        pending1PConfig_ = MatchConfig{};
        switchScreen(Screen::SingleTimeMode);
    }

    if (drawButton(target, text_, {{x, card.position.y + 150.0f}, {w, 58.0f}}, tr("mode.2p"),
                   {ButtonStyle::Variant::Secondary, IconType::Users, false, 17},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        multiError_.clear();
        switchScreen(Screen::MultiMenu);
    }

    if (drawButton(target, text_, {{x, card.position.y + 228.0f}, {150.0f, 44.0f}}, tr("common.back"),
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
        if (drawButton(target, text_, {{x, card.position.y + card.size.y - 66.0f}, {150.0f, 44.0f}}, tr("common.back"),
                       {ButtonStyle::Variant::Ghost, IconType::Back, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            sound_.playClick();
            switchScreen(dest);
        }
    };

    if (screen_ == Screen::SingleTimeMode) {
        text_.draw(target, tr("setup.time.title"), {x, y}, 20, theme::TextPrimary, true);
        if (drawButton(target, text_, {{x, y + 60.0f}, {w, 60.0f}}, tr("setup.time.timed"),
                       {ButtonStyle::Variant::Primary, IconType::Clock, false, 16},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            pending1PConfig_.timeMode = TimeMode::Timed;
            switchScreen(Screen::SingleTimeSource);
        }
        if (drawButton(target, text_, {{x, y + 136.0f}, {w, 60.0f}}, tr("setup.time.untimed"),
                       {ButtonStyle::Variant::Secondary, IconType::Infinity, false, 16},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            pending1PConfig_.timeMode = TimeMode::Untimed;
            switchScreen(Screen::SingleSnakeLevel);
        }
        backBtn(Screen::ModeSelect);
    } else if (screen_ == Screen::SingleTimeSource) {
        text_.draw(target, tr("setup.timesrc.title"), {x, y}, 20, theme::TextPrimary, true);
        if (drawButton(target, text_, {{x, y + 48.0f}, {w, 54.0f}}, tr("setup.timesrc.level"),
                       {ButtonStyle::Variant::Primary, IconType::Zap, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            pending1PConfig_.timeSource = TimeSource::ByLevel;
            switchScreen(Screen::SingleFoodMode);
        }
        text_.draw(target, tr("setup.timesrc.custom_label"), {x, y + 118.0f}, 14, theme::TextSecondary, false);
        drawTextInput(target, text_, {{x, y + 146.0f}, {90.0f, 42.0f}}, customMinInput_, "mm",
                      mousePos_, mousePressedEdge_, mouseDown_, dt);
        text_.draw(target, ":", {x + 98.0f, y + 153.0f}, 20, theme::TextPrimary, true);
        drawTextInput(target, text_, {{x + 114.0f, y + 146.0f}, {90.0f, 42.0f}}, customSecInput_, "ss",
                      mousePos_, mousePressedEdge_, mouseDown_, dt);
        if (drawButton(target, text_, {{x + 220.0f, y + 146.0f}, {w - 220.0f, 42.0f}}, tr("setup.timesrc.custom_btn"),
                       {ButtonStyle::Variant::Secondary, IconType::Clock, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            int m = customMinInput_.value.empty() ? 0 : std::stoi(customMinInput_.value);
            int s = customSecInput_.value.empty() ? 0 : std::stoi(customSecInput_.value);
            if (m > 99 || s > 99 || (m == 0 && s == 0)) {
                customTimeError_ = tr("setup.timesrc.err");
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
        text_.draw(target, tr("setup.food.title"), {x, y}, 20, theme::TextPrimary, true);
        if (drawButton(target, text_, {{x, y + 58.0f}, {w, 60.0f}}, tr("setup.food.normal"),
                       {ButtonStyle::Variant::Secondary, IconType::Check, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            pending1PConfig_.foodMode = FoodMode::Normal;
            switchScreen(Screen::SingleSnakeLevel);
        }
        if (drawButton(target, text_, {{x, y + 134.0f}, {w, 60.0f}}, tr("setup.food.special"),
                       {ButtonStyle::Variant::Primary, IconType::Star, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            pending1PConfig_.foodMode = FoodMode::Special;
            switchScreen(Screen::SingleSnakeLevel);
        }
        backBtn(Screen::SingleTimeSource);
    } else if (screen_ == Screen::SingleSnakeLevel) {
        text_.draw(target, tr("setup.snake.title"), {x, y}, 20, theme::TextPrimary, true);
        const std::string opts[3] = {tr("setup.snake.easy"), tr("setup.snake.med"), tr("setup.snake.hard")};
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
        text_.draw(target, tr("setup.size.title"), {x, y}, 20, theme::TextPrimary, true);
        const std::string opts[3] = {tr("setup.size.small"), tr("setup.size.med"), tr("setup.size.large")};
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
        text_.draw(target, tr("setup.map.title"), {x, y}, 20, theme::TextPrimary, true);
        const std::string opts[3] = {tr("setup.map.easy"), tr("setup.map.med"), tr("setup.map.hard")};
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
    text_.draw(target, tr("multi.title"), {x, card.position.y + 24.0f}, 20, theme::TextPrimary, true);
    text_.draw(target, tr("multi.desc"), {x, card.position.y + 54.0f}, 13, theme::TextSecondary, false);

    if (drawButton(target, text_, {{x, card.position.y + 92.0f}, {w, 58.0f}}, tr("multi.create"),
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

    if (drawButton(target, text_, {{x, card.position.y + 166.0f}, {w, 58.0f}}, tr("multi.join"),
                   {ButtonStyle::Variant::Secondary, IconType::Play, false, 16},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        joinCodeInput_.setValue("");
        joinIpInput_.setValue("");
        joinCodeInput_.focused = true;
        joinIpInput_.focused = false;
        multiError_.clear();
        switchScreen(Screen::MultiJoinCode);
    }

    if (!multiError_.empty()) {
        text_.draw(target, multiError_, {x, card.position.y + 234.0f}, 13, theme::Rose, false);
    }

    if (drawButton(target, text_, {{x, card.position.y + 256.0f}, {150.0f, 44.0f}}, tr("common.back"),
                   {ButtonStyle::Variant::Ghost, IconType::Back, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        switchScreen(Screen::ModeSelect);
    }
}

void App::renderMultiJoinCode(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(540.0f, 350.0f, 150.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 30.0f;
    float w = card.size.x - 60.0f;
    auto snap = p2p_.snapshot();
    bool searching = (snap.status == P2PStatus::Searching);

    text_.draw(target, tr("multi.join_title"), {x, card.position.y + 24.0f}, 22, theme::TextPrimary, true);
    text_.draw(target, tr("multi.join_desc"), {x, card.position.y + 58.0f}, 13, theme::TextSecondary, false);

    drawTextInput(target, text_, {{x, card.position.y + 98.0f}, {w, 48.0f}}, joinCodeInput_,
                  tr("multi.join_placeholder"), mousePos_, mousePressedEdge_, mouseDown_, dt, !multiError_.empty());
    drawTextInput(target, text_, {{x, card.position.y + 158.0f}, {w, 40.0f}}, joinIpInput_,
                  tr("multi.join_ip_placeholder"), mousePos_, mousePressedEdge_, mouseDown_, dt, false);

    if (searching) {
        int secElapsed = (snap.searchElapsedMs + 999) / 1000;
        int secTotal = std::max(1, snap.searchTimeoutMs / 1000);
        text_.draw(target, trFmt("multi.searching_time", {std::to_string(secElapsed), std::to_string(secTotal)}),
                   {x, card.position.y + 206.0f}, 14, theme::Sky, true);
    } else if (!multiError_.empty()) {
        text_.draw(target, multiError_, {x, card.position.y + 202.0f}, 13, theme::Rose, false);
        text_.draw(target, tr("multi.firewall_hint"), {x, card.position.y + 224.0f}, 11, theme::TextMuted, false);
    }

    if (drawButton(target, text_, {{x, card.position.y + 258.0f}, {150.0f, 46.0f}}, tr("common.back"),
                   {ButtonStyle::Variant::Ghost, IconType::Back, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        p2p_.leaveRoom();
        switchScreen(Screen::MultiMenu);
    }

    if (drawButton(target, text_, {{x + w - 200.0f, card.position.y + 258.0f}, {200.0f, 46.0f}}, tr("multi.join_btn"),
                   {ButtonStyle::Variant::Primary, IconType::Check, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   !searching && joinCodeInput_.value.size() == 6)) {
        multiError_.clear();
        p2p_.joinRoom(settings_.ingameName, joinCodeInput_.value, opts_.discoveryPort, joinIpInput_.value);
    }
}

void App::renderMultiLobby(sf::RenderTarget& target, float dt) {
    auto snap = p2p_.snapshot();
    sf::FloatRect card{{80.0f, 44.0f}, {theme::kWindowW - 160.0f, theme::kWindowH - 88.0f}};
    drawRoundedRect(target, card, 20.0f, theme::BgSurface, theme::BorderSubtle, 1.4f);

    float x = card.position.x + 32.0f;
    float y = card.position.y + 28.0f;
    float innerW = card.size.x - 64.0f;

    text_.draw(target, tr("lobby.title"), {x, y}, 26, theme::TextPrimary, true);
    text_.draw(target, trFmt("lobby.code", {snap.roomCode}), {x, y + 36.0f}, 20, theme::EmeraldBright, true);
    if (!snap.localIpSummary.empty()) {
        text_.draw(target, trFmt("lobby.lan_ip", {snap.localIpSummary}), {x, y + 66.0f}, 13, theme::TextSecondary, false);
    }
    if (snap.role == P2PRole::Host && !snap.opponentConnected && p2p_.hostDiscoveryPort() != 0) {
        text_.draw(target, trFmt("lobby.broadcasting", {std::to_string(p2p_.hostDiscoveryPort())}),
                   {x, y + 88.0f}, 12, theme::EmeraldBright, false);
    }

    float topBtnW = 160.0f;
    float topBtnX = x + innerW - topBtnW;
    if (drawButton(target, text_, {{topBtnX, y}, {topBtnW, 44.0f}}, tr("lobby.settings"),
                   {ButtonStyle::Variant::Secondary, IconType::Settings, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   !showLobbySettingsModal_ && !showExitConfirmModal_)) {
        sound_.playClick();
        lobbyDraftConfig_ = snap.lobbyConfig;
        lobbyMinInput_.setValue(std::to_string(lobbyDraftConfig_.customMinutes));
        lobbySecInput_.setValue(std::to_string(lobbyDraftConfig_.customSeconds));
        showLobbySettingsModal_ = true;
    }
    if (drawButton(target, text_, {{topBtnX, y + 54.0f}, {topBtnW, 44.0f}}, tr("lobby.exit"),
                   {ButtonStyle::Variant::Danger, IconType::Exit, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   !showLobbySettingsModal_ && !showExitConfirmModal_)) {
        sound_.playClick();
        showExitConfirmModal_ = true;
    }

    float pCardY = y + 122.0f;
    float pCardW = (innerW - 24.0f) * 0.5f;

    sf::FloatRect myCard{{x, pCardY}, {pCardW, 130.0f}};
    drawRoundedRect(target, myCard, 14.0f, theme::BgInput, theme::Emerald, 1.4f);
    std::string myRoleTitle = (snap.role == P2PRole::Host ? tr("lobby.you_host") : tr("lobby.you"));
    text_.draw(target, myRoleTitle,
               {myCard.position.x + 18.0f, myCard.position.y + 16.0f}, 12, theme::EmeraldBright, true);
    text_.draw(target, snap.myName, {myCard.position.x + 18.0f, myCard.position.y + 44.0f}, 20, theme::TextPrimary, true);
    text_.draw(target, "Ping: " + std::to_string(snap.myPingMs) + " ms",
               {myCard.position.x + 18.0f, myCard.position.y + 88.0f}, 15, sf::Color(34, 197, 94), true);

    sf::FloatRect oppCard{{x + pCardW + 24.0f, pCardY}, {pCardW, 130.0f}};
    drawRoundedRect(target, oppCard, 14.0f, theme::BgInput,
                    snap.opponentConnected ? theme::Sky : theme::BorderSubtle, 1.4f);
    std::string oppRoleTitle = (snap.role == P2PRole::Host ? tr("lobby.opponent") : tr("lobby.host"));
    text_.draw(target, oppRoleTitle,
               {oppCard.position.x + 18.0f, oppCard.position.y + 16.0f}, 12, theme::Sky, true);
    text_.draw(target, snap.opponentConnected ? snap.opponentName : tr("lobby.waiting"),
               {oppCard.position.x + 18.0f, oppCard.position.y + 44.0f},
               snap.opponentConnected ? 20 : 15,
               snap.opponentConnected ? theme::TextPrimary : theme::TextMuted, true);
    if (snap.opponentConnected) {
        text_.draw(target, "Ping: " + std::to_string(snap.opponentPingMs) + " ms",
                   {oppCard.position.x + 18.0f, oppCard.position.y + 88.0f}, 15, sf::Color(34, 197, 94), true);
    }

    const auto& mc = snap.lobbyConfig;
    std::string timeDesc = (mc.timeMode == TimeMode::Untimed)
                               ? tr("lobby.cfg.untimed")
                               : (tr("lobby.cfg.timed") + " (" + std::to_string(computeMatchDurationSeconds(mc)) + "s · " +
                                  (mc.foodMode == FoodMode::Special ? tr("lobby.cfg.food_special") : tr("lobby.cfg.food_normal")) + ")");
    auto diffStr = [](Difficulty d) {
        return d == Difficulty::Easy ? tr("lobby.cfg.easy") : (d == Difficulty::Medium ? tr("lobby.cfg.med") : tr("lobby.cfg.hard"));
    };
    auto sizeStr = [](MapSize s) {
        return s == MapSize::Small ? tr("lobby.cfg.small") : (s == MapSize::Medium ? tr("lobby.cfg.med") : tr("lobby.cfg.large"));
    };
    std::string summary = timeDesc + "  |  " + tr("lobby.cfg.snake") + ": " + diffStr(mc.snakeLevel) +
                          "  |  Map: " + sizeStr(mc.mapSize) + " (" + diffStr(mc.mapLevel) + ")";
    sf::FloatRect sumRect{{x, pCardY + 154.0f}, {innerW, 56.0f}};
    drawRoundedRect(target, sumRect, 12.0f, theme::BgInput, theme::BorderSubtle, 1.0f);
    text_.draw(target, summary, {x + innerW * 0.5f, sumRect.position.y + 18.0f}, 14, theme::TextSecondary, true, TextAlign::Center);

    if (snap.role == P2PRole::Host) {
        if (drawButton(target, text_, {{x + (innerW - 300.0f) * 0.5f, card.position.y + card.size.y - 84.0f}, {300.0f, 54.0f}},
                       tr("lobby.start"), {ButtonStyle::Variant::Primary, IconType::Play, true, 17},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                       snap.opponentConnected && !showLobbySettingsModal_ && !showExitConfirmModal_)) {
            sound_.playClick();
            p2p_.startMatch(snap.lobbyConfig);
        }
    } else {
        text_.draw(target, tr("lobby.wait_host"),
                   {x + innerW * 0.5f, card.position.y + card.size.y - 68.0f}, 16, theme::TextSecondary, true, TextAlign::Center);
    }

    if (showLobbySettingsModal_) {
        sf::RectangleShape dim({theme::kWindowW * 2.0f, theme::kWindowH * 2.0f});
        dim.setPosition({-theme::kWindowW * 0.5f, -theme::kWindowH * 0.5f});
        dim.setFillColor(sf::Color(5, 10, 20, 200));
        target.draw(dim);

        sf::FloatRect dlg{{(theme::kWindowW - 680.0f) * 0.5f, 80.0f}, {680.0f, 540.0f}};
        drawRoundedRect(target, dlg, 16.0f, theme::BgSurface, theme::Emerald, 1.6f);
        float dx = dlg.position.x + 28.0f;
        float dw = dlg.size.x - 56.0f;
        float dy = dlg.position.y + 22.0f;
        bool isHost = (snap.role == P2PRole::Host);

        text_.draw(target, isHost ? tr("lobby.cfg_host") : tr("lobby.cfg_guest"),
                   {dx, dy}, 20, theme::TextPrimary, true);

        auto toggleRow = [&](float ry, const std::string& lbl, const std::vector<std::string>& opts, int cur, auto onPick) {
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

        toggleRow(dy + 46.0f, tr("lobby.cfg.time_mode"), {tr("lobby.cfg.untimed"), tr("lobby.cfg.timed")},
                  lobbyDraftConfig_.timeMode == TimeMode::Timed ? 1 : 0,
                  [&](int idx) { lobbyDraftConfig_.timeMode = idx == 1 ? TimeMode::Timed : TimeMode::Untimed; });

        if (lobbyDraftConfig_.timeMode == TimeMode::Timed) {
            toggleRow(dy + 96.0f, tr("lobby.cfg.time_src"), {tr("lobby.cfg.by_level"), tr("lobby.cfg.custom")},
                      lobbyDraftConfig_.timeSource == TimeSource::Custom ? 1 : 0,
                      [&](int idx) { lobbyDraftConfig_.timeSource = idx == 1 ? TimeSource::Custom : TimeSource::ByLevel; });
            if (lobbyDraftConfig_.timeSource == TimeSource::Custom) {
                text_.draw(target, tr("lobby.cfg.mmss"), {dx, dy + 150.0f}, 14, theme::TextSecondary, false);
                drawTextInput(target, text_, {{dx + dw - 180.0f, dy + 144.0f}, {80.0f, 36.0f}}, lobbyMinInput_, "mm",
                              mousePos_, mousePressedEdge_, mouseDown_, dt);
                drawTextInput(target, text_, {{dx + dw - 86.0f, dy + 144.0f}, {80.0f, 36.0f}}, lobbySecInput_, "ss",
                              mousePos_, mousePressedEdge_, mouseDown_, dt);
            }
            toggleRow(dy + 194.0f, tr("lobby.cfg.food"), {tr("lobby.cfg.food_normal"), tr("lobby.cfg.food_special")},
                      lobbyDraftConfig_.foodMode == FoodMode::Special ? 1 : 0,
                      [&](int idx) { lobbyDraftConfig_.foodMode = idx == 1 ? FoodMode::Special : FoodMode::Normal; });
        }

        toggleRow(dy + 252.0f, tr("lobby.cfg.snake"), {tr("lobby.cfg.easy"), tr("lobby.cfg.med"), tr("lobby.cfg.hard")},
                  static_cast<int>(lobbyDraftConfig_.snakeLevel),
                  [&](int idx) { lobbyDraftConfig_.snakeLevel = static_cast<Difficulty>(idx); });

        toggleRow(dy + 306.0f, tr("lobby.cfg.map_size"), {tr("lobby.cfg.small"), tr("lobby.cfg.med"), tr("lobby.cfg.large")},
                  static_cast<int>(lobbyDraftConfig_.mapSize),
                  [&](int idx) { lobbyDraftConfig_.mapSize = static_cast<MapSize>(idx); });

        toggleRow(dy + 360.0f, tr("lobby.cfg.map_level"), {tr("lobby.cfg.map_small"), tr("lobby.cfg.med"), tr("lobby.cfg.map_large")},
                  static_cast<int>(lobbyDraftConfig_.mapLevel),
                  [&](int idx) { lobbyDraftConfig_.mapLevel = static_cast<Difficulty>(idx); });

        if (drawButton(target, text_, {{dx, dlg.position.y + dlg.size.y - 64.0f}, {160.0f, 44.0f}}, tr("common.close"),
                       {ButtonStyle::Variant::Secondary, IconType::Close, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            showLobbySettingsModal_ = false;
        }
        if (isHost && drawButton(target, text_, {{dx + dw - 190.0f, dlg.position.y + dlg.size.y - 64.0f}, {190.0f, 44.0f}}, tr("common.save_sync"),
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

    if (showExitConfirmModal_) {
        sf::RectangleShape dim({theme::kWindowW * 2.0f, theme::kWindowH * 2.0f});
        dim.setPosition({-theme::kWindowW * 0.5f, -theme::kWindowH * 0.5f});
        dim.setFillColor(sf::Color(5, 10, 20, 205));
        target.draw(dim);

        sf::FloatRect dlg{{(theme::kWindowW - 440.0f) * 0.5f, 220.0f}, {440.0f, 210.0f}};
        drawRoundedRect(target, dlg, 16.0f, theme::BgSurface, theme::Rose, 1.6f);
        text_.draw(target, tr("lobby.exit_confirm"),
                   {dlg.position.x + 220.0f, dlg.position.y + 48.0f}, 18, theme::TextPrimary, true, TextAlign::Center);
        if (drawButton(target, text_, {{dlg.position.x + 40.0f, dlg.position.y + 132.0f}, {165.0f, 46.0f}}, tr("common.no"),
                       {ButtonStyle::Variant::Secondary, IconType::Close, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            showExitConfirmModal_ = false;
        }
        if (drawButton(target, text_, {{dlg.position.x + 235.0f, dlg.position.y + 132.0f}, {165.0f, 46.0f}}, tr("common.yes"),
                       {ButtonStyle::Variant::Danger, IconType::Exit, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            showExitConfirmModal_ = false;
            p2p_.leaveRoom();
            switchScreen(Screen::MultiMenu);
        }
    }
}

} // namespace snake::ui
