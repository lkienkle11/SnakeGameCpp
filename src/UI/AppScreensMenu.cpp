#include "UI/App.hpp"
#include "Core/I18n.hpp"
#include "Core/Utf8Utils.hpp"
#include "UI/Theme.hpp"
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Window/Clipboard.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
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
        if (settings_.hasDuplicateControls()) {
            showDupKeysDialog_ = true;
        } else if (validateIngameName(settings_.ingameName).valid) {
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
                   {ButtonStyle::Variant::Secondary, IconType::Settings, false, 16, settings_.hasDuplicateControls()},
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
    auto inst = updateChecker_.installSnapshot();

    sf::RectangleShape dim({theme::kWindowW * 1.8f, theme::kWindowH * 1.8f});
    dim.setPosition({-400.0f, -200.0f});
    dim.setFillColor(sf::Color(4, 8, 18, 200));
    target.draw(dim);

    sf::FloatRect modal{{260.0f, 185.0f}, {600.0f, 330.0f}};
    sf::Color borderCol = (inst.phase == UpdateInstallPhase::Failed) ? theme::Rose : theme::EmeraldBright;
    drawRoundedRect(target, modal, 18.0f, theme::BgSurface, borderCol, 1.5f);

    float mx = modal.position.x + 28.0f;
    float my = modal.position.y + 26.0f;
    float mw = modal.size.x - 56.0f;

    drawIcon(target, IconType::Zap, {mx + 14.0f, my + 14.0f}, 24.0f, theme::EmeraldBright);
    text_.draw(target, tr("update.dialog_title"), {mx + 34.0f, my}, 22, theme::TextPrimary, true);

    std::string latestVer = upd.latestVersion.empty() ? "latest" : upd.latestVersion;
    std::string body = trFmt("update.dialog_body", {latestVer, std::string("v") + kAppVersion});
    auto bodyLines = wrapTextLines(text_, body, 15, mw);
    float ly = my + 48.0f;
    for (const auto& ln : bodyLines) {
        text_.draw(target, ln, {mx, ly}, 15, theme::TextPrimary, false);
        ly += 24.0f;
    }

    bool inProgress = (inst.phase == UpdateInstallPhase::Downloading ||
                       inst.phase == UpdateInstallPhase::Installing ||
                       inst.phase == UpdateInstallPhase::ReadyToRestart);

    if (inProgress) {
        std::string statusMsg = (inst.phase == UpdateInstallPhase::Downloading)
                                    ? trFmt("update.downloading", {latestVer})
                                    : tr("update.installing");
        text_.draw(target, statusMsg, {mx, ly + 12.0f}, 14, theme::Sky, true);

        float barY = ly + 42.0f;
        sf::FloatRect track{{mx, barY}, {mw, 14.0f}};
        drawRoundedRect(target, track, 7.0f, theme::BgInput, theme::BorderSubtle, 1.0f);
        float fillFrac = (inst.phase == UpdateInstallPhase::Downloading)
                             ? std::clamp(inst.progress, 0.05f, 1.0f)
                             : 1.0f;
        drawRoundedRect(target, {{mx, barY}, {std::max(14.0f, mw * fillFrac), 14.0f}},
                        7.0f, theme::EmeraldBright);

        std::string pctTxt;
        if (inst.phase == UpdateInstallPhase::Downloading) {
            if (inst.totalBytes > 0) {
                int pct = static_cast<int>(std::round(inst.progress * 100.0f));
                double dlMb = static_cast<double>(inst.downloadedBytes) / (1024.0 * 1024.0);
                double totMb = static_cast<double>(inst.totalBytes) / (1024.0 * 1024.0);
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%d%% (%.1f / %.1f MB)", pct, dlMb, totMb);
                pctTxt = buf;
            } else {
                double dlMb = static_cast<double>(inst.downloadedBytes) / (1024.0 * 1024.0);
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%.1f MB...", dlMb);
                pctTxt = buf;
            }
        } else {
            pctTxt = "100%";
        }
        text_.draw(target, inst.assetName, {mx, barY + 22.0f}, 12, theme::TextSecondary, false);
        text_.draw(target, pctTxt, {mx + mw, barY + 22.0f}, 12, theme::EmeraldBright, true, TextAlign::Right);
    } else if (inst.phase == UpdateInstallPhase::Failed) {
        std::string errMsg = trFmt("update.failed", {inst.errorMessage});
        auto errLines = wrapTextLines(text_, errMsg, 13, mw);
        float ey = ly + 12.0f;
        for (size_t i = 0; i < errLines.size() && i < 3; ++i) {
            text_.draw(target, errLines[i], {mx, ey}, 13, theme::RoseSoft, false);
            ey += 20.0f;
        }
    } else if (!upd.releaseNotes.empty()) {
        std::string preview = cleanReleaseNotesForUi(upd.releaseNotes);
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
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, !inProgress)) {
        sound_.playClick();
        updateChecker_.resetInstallStatus();
        showUpdateModal_ = false;
    }

    std::string actLabel = (inst.phase == UpdateInstallPhase::Failed) ? tr("update.retry") : tr("update.now");
    if (drawButton(target, text_, {{mx + mw - 230.0f, footY}, {230.0f, 44.0f}}, actLabel,
                   {ButtonStyle::Variant::Primary, IconType::Zap, false, 14},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, !inProgress)) {
        sound_.playClick();
        updateChecker_.startDownloadAndInstallAsync(upd, opts_.executablePath);
    }
}

void App::renderDupKeysModal(sf::RenderTarget& target, float dt) {
    sf::RectangleShape dim({theme::kWindowW * 1.8f, theme::kWindowH * 1.8f});
    dim.setPosition({-400.0f, -200.0f});
    dim.setFillColor(sf::Color(4, 8, 18, 205));
    target.draw(dim);

    sf::FloatRect modal{{270.0f, 200.0f}, {580.0f, 250.0f}};
    drawRoundedRect(target, modal, 18.0f, theme::BgSurface, theme::Rose, 1.6f);

    float mx = modal.position.x + 28.0f;
    float my = modal.position.y + 26.0f;
    float mw = modal.size.x - 56.0f;

    drawIcon(target, IconType::WarningTriangle, {mx + 14.0f, my + 14.0f}, 24.0f, theme::Rose);
    text_.draw(target, tr("settings.dup_dialog_title"), {mx + 36.0f, my}, 21, theme::RoseSoft, true);

    auto lines = wrapTextLines(text_, tr("settings.dup_dialog_body"), 15, mw);
    float ly = my + 52.0f;
    for (const auto& ln : lines) {
        text_.draw(target, ln, {mx, ly}, 15, theme::TextPrimary, false);
        ly += 24.0f;
    }

    float footY = modal.position.y + modal.size.y - 66.0f;
    if (drawButton(target, text_, {{mx + (mw - 180.0f) * 0.5f, footY}, {180.0f, 44.0f}}, tr("common.ok"),
                   {ButtonStyle::Variant::Primary, IconType::Check, true, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        showDupKeysDialog_ = false;
        nameInput_.setValue(settings_.ingameName);
        nameError_.clear();
        settingsTab_ = 3; // Go directly to Controls tab
        switchScreen(Screen::Settings);
        settingsTab_ = 3;
    }
}

void App::renderRestore1PModal(sf::RenderTarget& target, float dt) {
    sf::RectangleShape dim({theme::kWindowW * 1.8f, theme::kWindowH * 1.8f});
    dim.setPosition({-400.0f, -200.0f});
    dim.setFillColor(sf::Color(4, 8, 18, 205));
    target.draw(dim);

    sf::FloatRect modal{{240.0f, 200.0f}, {640.0f, 250.0f}};
    drawRoundedRect(target, modal, 18.0f, theme::BgSurface, theme::Emerald, 1.6f);

    float mx = modal.position.x + 28.0f;
    float my = modal.position.y + 26.0f;
    float mw = modal.size.x - 56.0f;

    drawIcon(target, IconType::Info, {mx + 14.0f, my + 14.0f}, 24.0f, theme::EmeraldBright);
    text_.draw(target, tr("restore.title"), {mx + 36.0f, my}, 21, theme::TextPrimary, true);

    std::string body = trFmt("restore.body", {pendingRestore1P_.savedAtIso.empty() ? "?" : pendingRestore1P_.savedAtIso});
    auto lines = wrapTextLines(text_, body, 15, mw);
    float ly = my + 54.0f;
    for (const auto& ln : lines) {
        text_.draw(target, ln, {mx, ly}, 15, theme::TextPrimary, false);
        ly += 24.0f;
    }

    float footY = modal.position.y + modal.size.y - 68.0f;
    if (drawButton(target, text_, {{mx, footY}, {200.0f, 44.0f}}, tr("common.no"),
                   {ButtonStyle::Variant::Secondary, IconType::Close, true, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        SessionStore::clear1P(opts_.dataDir + "/session_1p.json");
        showRestore1PModal_ = false;
    }
    if (drawButton(target, text_, {{mx + mw - 200.0f, footY}, {200.0f, 44.0f}}, tr("common.yes"),
                   {ButtonStyle::Variant::Primary, IconType::Check, true, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        sound_.playClick();
        showRestore1PModal_ = false;
        restoreSinglePlayerSession(pendingRestore1P_);
    }
}

void App::renderReconnectingStartupModal(sf::RenderTarget& target, float dt) {
    (void)dt;
    sf::RectangleShape dim({theme::kWindowW * 1.8f, theme::kWindowH * 1.8f});
    dim.setPosition({-400.0f, -200.0f});
    dim.setFillColor(sf::Color(4, 8, 18, 210));
    target.draw(dim);

    sf::FloatRect modal{{280.0f, 240.0f}, {560.0f, 170.0f}};
    drawRoundedRect(target, modal, 18.0f, theme::BgSurface, theme::Sky, 1.6f);
    std::string msg = trFmt("p2p.reconnecting_startup", {pendingReconnect2P_.roomCode});
    text_.draw(target, msg, {modal.position.x + modal.size.x * 0.5f, modal.position.y + 68.0f},
               17, theme::Sky, true, TextAlign::Center);
}

void App::renderSettings(sf::RenderTarget& target, float dt) {
    sf::FloatRect card = centeredPanelRect(960.0f, 520.0f, 130.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 28.0f;
    float y = card.position.y + 22.0f;
    float innerW = card.size.x - 56.0f;

    text_.draw(target, tr("settings.title"), {x, y}, 22, theme::TextPrimary, true);

    bool hasDupKeys = settings_.hasDuplicateControls();
    const std::string tabLabels[5] = {
        tr("settings.tab.profile"), tr("settings.tab.display"),
        tr("settings.tab.colors"), tr("settings.tab.controls"), tr("settings.tab.system")};
    const IconType tabIcons[5] = {
        IconType::Volume, IconType::Grid, IconType::Palette, IconType::Keyboard, IconType::System};
    float tabW = (innerW - 24.0f) / 5.0f;
    for (int t = 0; t < 5; ++t) {
        sf::FloatRect trRect{{x + t * (tabW + 6.0f), y + 40.0f}, {tabW, 42.0f}};
        ButtonStyle::Variant var = (settingsTab_ == t) ? ButtonStyle::Variant::Primary : ButtonStyle::Variant::Ghost;
        bool warn = (t == 3 && hasDupKeys);
        if (drawButton(target, text_, trRect, tabLabels[t], {var, tabIcons[t], false, 13, warn},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            sound_.playClick();
            settingsTab_ = t;
            fpsDrop_.open = scorePosDrop_.open = foodShapeDrop_.open = langDrop_.open = restore1PDrop_.open = false;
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
            settings_.keyPause.label = keyCodeToShortLabel(settings_.keyPause.keyCode);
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
        const std::string labels[5] = {
            tr("settings.key.left"), tr("settings.key.right"),
            tr("settings.key.up"), tr("settings.key.down"), tr("settings.key.pause")};
        KeyBinding* kbs[5] = {
            &settings_.keyLeft, &settings_.keyRight, &settings_.keyUp,
            &settings_.keyDown, &settings_.keyPause};
        auto dupFlags = settings_.duplicateControlFlags();

        for (int i = 0; i < 5; ++i) {
            float ry = cy + i * 54.0f;
            bool isDup = dupFlags[i];
            sf::FloatRect row{{x, ry}, {innerW, 46.0f}};
            drawRoundedRect(target, row, 10.0f, theme::BgInput,
                            isDup ? theme::Rose : theme::BorderSubtle, isDup ? 1.5f : 1.0f);
            float labelX = x + 16.0f;
            if (isDup) {
                drawIcon(target, IconType::WarningTriangle, {x + 24.0f, ry + 23.0f}, 18.0f, theme::Rose);
                labelX += 26.0f;
            }
            text_.draw(target, labels[i], {labelX, ry + 12.0f}, 15,
                       isDup ? theme::RoseSoft : theme::TextPrimary, isDup);
            sf::FloatRect btnR{{x + innerW - 210.0f, ry + 4.0f}, {198.0f, 38.0f}};
            if (drawButton(target, text_, btnR, kbs[i]->label,
                           {ButtonStyle::Variant::Secondary, IconType::Keyboard, true, 14, isDup},
                           nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, activeKeybindTarget_ < 0)) {
                sound_.playClick();
                activeKeybindTarget_ = i;
                capturedKeyCode_ = kbs[i]->keyCode;
                capturedKeyLabel_ = kbs[i]->label;
                keybindConflictError_ = settings_.wouldKeyConflict(i, capturedKeyCode_);
            }
        }
    } else if (settingsTab_ == 4) {
        sf::FloatRect row{{x, cy + 8.0f}, {innerW, 58.0f}};
        drawRoundedRect(target, row, 10.0f, theme::BgInput, theme::BorderSubtle, 1.0f);
        text_.draw(target, tr("settings.system.restore_1p"), {x + 16.0f, cy + 27.0f}, 15, theme::TextPrimary, false);

        sf::FloatRect rSys{{x + innerW - 190.0f, cy + 17.0f}, {176.0f, 40.0f}};
        drawDropdownHeader(target, text_, rSys,
                           settings_.restoreSinglePlayer ? tr("common.on") : tr("common.off"),
                           restore1PDrop_, mousePos_, mousePressedEdge_);
        int pick = drawDropdownPopup(target, text_, rSys,
                                     {tr("common.on"), tr("common.off")},
                                     settings_.restoreSinglePlayer ? 0 : 1,
                                     restore1PDrop_, mousePos_, mousePressedEdge_);
        if (pick >= 0) {
            settings_.restoreSinglePlayer = (pick == 0);
            saveSettingsNow();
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

        float dlgH = keybindConflictError_ ? 315.0f : 260.0f;
        sf::FloatRect dlg{{(theme::kWindowW - 480.0f) * 0.5f, 185.0f}, {480.0f, dlgH}};
        drawRoundedRect(target, dlg, 16.0f, theme::BgSurface,
                        keybindConflictError_ ? theme::Rose : theme::Emerald, 1.8f);
        float dcx = dlg.position.x + dlg.size.x * 0.5f;
        text_.draw(target, tr("settings.keybind.title"), {dcx, dlg.position.y + 22.0f},
                   20, theme::TextPrimary, true, TextAlign::Center);
        text_.draw(target, tr("settings.keybind.prompt"),
                   {dcx, dlg.position.y + 56.0f},
                   14, theme::TextSecondary, false, TextAlign::Center);

        sf::FloatRect keyBox{{dlg.position.x + 80.0f, dlg.position.y + 94.0f}, {320.0f, 62.0f}};
        drawRoundedRect(target, keyBox, 12.0f, theme::BgInput,
                        keybindConflictError_ ? theme::Rose : theme::EmeraldBright, 1.5f);
        text_.draw(target, capturedKeyLabel_, {dcx, keyBox.position.y + 17.0f},
                   22, keybindConflictError_ ? theme::RoseSoft : theme::EmeraldBright, true, TextAlign::Center);

        if (keybindConflictError_) {
            float errY = dlg.position.y + 170.0f;
            drawIcon(target, IconType::WarningTriangle, {dlg.position.x + 36.0f, errY + 12.0f}, 20.0f, theme::Rose);
            auto errLines = wrapTextLines(text_, tr("settings.keybind.dup_err"), 13, dlg.size.x - 86.0f);
            for (size_t li = 0; li < errLines.size() && li < 3; ++li) {
                text_.draw(target, errLines[li], {dlg.position.x + 54.0f, errY + li * 18.0f}, 13, theme::RoseSoft, false);
            }
        }

        float footY = dlg.position.y + dlg.size.y - 64.0f;
        if (drawButton(target, text_, {{dlg.position.x + 36.0f, footY}, {184.0f, 44.0f}}, tr("common.cancel"),
                       {ButtonStyle::Variant::Secondary, IconType::Close, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            activeKeybindTarget_ = -1;
            keybindConflictError_ = false;
        }
        if (drawButton(target, text_, {{dlg.position.x + dlg.size.x - 220.0f, footY}, {184.0f, 44.0f}}, tr("common.confirm"),
                       {ButtonStyle::Variant::Primary, IconType::Check, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, !keybindConflictError_)) {
            KeyBinding* kbs[5] = {
                &settings_.keyLeft, &settings_.keyRight, &settings_.keyUp,
                &settings_.keyDown, &settings_.keyPause};
            if (!settings_.wouldKeyConflict(activeKeybindTarget_, capturedKeyCode_)) {
                kbs[activeKeybindTarget_]->keyCode = capturedKeyCode_;
                kbs[activeKeybindTarget_]->label = capturedKeyLabel_;
                saveSettingsNow();
                activeKeybindTarget_ = -1;
                keybindConflictError_ = false;
            }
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
            int m = 0;
            int s = 0;
            if (!customMinInput_.value.empty()) (void)parseUnicodeInt(customMinInput_.value, m);
            if (!customSecInput_.value.empty()) (void)parseUnicodeInt(customSecInput_.value, s);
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
                switchScreen(Screen::SingleDelay);
            }
        }
        backBtn(Screen::SingleMapSize);
    } else if (screen_ == Screen::SingleDelay) {
        text_.draw(target, tr("setup.delay.title"), {x, y}, 20, theme::TextPrimary, true);
        text_.draw(target, tr("setup.delay.label"), {x, y + 54.0f}, 14, theme::TextSecondary, false);

        const int delayVals[5] = {0, 3, 5, 10, 15};
        const std::vector<std::string> delayOpts = {
            tr("common.not_set"),
            trFmt("common.seconds_fmt", {"3"}),
            trFmt("common.seconds_fmt", {"5"}),
            trFmt("common.seconds_fmt", {"10"}),
            trFmt("common.seconds_fmt", {"15"}),
        };
        int curIdx = 0;
        for (int i = 0; i < 5; ++i) {
            if (pending1PConfig_.startDelaySec == delayVals[i]) { curIdx = i; break; }
        }
        sf::FloatRect dropRect{{x, y + 86.0f}, {w, 46.0f}};
        drawDropdownHeader(target, text_, dropRect, delayOpts[curIdx], singleDelayDrop_, mousePos_, mousePressedEdge_);

        if (drawButton(target, text_, {{x + w - 220.0f, card.position.y + card.size.y - 66.0f}, {220.0f, 44.0f}},
                       tr("setup.delay.start_btn"),
                       {ButtonStyle::Variant::Primary, IconType::Play, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, !singleDelayDrop_.open)) {
            sound_.playClick();
            pending1PConfig_.seed = 0;
            startSinglePlayerMatch();
        }
        backBtn(Screen::SingleMapLevel);

        int pick = drawDropdownPopup(target, text_, dropRect, delayOpts, curIdx, singleDelayDrop_, mousePos_, mousePressedEdge_);
        if (pick >= 0 && pick < 5) {
            pending1PConfig_.startDelaySec = delayVals[pick];
        }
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
    auto snap = p2p_.snapshot();
    if (snap.status == P2PStatus::SelectRoom && !snap.discoveredRooms.empty()) {
        sf::FloatRect card = centeredPanelRect(640.0f, 430.0f, 130.0f);
        drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::Emerald, 1.5f);
        float x = card.position.x + 28.0f;
        float w = card.size.x - 56.0f;
        float y = card.position.y + 24.0f;

        text_.draw(target, trFmt("multi.select_room_title", {snap.roomCode}), {x, y}, 21, theme::TextPrimary, true);
        text_.draw(target, tr("multi.select_room_desc"), {x, y + 32.0f}, 13, theme::TextSecondary, false);

        float ry = y + 66.0f;
        size_t maxShow = std::min<size_t>(4, snap.discoveredRooms.size());
        for (size_t i = 0; i < maxShow; ++i) {
            const auto& r = snap.discoveredRooms[i];
            std::string statusTag = r.isFull ? tr("multi.room_full_tag") : tr("multi.room_open_tag");
            std::string verTag = r.appVersion.empty() ? "" : (" · v" + r.appVersion);
            std::string label = r.hostName + " · " + r.hostIp + verTag + " (#" + r.roomUid.substr(0, 6) + ") · " +
                                std::to_string(r.pingMs) + "ms · " + statusTag;
            if (drawButton(target, text_, {{x, ry}, {w, 56.0f}}, label,
                           {r.isFull ? ButtonStyle::Variant::Ghost : ButtonStyle::Variant::Secondary, IconType::Users, false, 14},
                           nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, !r.isFull)) {
                sound_.playClick();
                multiError_.clear();
                p2p_.selectDiscoveredRoom(r.roomUid);
            }
            ry += 66.0f;
        }

        if (drawButton(target, text_, {{x, card.position.y + card.size.y - 62.0f}, {160.0f, 44.0f}}, tr("common.back"),
                       {ButtonStyle::Variant::Ghost, IconType::Back, false, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            p2p_.leaveRoom();
            switchScreen(Screen::MultiMenu);
        }
        return;
    }

    sf::FloatRect card = centeredPanelRect(540.0f, 350.0f, 150.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float x = card.position.x + 30.0f;
    float w = card.size.x - 60.0f;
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
        auto errLines = wrapTextLines(text_, multiError_, 13, w);
        float ey = card.position.y + 202.0f;
        for (size_t i = 0; i < errLines.size() && i < 2; ++i) {
            text_.draw(target, errLines[i], {x, ey}, 13, theme::Rose, false);
            ey += 18.0f;
        }
        if (!snap.versionMismatchError) {
            text_.draw(target, tr("multi.firewall_hint"), {x, card.position.y + 236.0f}, 11, theme::TextMuted, false);
        }
    }

    if (drawButton(target, text_, {{x, card.position.y + 258.0f}, {140.0f, 46.0f}}, tr("common.back"),
                   {ButtonStyle::Variant::Ghost, IconType::Back, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        p2p_.leaveRoom();
        switchScreen(Screen::MultiMenu);
    }

    if (snap.versionMismatchError) {
        if (drawButton(target, text_, {{x + 150.0f, card.position.y + 258.0f}, {170.0f, 46.0f}},
                       tr("update.now"),
                       {ButtonStyle::Variant::Primary, IconType::Zap, false, 13},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            sound_.playClick();
            auto upd = updateChecker_.snapshot();
            if (upd.updateAvailable) {
                showUpdateModal_ = true;
            } else {
                manualCheckPendingToast_ = true;
                updateChecker_.startCheckAsync(opts_.updateUrl);
            }
        }
    }

    if (drawButton(target, text_, {{x + w - 160.0f, card.position.y + 258.0f}, {160.0f, 46.0f}}, tr("multi.join_btn"),
                   {ButtonStyle::Variant::Primary, IconType::Check, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   !searching && joinCodeInput_.value.size() == 6)) {
        multiError_.clear();
        p2p_.joinRoom(settings_.ingameName, joinCodeInput_.value, opts_.discoveryPort, joinIpInput_.value);
    }
}

void App::renderMultiLobby(sf::RenderTarget& target, float dt) {
    auto snap = p2p_.snapshot();
    sf::FloatRect card{{80.0f, 32.0f}, {theme::kWindowW - 160.0f, theme::kWindowH - 64.0f}};
    drawRoundedRect(target, card, 20.0f, theme::BgSurface, theme::BorderSubtle, 1.4f);

    float x = card.position.x + 32.0f;
    float y = card.position.y + 24.0f;
    float innerW = card.size.x - 64.0f;

    text_.draw(target, tr("lobby.title"), {x, y}, 26, theme::TextPrimary, true);
    text_.draw(target, trFmt("lobby.code", {snap.roomCode}), {x, y + 36.0f}, 20, theme::EmeraldBright, true);
    if (!snap.localIpSummary.empty()) {
        text_.draw(target, trFmt("lobby.lan_ip", {snap.localIpSummary}), {x, y + 64.0f}, 13, theme::TextSecondary, false);
    }
    if (snap.role == P2PRole::Host && !snap.opponentConnected && p2p_.hostDiscoveryPort() != 0) {
        text_.draw(target, trFmt("lobby.broadcasting", {std::to_string(p2p_.hostDiscoveryPort())}),
                   {x, y + 84.0f}, 12, theme::EmeraldBright, false);
    }

    float topBtnW = 160.0f;
    float topBtnX = x + innerW - topBtnW;
    if (drawButton(target, text_, {{topBtnX, y}, {topBtnW, 42.0f}}, tr("lobby.settings"),
                   {ButtonStyle::Variant::Secondary, IconType::Settings, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   !showLobbySettingsModal_ && !showExitConfirmModal_)) {
        sound_.playClick();
        lobbyDraftConfig_ = snap.lobbyConfig;
        lobbyMinInput_.setValue(std::to_string(lobbyDraftConfig_.customMinutes));
        lobbySecInput_.setValue(std::to_string(lobbyDraftConfig_.customSeconds));
        lobbySettingsError_.clear();

        auto isStdPause = [](int v) { return v == 0 || v == 10 || v == 20 || v == 30 || v == 60; };
        lobbyPauseIsCustom_ = !isStdPause(lobbyDraftConfig_.pauseConfirmWaitSec);
        if (lobbyPauseIsCustom_) {
            lobbyPauseCustomInput_.setValue(std::to_string(lobbyDraftConfig_.pauseConfirmWaitSec));
        } else {
            lobbyPauseCustomInput_.setValue("30");
        }
        auto isStdReconn = [](int v) { return v == 0 || v == 60 || v == 150 || v == 300 || v == 450; };
        lobbyReconnectIsCustom_ = !isStdReconn(lobbyDraftConfig_.reconnectWaitSec);
        if (lobbyReconnectIsCustom_) {
            lobbyReconnectCustomInput_.setValue(std::to_string(lobbyDraftConfig_.reconnectWaitSec));
        } else {
            lobbyReconnectCustomInput_.setValue("120");
        }
        lobbyPauseWaitDrop_.open = lobbyDelayDrop_.open = lobbyReconnectDrop_.open = false;
        showLobbySettingsModal_ = true;
    }
    if (drawButton(target, text_, {{topBtnX, y + 50.0f}, {topBtnW, 42.0f}}, tr("lobby.exit"),
                   {ButtonStyle::Variant::Danger, IconType::Exit, false, 15},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                   !showLobbySettingsModal_ && !showExitConfirmModal_)) {
        sound_.playClick();
        showExitConfirmModal_ = true;
    }

    float pCardY = y + 114.0f;
    float pCardW = (innerW - 24.0f) * 0.5f;

    sf::FloatRect myCard{{x, pCardY}, {pCardW, 114.0f}};
    drawRoundedRect(target, myCard, 14.0f, theme::BgInput, theme::Emerald, 1.4f);
    std::string myRoleTitle = (snap.role == P2PRole::Host ? tr("lobby.you_host") : tr("lobby.you"));
    text_.draw(target, myRoleTitle,
               {myCard.position.x + 18.0f, myCard.position.y + 14.0f}, 12, theme::EmeraldBright, true);
    text_.draw(target, snap.myName, {myCard.position.x + 18.0f, myCard.position.y + 38.0f}, 20, theme::TextPrimary, true);
    text_.draw(target, "Ping: " + std::to_string(snap.myPingMs) + " ms",
               {myCard.position.x + 18.0f, myCard.position.y + 78.0f}, 15, sf::Color(34, 197, 94), true);

    sf::FloatRect oppCard{{x + pCardW + 24.0f, pCardY}, {pCardW, 114.0f}};
    drawRoundedRect(target, oppCard, 14.0f, theme::BgInput,
                    snap.opponentConnected ? theme::Sky : theme::BorderSubtle, 1.4f);
    std::string oppRoleTitle = (snap.role == P2PRole::Host ? tr("lobby.opponent") : tr("lobby.host"));
    text_.draw(target, oppRoleTitle,
               {oppCard.position.x + 18.0f, oppCard.position.y + 14.0f}, 12, theme::Sky, true);
    text_.draw(target, snap.opponentConnected ? snap.opponentName : tr("lobby.waiting"),
               {oppCard.position.x + 18.0f, oppCard.position.y + 38.0f},
               snap.opponentConnected ? 20 : 15,
               snap.opponentConnected ? theme::TextPrimary : theme::TextMuted, true);
    if (snap.opponentConnected) {
        text_.draw(target, "Ping: " + std::to_string(snap.opponentPingMs) + " ms",
                   {oppCard.position.x + 18.0f, oppCard.position.y + 78.0f}, 15, sf::Color(34, 197, 94), true);
    }

    // Detailed vertical left-aligned scrollable match info card
    const auto& mc = snap.lobbyConfig;
    auto diffStr = [](Difficulty d) {
        return d == Difficulty::Easy ? tr("lobby.cfg.easy") : (d == Difficulty::Medium ? tr("lobby.cfg.med") : tr("lobby.cfg.hard"));
    };
    auto sizeStr = [](MapSize s) {
        return s == MapSize::Small ? tr("lobby.cfg.small") : (s == MapSize::Medium ? tr("lobby.cfg.med") : tr("lobby.cfg.large"));
    };
    auto secOrUnset = [](int sec, const std::string& unsetKey) {
        return sec <= 0 ? tr(unsetKey) : trFmt("common.seconds_fmt", {std::to_string(sec)});
    };

    std::vector<std::string> infoLines;
    if (mc.timeMode == TimeMode::Untimed) {
        infoLines.push_back(trFmt("lobby.info.mode", {tr("lobby.cfg.untimed")}));
    } else {
        infoLines.push_back(trFmt("lobby.info.mode", {tr("lobby.cfg.timed")}));
        infoLines.push_back(trFmt("lobby.info.time", {std::to_string(computeMatchDurationSeconds(mc))}));
        infoLines.push_back(trFmt("lobby.info.food", {mc.foodMode == FoodMode::Special ? tr("lobby.cfg.food_special") : tr("lobby.cfg.food_normal")}));
    }
    infoLines.push_back(trFmt("lobby.info.snake", {diffStr(mc.snakeLevel)}));
    infoLines.push_back(trFmt("lobby.info.map_size", {sizeStr(mc.mapSize)}));
    infoLines.push_back(trFmt("lobby.info.map_level", {diffStr(mc.mapLevel)}));
    infoLines.push_back(trFmt("lobby.info.delay", {secOrUnset(mc.startDelaySec, "common.not_set")}));
    infoLines.push_back(trFmt("lobby.info.pause_wait", {secOrUnset(mc.pauseConfirmWaitSec, "common.not_set")}));
    infoLines.push_back(trFmt("lobby.info.reconnect_wait", {secOrUnset(mc.reconnectWaitSec, "common.none")}));

    sf::FloatRect sumRect{{x, pCardY + 130.0f}, {innerW, 200.0f}};
    drawRoundedRect(target, sumRect, 12.0f, theme::BgInput, theme::BorderSubtle, 1.1f);

    const unsigned int infoTexW = static_cast<unsigned int>(sumRect.size.x);
    const unsigned int infoTexH = static_cast<unsigned int>(sumRect.size.y);
    if (lobbyInfoTarget_.getSize().x != infoTexW || lobbyInfoTarget_.getSize().y != infoTexH) {
        (void)lobbyInfoTarget_.resize({infoTexW, infoTexH});
    }

    const float lineStep = 26.0f;
    const float totalInfoH = 20.0f + static_cast<float>(infoLines.size()) * lineStep;
    lobbyInfoMaxScrollY_ = std::max(0.0f, totalInfoH - sumRect.size.y);
    if (!showLobbySettingsModal_ && !showExitConfirmModal_ &&
        sumRect.contains(mousePos_) && wheelDeltaAccum_ != 0.0f) {
        lobbyInfoScrollY_ -= wheelDeltaAccum_ * 34.0f;
    }
    lobbyInfoScrollY_ = std::clamp(lobbyInfoScrollY_, 0.0f, lobbyInfoMaxScrollY_);

    lobbyInfoTarget_.clear(theme::BgInput);
    float iy = 12.0f - lobbyInfoScrollY_;
    for (const auto& ln : infoLines) {
        if (iy + lineStep >= 0.0f && iy <= sumRect.size.y) {
            text_.draw(lobbyInfoTarget_, ln, {18.0f, iy}, 14, theme::TextPrimary, false, TextAlign::Left);
        }
        iy += lineStep;
    }
    lobbyInfoTarget_.display();

    sf::Sprite infoSprite(lobbyInfoTarget_.getTexture());
    infoSprite.setPosition(sumRect.position);
    target.draw(infoSprite);

    if (lobbyInfoMaxScrollY_ > 0.0f) {
        sf::FloatRect track{{sumRect.position.x + sumRect.size.x - 12.0f, sumRect.position.y + 8.0f},
                            {6.0f, sumRect.size.y - 16.0f}};
        drawRoundedRect(target, track, 3.0f, sf::Color(30, 41, 59));
        float ratio = sumRect.size.y / totalInfoH;
        float thumbH = std::max(24.0f, track.size.y * ratio);
        float frac = lobbyInfoScrollY_ / lobbyInfoMaxScrollY_;
        float thumbY = track.position.y + (track.size.y - thumbH) * frac;
        drawRoundedRect(target, {{track.position.x, thumbY}, {track.size.x, thumbH}}, 3.0f, theme::Emerald);

        if (!showLobbySettingsModal_ && !showExitConfirmModal_ && mouseDown_ &&
            sf::FloatRect{{track.position.x - 8.0f, track.position.y}, {track.size.x + 16.0f, track.size.y}}.contains(mousePos_)) {
            float rel = std::clamp((mousePos_.y - track.position.y - thumbH * 0.5f) /
                                       std::max(1.0f, track.size.y - thumbH),
                                   0.0f, 1.0f);
            lobbyInfoScrollY_ = rel * lobbyInfoMaxScrollY_;
        }
    }

    if (snap.role == P2PRole::Host) {
        if (drawButton(target, text_, {{x + (innerW - 300.0f) * 0.5f, card.position.y + card.size.y - 74.0f}, {300.0f, 52.0f}},
                       tr("lobby.start"), {ButtonStyle::Variant::Primary, IconType::Play, true, 17},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt,
                       snap.opponentConnected && !showLobbySettingsModal_ && !showExitConfirmModal_)) {
            sound_.playClick();
            p2p_.startMatch(snap.lobbyConfig);
        }
    } else {
        text_.draw(target, tr("lobby.wait_host"),
                   {x + innerW * 0.5f, card.position.y + card.size.y - 60.0f}, 16, theme::TextSecondary, true, TextAlign::Center);
    }

    if (showLobbySettingsModal_) {
        sf::RectangleShape dim({theme::kWindowW * 2.0f, theme::kWindowH * 2.0f});
        dim.setPosition({-theme::kWindowW * 0.5f, -theme::kWindowH * 0.5f});
        dim.setFillColor(sf::Color(5, 10, 20, 200));
        target.draw(dim);

        sf::FloatRect dlg{{(theme::kWindowW - 760.0f) * 0.5f, 58.0f}, {760.0f, 584.0f}};
        drawRoundedRect(target, dlg, 16.0f, theme::BgSurface, theme::Emerald, 1.6f);
        float dx = dlg.position.x + 26.0f;
        float dw = dlg.size.x - 52.0f;
        float dy = dlg.position.y + 18.0f;
        bool isHost = (snap.role == P2PRole::Host);

        text_.draw(target, isHost ? tr("lobby.cfg_host") : tr("lobby.cfg_guest"),
                   {dx, dy}, 20, theme::TextPrimary, true);

        auto toggleRow = [&](float ry, const std::string& lbl, const std::vector<std::string>& opts, int cur, auto onPick) {
            text_.draw(target, lbl, {dx, ry + 7.0f}, 14, theme::TextSecondary, false);
            float optW = 128.0f;
            float ox = dx + dw - opts.size() * (optW + 8.0f) + 8.0f;
            for (size_t i = 0; i < opts.size(); ++i) {
                ButtonStyle::Variant v = (static_cast<int>(i) == cur) ? ButtonStyle::Variant::Primary : ButtonStyle::Variant::Ghost;
                if (drawButton(target, text_, {{ox + i * (optW + 8.0f), ry}, {optW, 33.0f}}, opts[i],
                               {v, IconType::None, true, 13}, nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, isHost)) {
                    onPick(static_cast<int>(i));
                }
            }
        };

        float rowY = dy + 38.0f;
        const float rowStep = 40.0f;

        toggleRow(rowY, tr("lobby.cfg.time_mode"), {tr("lobby.cfg.untimed"), tr("lobby.cfg.timed")},
                  lobbyDraftConfig_.timeMode == TimeMode::Timed ? 1 : 0,
                  [&](int idx) { lobbyDraftConfig_.timeMode = idx == 1 ? TimeMode::Timed : TimeMode::Untimed; });
        rowY += rowStep;

        if (lobbyDraftConfig_.timeMode == TimeMode::Timed) {
            toggleRow(rowY, tr("lobby.cfg.time_src"), {tr("lobby.cfg.by_level"), tr("lobby.cfg.custom")},
                      lobbyDraftConfig_.timeSource == TimeSource::Custom ? 1 : 0,
                      [&](int idx) { lobbyDraftConfig_.timeSource = idx == 1 ? TimeSource::Custom : TimeSource::ByLevel; });
            rowY += rowStep;
            if (lobbyDraftConfig_.timeSource == TimeSource::Custom) {
                text_.draw(target, tr("lobby.cfg.mmss"), {dx, rowY + 7.0f}, 14, theme::TextSecondary, false);
                drawTextInput(target, text_, {{dx + dw - 180.0f, rowY}, {80.0f, 33.0f}}, lobbyMinInput_, "mm",
                              mousePos_, mousePressedEdge_, mouseDown_, dt);
                drawTextInput(target, text_, {{dx + dw - 86.0f, rowY}, {80.0f, 33.0f}}, lobbySecInput_, "ss",
                              mousePos_, mousePressedEdge_, mouseDown_, dt);
                rowY += rowStep;
            }
            toggleRow(rowY, tr("lobby.cfg.food"), {tr("lobby.cfg.food_normal"), tr("lobby.cfg.food_special")},
                      lobbyDraftConfig_.foodMode == FoodMode::Special ? 1 : 0,
                      [&](int idx) { lobbyDraftConfig_.foodMode = idx == 1 ? FoodMode::Special : FoodMode::Normal; });
            rowY += rowStep;
        }

        toggleRow(rowY, tr("lobby.cfg.snake"), {tr("lobby.cfg.easy"), tr("lobby.cfg.med"), tr("lobby.cfg.hard")},
                  static_cast<int>(lobbyDraftConfig_.snakeLevel),
                  [&](int idx) { lobbyDraftConfig_.snakeLevel = static_cast<Difficulty>(idx); });
        rowY += rowStep;

        toggleRow(rowY, tr("lobby.cfg.map_size"), {tr("lobby.cfg.small"), tr("lobby.cfg.med"), tr("lobby.cfg.large")},
                  static_cast<int>(lobbyDraftConfig_.mapSize),
                  [&](int idx) { lobbyDraftConfig_.mapSize = static_cast<MapSize>(idx); });
        rowY += rowStep;

        toggleRow(rowY, tr("lobby.cfg.map_level"), {tr("lobby.cfg.map_small"), tr("lobby.cfg.med"), tr("lobby.cfg.map_large")},
                  static_cast<int>(lobbyDraftConfig_.mapLevel),
                  [&](int idx) { lobbyDraftConfig_.mapLevel = static_cast<Difficulty>(idx); });
        rowY += rowStep + 4.0f;

        // Option 1: Pause confirmation wait (Not set, 10s, 20s, 30s, 60s, Custom 10..180s)
        const std::vector<std::string> pauseOpts = {
            tr("common.not_set"),
            trFmt("common.seconds_fmt", {"10"}),
            trFmt("common.seconds_fmt", {"20"}),
            trFmt("common.seconds_fmt", {"30"}),
            trFmt("common.seconds_fmt", {"60"}),
            tr("common.custom"),
        };
        const int pauseVals[5] = {0, 10, 20, 30, 60};
        int pauseIdx = lobbyPauseIsCustom_ ? 5 : 0;
        if (!lobbyPauseIsCustom_) {
            for (int i = 0; i < 5; ++i) {
                if (lobbyDraftConfig_.pauseConfirmWaitSec == pauseVals[i]) { pauseIdx = i; break; }
            }
        }
        float pauseDropY = rowY;
        float dropW = lobbyPauseIsCustom_ ? 185.0f : 270.0f;
        sf::FloatRect pauseDropRect{{dx + dw - (lobbyPauseIsCustom_ ? 278.0f : 270.0f), pauseDropY}, {dropW, 34.0f}};
        text_.draw(target, tr("lobby.cfg.pause_wait"), {dx, pauseDropY + 7.0f}, 14, theme::TextSecondary, false);
        drawDropdownHeader(target, text_, pauseDropRect, pauseOpts[pauseIdx], lobbyPauseWaitDrop_, mousePos_, mousePressedEdge_);
        if (lobbyPauseIsCustom_) {
            drawTextInput(target, text_, {{dx + dw - 84.0f, pauseDropY}, {84.0f, 34.0f}}, lobbyPauseCustomInput_,
                          "10-180", mousePos_, mousePressedEdge_, mouseDown_, dt);
        }
        rowY += rowStep;

        // Option 2: Pre-game / resume delay (Not set, 3s, 5s, 10s, 15s)
        const std::vector<std::string> delayOpts = {
            tr("common.not_set"),
            trFmt("common.seconds_fmt", {"3"}),
            trFmt("common.seconds_fmt", {"5"}),
            trFmt("common.seconds_fmt", {"10"}),
            trFmt("common.seconds_fmt", {"15"}),
        };
        const int delayVals[5] = {0, 3, 5, 10, 15};
        int delayIdx = 0;
        for (int i = 0; i < 5; ++i) {
            if (lobbyDraftConfig_.startDelaySec == delayVals[i]) { delayIdx = i; break; }
        }
        float delayDropY = rowY;
        sf::FloatRect delayDropRect{{dx + dw - 270.0f, delayDropY}, {270.0f, 34.0f}};
        text_.draw(target, tr("lobby.cfg.delay"), {dx, delayDropY + 7.0f}, 14, theme::TextSecondary, false);
        drawDropdownHeader(target, text_, delayDropRect, delayOpts[delayIdx], lobbyDelayDrop_, mousePos_, mousePressedEdge_);
        rowY += rowStep;

        // Option 3: Reconnect wait time (None, 60s, 150s, 300s, 450s, Custom 60..600s)
        const std::vector<std::string> reconnOpts = {
            tr("common.none"),
            trFmt("common.seconds_fmt", {"60"}),
            trFmt("common.seconds_fmt", {"150"}),
            trFmt("common.seconds_fmt", {"300"}),
            trFmt("common.seconds_fmt", {"450"}),
            tr("common.custom"),
        };
        const int reconnVals[5] = {0, 60, 150, 300, 450};
        int reconnIdx = lobbyReconnectIsCustom_ ? 5 : 0;
        if (!lobbyReconnectIsCustom_) {
            for (int i = 0; i < 5; ++i) {
                if (lobbyDraftConfig_.reconnectWaitSec == reconnVals[i]) { reconnIdx = i; break; }
            }
        }
        float reconnDropY = rowY;
        float rDropW = lobbyReconnectIsCustom_ ? 185.0f : 270.0f;
        sf::FloatRect reconnDropRect{{dx + dw - (lobbyReconnectIsCustom_ ? 278.0f : 270.0f), reconnDropY}, {rDropW, 34.0f}};
        text_.draw(target, tr("lobby.cfg.reconnect_wait"), {dx, reconnDropY + 7.0f}, 14, theme::TextSecondary, false);
        drawDropdownHeader(target, text_, reconnDropRect, reconnOpts[reconnIdx], lobbyReconnectDrop_, mousePos_, mousePressedEdge_);
        if (lobbyReconnectIsCustom_) {
            drawTextInput(target, text_, {{dx + dw - 84.0f, reconnDropY}, {84.0f, 34.0f}}, lobbyReconnectCustomInput_,
                          "60-600", mousePos_, mousePressedEdge_, mouseDown_, dt);
        }

        if (!lobbySettingsError_.empty()) {
            text_.draw(target, lobbySettingsError_, {dx, dlg.position.y + dlg.size.y - 88.0f}, 13, theme::Rose, false);
        }

        bool anyDropOpen = lobbyPauseWaitDrop_.open || lobbyDelayDrop_.open || lobbyReconnectDrop_.open;
        if (drawButton(target, text_, {{dx, dlg.position.y + dlg.size.y - 58.0f}, {160.0f, 42.0f}}, tr("common.close"),
                       {ButtonStyle::Variant::Secondary, IconType::Close, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, !anyDropOpen)) {
            showLobbySettingsModal_ = false;
        }
        if (isHost && drawButton(target, text_, {{dx + dw - 190.0f, dlg.position.y + dlg.size.y - 58.0f}, {190.0f, 42.0f}}, tr("common.save_sync"),
                                 {ButtonStyle::Variant::Primary, IconType::Check, true, 15},
                                 nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, !anyDropOpen)) {
            lobbySettingsError_.clear();
            if (lobbyDraftConfig_.timeMode == TimeMode::Timed && lobbyDraftConfig_.timeSource == TimeSource::Custom) {
                int m = 0, s = 0;
                (void)parseUnicodeInt(lobbyMinInput_.value, m);
                (void)parseUnicodeInt(lobbySecInput_.value, s);
                lobbyDraftConfig_.customMinutes = std::clamp(m, 0, 99);
                lobbyDraftConfig_.customSeconds = std::clamp(s, 0, 99);
            }
            if (lobbyPauseIsCustom_) {
                int pw = 0;
                if (!parseUnicodeInt(lobbyPauseCustomInput_.value, pw) || pw < 10 || pw > 180) {
                    lobbySettingsError_ = tr("lobby.cfg.pause_wait_custom_err");
                } else {
                    lobbyDraftConfig_.pauseConfirmWaitSec = pw;
                }
            }
            if (lobbySettingsError_.empty() && lobbyReconnectIsCustom_) {
                int rw = 0;
                if (!parseUnicodeInt(lobbyReconnectCustomInput_.value, rw) || rw < 60 || rw > 600) {
                    lobbySettingsError_ = tr("lobby.cfg.reconnect_custom_err");
                } else {
                    lobbyDraftConfig_.reconnectWaitSec = rw;
                }
            }
            if (lobbySettingsError_.empty()) {
                p2p_.updateLobbyConfig(lobbyDraftConfig_);
                showLobbySettingsModal_ = false;
            }
        }

        // Draw dropdown popups last in reverse vertical order (only Host can change them)
        if (isHost) {
            int reconnPick = drawDropdownPopup(target, text_, reconnDropRect, reconnOpts, reconnIdx,
                                               lobbyReconnectDrop_, mousePos_, mousePressedEdge_);
            if (reconnPick >= 0) {
                if (reconnPick == 5) {
                    lobbyReconnectIsCustom_ = true;
                    if (lobbyDraftConfig_.reconnectWaitSec < 60 || lobbyDraftConfig_.reconnectWaitSec > 600) {
                        lobbyDraftConfig_.reconnectWaitSec = 120;
                    }
                    lobbyReconnectCustomInput_.setValue(std::to_string(lobbyDraftConfig_.reconnectWaitSec));
                } else {
                    lobbyReconnectIsCustom_ = false;
                    lobbyDraftConfig_.reconnectWaitSec = reconnVals[reconnPick];
                }
            }
            int delayPick = drawDropdownPopup(target, text_, delayDropRect, delayOpts, delayIdx,
                                              lobbyDelayDrop_, mousePos_, mousePressedEdge_);
            if (delayPick >= 0) {
                lobbyDraftConfig_.startDelaySec = delayVals[delayPick];
            }
            int pausePick = drawDropdownPopup(target, text_, pauseDropRect, pauseOpts, pauseIdx,
                                              lobbyPauseWaitDrop_, mousePos_, mousePressedEdge_);
            if (pausePick >= 0) {
                if (pausePick == 5) {
                    lobbyPauseIsCustom_ = true;
                    if (lobbyDraftConfig_.pauseConfirmWaitSec < 10 || lobbyDraftConfig_.pauseConfirmWaitSec > 180) {
                        lobbyDraftConfig_.pauseConfirmWaitSec = 30;
                    }
                    lobbyPauseCustomInput_.setValue(std::to_string(lobbyDraftConfig_.pauseConfirmWaitSec));
                } else {
                    lobbyPauseIsCustom_ = false;
                    lobbyDraftConfig_.pauseConfirmWaitSec = pauseVals[pausePick];
                }
            }
        } else {
            lobbyPauseWaitDrop_.open = lobbyDelayDrop_.open = lobbyReconnectDrop_.open = false;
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
