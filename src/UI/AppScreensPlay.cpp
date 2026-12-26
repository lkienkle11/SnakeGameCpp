#include "UI/App.hpp"
#include "Core/I18n.hpp"
#include "UI/ResponsiveLayout.hpp"
#include "UI/Theme.hpp"
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace snake::ui {

namespace {

std::string formatTimeMmSs(float seconds) {
    int total = static_cast<int>(std::ceil(std::max(0.0f, seconds)));
    int m = total / 60;
    int s = total % 60;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", m, s);
    return std::string(buf);
}

struct GameplayLayout {
    float marginX = 24.0f;
    float headerTop = 12.0f;
    float headerH = 74.0f;
    sf::FloatRect boardArea;
};

GameplayLayout computeGameplayLayout(bool is2P, bool timed, float winW, float winH) {
    GameplayLayout lay;
    bool mobile = (winW < 600.0f);
    lay.marginX = mobile ? 14.0f : 24.0f;
    lay.headerTop = mobile ? 10.0f : 12.0f;
    if (mobile) {
        if (is2P) lay.headerH = timed ? 110.0f : 86.0f;
        else lay.headerH = timed ? 86.0f : 62.0f;
    } else {
        if (is2P) lay.headerH = timed ? 94.0f : 68.0f;
        else lay.headerH = timed ? 70.0f : 44.0f;
    }
    float boardTop = lay.headerTop + lay.headerH + (mobile ? 10.0f : 14.0f);
    float bottomReserve = mobile ? 48.0f : 54.0f; // Space for bottom-right Pause button (+ bottom-left Ping in 2P)
    float boardH = std::max(140.0f, winH - boardTop - bottomReserve);
    lay.boardArea = {{lay.marginX, boardTop}, {std::max(200.0f, winW - lay.marginX * 2.0f), boardH}};
    return lay;
}

} // namespace

void App::startSinglePlayerMatch() {
    particles_.clear();
    floatTexts_.clear();
    shakeTimer_ = 0.0f;
    result1PRecorded_ = false;
    paused1P_ = false;
    delay1PRemaining_ = static_cast<float>(std::max(0, pending1PConfig_.startDelaySec));
    delayGoFlash1P_ = 0.0f;
    match1PStartedIso_ = Leaderboard::currentIsoTimestamp();
    session1PSaveAccum_ = 0.0f;
    engine1P_.init(pending1PConfig_);
    if (settings_.restoreSinglePlayer) {
        save1PSessionNow();
    }
    switchScreen(Screen::Gameplay1P);
}

void App::restoreSinglePlayerSession(const SingleSessionRecord& rec) {
    particles_.clear();
    floatTexts_.clear();
    shakeTimer_ = 0.0f;
    result1PRecorded_ = false;
    pending1PConfig_ = rec.engineData.config;
    match1PStartedIso_ = rec.startedAtIso.empty() ? Leaderboard::currentIsoTimestamp() : rec.startedAtIso;
    session1PSaveAccum_ = 0.0f;
    if (!engine1P_.restoreFromSnapshot(rec.engineData)) {
        startSinglePlayerMatch();
        return;
    }
    paused1P_ = rec.paused;
    delay1PRemaining_ = (!paused1P_ && pending1PConfig_.startDelaySec > 0)
                            ? static_cast<float>(pending1PConfig_.startDelaySec)
                            : 0.0f;
    delayGoFlash1P_ = 0.0f;
    switchScreen(Screen::Gameplay1P);
}

void App::save1PSessionNow() {
    if (engine1P_.isFinished()) return;
    SingleSessionRecord rec;
    rec.savedAtIso = Leaderboard::currentIsoTimestamp();
    rec.startedAtIso = match1PStartedIso_;
    rec.paused = paused1P_;
    rec.delayRemaining = delay1PRemaining_;
    rec.engineData = engine1P_.exportSnapshot();
    SessionStore::save1P(opts_.dataDir + "/session_1p.json", rec);
}

void App::save2PReconnectNow() {
    auto snap = p2p_.snapshot();
    if (engine2P_.isFinished() || snap.lobbyConfig.reconnectWaitSec <= 0) return;
    MultiReconnectRecord rec;
    rec.role = static_cast<int>(snap.role);
    rec.roomCode = snap.roomCode;
    rec.roomUid = snap.roomUid;
    rec.myName = snap.myName;
    rec.opponentName = snap.opponentName;
    rec.peerIp = snap.peerIpStr;
    rec.discoveryPort = opts_.discoveryPort;
    rec.peerGamePort = snap.peerGamePort;
    rec.savedAtEpochMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::system_clock::now().time_since_epoch())
                             .count();
    rec.reconnectWaitSec = snap.lobbyConfig.reconnectWaitSec;
    rec.config = snap.lobbyConfig;
    rec.myEngine = engine2P_.exportSnapshot();
    rec.oppEngine = remoteView2P_.exportSnapshot();
    SessionStore::save2P(opts_.dataDir + "/session_2p_reconnect.json", rec);
}

void App::trigger1PPauseToggle() {
    if (engine1P_.isFinished()) return;
    if (paused1P_) {
        paused1P_ = false;
        if (engine1P_.config().startDelaySec > 0) {
            delay1PRemaining_ = static_cast<float>(engine1P_.config().startDelaySec);
            delayGoFlash1P_ = 0.0f;
        }
    } else {
        paused1P_ = true;
    }
    if (settings_.restoreSinglePlayer) {
        save1PSessionNow();
    }
}

void App::trigger2PPauseAction() {
    auto snap = p2p_.snapshot();
    if (snap.status != P2PStatus::InMatch || engine2P_.isFinished() || spectating2P_ || delay2PRemaining_ > 0.0f) {
        return;
    }
    if (snap.lobbyConfig.pauseConfirmWaitSec <= 0) {
        toastText_ = tr("game.pause_not_enabled");
        toastTimer_ = 2.0f;
        return;
    }
    if (snap.pausePhase == P2PPausePhase::Paused) {
        p2p_.confirmResume();
    } else {
        p2p_.requestOrConfirmPause();
    }
}

void App::startMultiplayerMatch(const MatchConfig& cfg) {
    particles_.clear();
    floatTexts_.clear();
    shakeTimer_ = 0.0f;
    spectating2P_ = false;
    match2PHistorySaved_ = false;
    p2pWinnerBanner_.clear();
    p2pLoserSummary_.clear();
    delay2PRemaining_ = static_cast<float>(std::max(0, cfg.startDelaySec));
    delayGoFlash2P_ = 0.0f;
    session2PSaveAccum_ = 0.0f;
    engine2P_.init(cfg);
    remoteView2P_.init(cfg);
    switchScreen(Screen::Gameplay2P);
}

void App::spawnEatParticles(sf::FloatRect boardArea, const SnakeEngine& eng, Vec2i cell, const std::string& popLabel) {
    const auto& map = eng.map();
    float cellW = boardArea.size.x / static_cast<float>(map.width);
    float cellH = boardArea.size.y / static_cast<float>(map.height);
    float cs = std::min(cellW, cellH);
    float ox = boardArea.position.x + (boardArea.size.x - cs * map.width) * 0.5f;
    float oy = boardArea.position.y + (boardArea.size.y - cs * map.height) * 0.5f;
    sf::Vector2f center{ox + (cell.x + 0.5f) * cs, oy + (cell.y + 0.5f) * cs};

    sf::Color col = toSf(settings_.foodColor);
    for (int i = 0; i < 12; ++i) {
        float ang = (static_cast<float>(i) / 12.0f) * 6.2831853f;
        float spd = 65.0f + (i % 3) * 35.0f;
        particles_.push_back({center, {std::cos(ang) * spd, std::sin(ang) * spd}, col, 0.0f, 0.42f, 4.0f});
    }
    floatTexts_.push_back({center, popLabel, theme::Gold, 0.0f, 0.85f});
}

void App::drawBoard(sf::RenderTarget& target,
                    const SnakeEngine& eng,
                    sf::FloatRect area,
                    bool isSpectating,
                    float dt) {
    (void)dt;
    const auto& map = eng.map();
    float cellSize = std::floor(std::min(area.size.x / map.width, area.size.y / map.height));
    cellSize = std::max(8.0f, cellSize);
    float gridW = cellSize * map.width;
    float gridH = cellSize * map.height;

    sf::Vector2f shakeOffset{0.0f, 0.0f};
    if (shakeTimer_ > 0.0f) {
        shakeOffset.x = std::sin(animTime_ * 90.0f) * 5.0f * (shakeTimer_ / 0.28f);
        shakeOffset.y = std::cos(animTime_ * 75.0f) * 4.0f * (shakeTimer_ / 0.28f);
    }

    float ox = std::floor(area.position.x + (area.size.x - gridW) * 0.5f) + shakeOffset.x;
    float oy = std::floor(area.position.y + (area.size.y - gridH) * 0.5f) + shakeOffset.y;

    sf::Color wallCol = toSf(settings_.wallColor);
    drawRoundedRect(target, {{ox - 6.0f, oy - 6.0f}, {gridW + 12.0f, gridH + 12.0f}}, 8.0f,
                    sf::Color(9, 14, 26), wallCol, 5.0f);

    sf::RectangleShape tile({cellSize, cellSize});
    for (int y = 0; y < map.height; ++y) {
        for (int x = 0; x < map.width; ++x) {
            bool obs = map.obstacles[y * map.width + x];
            tile.setPosition({ox + x * cellSize, oy + y * cellSize});
            if (obs) {
                tile.setFillColor(wallCol);
                target.draw(tile);
                sf::RectangleShape bevel({std::max(1.0f, cellSize - 4.0f), std::max(1.0f, cellSize - 4.0f)});
                bevel.setPosition({ox + x * cellSize + 2.0f, oy + y * cellSize + 2.0f});
                bevel.setFillColor(sf::Color(255, 255, 255, 22));
                target.draw(bevel);
            } else {
                tile.setFillColor(((x + y) % 2 == 0) ? sf::Color(12, 19, 34) : sf::Color(15, 23, 41));
                target.draw(tile);
            }
        }
    }

    if (eng.hasFood()) {
        Vec2i fp = eng.food();
        float pulse = 1.0f + 0.12f * std::sin(animTime_ * 6.0f);
        sf::Vector2f fc{ox + (fp.x + 0.5f) * cellSize, oy + (fp.y + 0.5f) * cellSize};
        sf::Color foodCol = toSf(settings_.foodColor);
        bool special = (eng.config().timeMode == TimeMode::Timed && eng.config().foodMode == FoodMode::Special);

        if (special) {
            sf::CircleShape halo(cellSize * 0.46f * pulse);
            halo.setOrigin({halo.getRadius(), halo.getRadius()});
            halo.setPosition(fc);
            halo.setFillColor(sf::Color(245, 158, 11, 55));
            target.draw(halo);
        }

        if (settings_.foodShape == FoodShape::Square) {
            float sz = cellSize * 0.68f * pulse;
            sf::RectangleShape sq({sz, sz});
            sq.setOrigin({sz * 0.5f, sz * 0.5f});
            sq.setPosition(fc);
            sq.setFillColor(foodCol);
            if (special) {
                sq.setOutlineColor(theme::Gold);
                sq.setOutlineThickness(2.0f);
            }
            target.draw(sq);
        } else {
            float rad = cellSize * 0.36f * pulse;
            sf::CircleShape c(rad);
            c.setOrigin({rad, rad});
            c.setPosition(fc);
            c.setFillColor(foodCol);
            if (special) {
                c.setOutlineColor(theme::Gold);
                c.setOutlineThickness(2.0f);
            }
            target.draw(c);
        }
    }

    const auto& cur = eng.snake();
    const auto& prev = eng.prevSnake();
    float t = isSpectating ? 1.0f : eng.moveProgress();
    sf::Color baseSnake = isSpectating ? theme::Sky : toSf(settings_.snakeColor);

    for (int i = static_cast<int>(cur.size()) - 1; i >= 0; --i) {
        Vec2i cPos = cur[i];
        Vec2i pPos = (i < static_cast<int>(prev.size())) ? prev[i] : cPos;
        float ix = static_cast<float>(pPos.x) + (static_cast<float>(cPos.x - pPos.x)) * t;
        float iy = static_cast<float>(pPos.y) + (static_cast<float>(cPos.y - pPos.y)) * t;

        float ratio = cur.size() > 1 ? static_cast<float>(i) / static_cast<float>(cur.size() - 1) : 0.0f;
        float pad = cellSize * (0.06f + 0.14f * ratio);
        float segSize = std::max(4.0f, cellSize - pad * 2.0f);

        sf::Color segCol = baseSnake;
        segCol.r = static_cast<uint8_t>(std::max(20, static_cast<int>(baseSnake.r * (1.0f - 0.35f * ratio))));
        segCol.g = static_cast<uint8_t>(std::max(20, static_cast<int>(baseSnake.g * (1.0f - 0.35f * ratio))));
        segCol.b = static_cast<uint8_t>(std::max(20, static_cast<int>(baseSnake.b * (1.0f - 0.35f * ratio))));

        sf::FloatRect segRect{{ox + ix * cellSize + pad, oy + iy * cellSize + pad}, {segSize, segSize}};
        drawRoundedRect(target, segRect, segSize * 0.28f, segCol,
                        i == 0 ? sf::Color(255, 255, 255, 130) : sf::Color::Transparent, i == 0 ? 1.5f : 0.0f);

        if (i == 0) {
            sf::Vector2f hc{segRect.position.x + segSize * 0.5f, segRect.position.y + segSize * 0.5f};
            float er = std::max(1.8f, cellSize * 0.08f);
            float fwd = segSize * 0.2f;
            float side = segSize * 0.22f;
            sf::Vector2f e1 = hc, e2 = hc;
            switch (eng.currentDirection()) {
                case Direction::Right: e1 += {fwd, -side}; e2 += {fwd, side}; break;
                case Direction::Left:  e1 += {-fwd, -side}; e2 += {-fwd, side}; break;
                case Direction::Up:    e1 += {-side, -fwd}; e2 += {side, -fwd}; break;
                case Direction::Down:  e1 += {-side, fwd}; e2 += {side, fwd}; break;
            }
            for (sf::Vector2f ep : {e1, e2}) {
                sf::CircleShape eye(er);
                eye.setOrigin({er, er});
                eye.setPosition(ep);
                eye.setFillColor(sf::Color(11, 17, 32));
                target.draw(eye);
            }
        }
    }

    for (const auto& p : particles_) {
        float a = 1.0f - (p.life / p.maxLife);
        sf::CircleShape dot(p.size * a);
        dot.setOrigin({dot.getRadius(), dot.getRadius()});
        dot.setPosition(p.pos);
        sf::Color c = p.color;
        c.a = static_cast<uint8_t>(a * 255.0f);
        dot.setFillColor(c);
        target.draw(dot);
    }
    for (const auto& ft : floatTexts_) {
        float a = 1.0f - (ft.life / ft.maxLife);
        sf::Color c = ft.color;
        c.a = static_cast<uint8_t>(a * 255.0f);
        text_.draw(target, ft.text, ft.pos, 15, c, true, TextAlign::Center);
    }
}

void App::drawCountdownOverlay(sf::RenderTarget& target,
                               sf::FloatRect boardArea,
                               float delayRemaining,
                               float goFlashTimer) {
    if (delayRemaining <= 0.0f && goFlashTimer <= 0.0f) return;

    sf::Vector2f center{
        boardArea.position.x + boardArea.size.x * 0.5f,
        boardArea.position.y + boardArea.size.y * 0.5f,
    };

    if (delayRemaining > 0.0f) {
        int sec = static_cast<int>(std::ceil(delayRemaining));
        sf::FloatRect pill{{center.x - 66.0f, center.y - 54.0f}, {132.0f, 108.0f}};
        drawRoundedRect(target, pill, 22.0f, sf::Color(11, 17, 32, 225), theme::EmeraldBright, 2.2f);
        text_.draw(target, std::to_string(sec), {center.x, center.y - 34.0f},
                   52, theme::EmeraldBright, true, TextAlign::Center);
    } else if (goFlashTimer > 0.0f) {
        uint8_t a = static_cast<uint8_t>(std::clamp(goFlashTimer / 0.55f, 0.0f, 1.0f) * 255.0f);
        sf::FloatRect pill{{center.x - 108.0f, center.y - 38.0f}, {216.0f, 76.0f}};
        drawRoundedRect(target, pill, 18.0f, sf::Color(11, 17, 32, static_cast<uint8_t>(a * 0.85f)),
                        sf::Color(52, 211, 153, a), 2.0f);
        text_.draw(target, tr("game.countdown_go"), {center.x, center.y - 20.0f},
                   32, sf::Color(52, 211, 153, a), true, TextAlign::Center);
    }
}

void App::drawGameplayHud(sf::RenderTarget& target,
                          float headerTop,
                          float headerH,
                          int myScore,
                          bool showOpp,
                          int oppScore,
                          bool myStopped,
                          bool oppStopped,
                          bool timed,
                          float remSec,
                          bool showPing,
                          int pingMs,
                          const std::string& statusBadge) {
    const bool mobile = (windowW_ < 600.0f);
    const float marginX = mobile ? 14.0f : 24.0f;
    const float barW = std::max(200.0f, windowW_ - marginX * 2.0f);
    sf::FloatRect barRect{{marginX, headerTop}, {barW, headerH}};
    drawRoundedRect(target, barRect, 14.0f, sf::Color(15, 23, 42, 235), theme::BorderSubtle, 1.2f);

    bool leftHud = (settings_.scorePosition == ScorePosition::TopLeft);
    float padX = mobile ? 14.0f : 18.0f;
    float scoreX = leftHud ? (barRect.position.x + padX) : (barRect.position.x + barRect.size.x - padX);
    TextAlign scoreAlign = leftHud ? TextAlign::Left : TextAlign::Right;

    float ty = headerTop + (mobile ? 8.0f : 10.0f);
    if (mobile && !statusBadge.empty()) {
        std::string fitted = text_.ellipsize(statusBadge, 12, barW - padX * 2.0f, true);
        sf::Color badgeCol = spectating2P_ ? theme::Sky : theme::TextSecondary;
        text_.draw(target, fitted, {barRect.position.x + padX, ty}, 12, badgeCol, true, TextAlign::Left);
        ty += 22.0f;
    }

    float maxScoreW = mobile ? (barW - padX * 2.0f) : std::max(140.0f, barW * 0.56f);
    std::string myLabel = (showOpp ? trFmt("hud.you", {std::to_string(myScore)})
                                   : trFmt("hud.score", {std::to_string(myScore)})) +
                          (myStopped ? tr("hud.stopped") : "");
    text_.draw(target, text_.ellipsize(myLabel, mobile ? 14 : 16, maxScoreW, true),
               {scoreX, ty}, mobile ? 14 : 16, toSf(settings_.scoreColor), true, scoreAlign);
    ty += mobile ? 22.0f : 25.0f;

    if (showOpp) {
        std::string oppLabel = trFmt("hud.opp", {std::to_string(oppScore)}) +
                               (oppStopped ? tr("hud.stopped") : "");
        text_.draw(target, text_.ellipsize(oppLabel, mobile ? 13 : 15, maxScoreW, true),
                   {scoreX, ty}, mobile ? 13 : 15, theme::Sky, true, scoreAlign);
        ty += mobile ? 21.0f : 25.0f;
    }

    if (timed) {
        text_.draw(target, trFmt("hud.time", {formatTimeMmSs(remSec)}),
                   {scoreX, ty}, mobile ? 13 : 15, toSf(settings_.timerColor), true, scoreAlign);
    }

    if (!mobile && !statusBadge.empty()) {
        float badgeX = leftHud ? (barRect.position.x + barRect.size.x - padX) : (barRect.position.x + padX);
        TextAlign badgeAlign = leftHud ? TextAlign::Right : TextAlign::Left;
        float badgeY = headerTop + (headerH - 18.0f) * 0.5f;
        std::string fitted = text_.ellipsize(statusBadge, 14, std::max(120.0f, barW - 290.0f), true);
        sf::Color badgeCol = spectating2P_ ? theme::Sky : theme::TextSecondary;
        text_.draw(target, fitted, {badgeX, badgeY}, 14, badgeCol, true, badgeAlign);
    }

    if (showPing) {
        float pw = mobile ? 82.0f : 96.0f;
        float ph = mobile ? 30.0f : 32.0f;
        sf::FloatRect pingRect{{marginX, windowH_ - (ph + 10.0f)}, {pw, ph}};
        drawRoundedRect(target, pingRect, 8.0f, sf::Color(15, 23, 42, 230), theme::BorderSubtle, 1.0f);
        text_.draw(target, std::to_string(pingMs) + " ms",
                   {pingRect.position.x + pw * 0.5f, pingRect.position.y + (mobile ? 5.0f : 6.0f)},
                   mobile ? 13 : 14, sf::Color(34, 197, 94), true, TextAlign::Center);
    }
}

void App::renderGameplay1P(sf::RenderTarget& target, float dt) {
    bool timed = (engine1P_.config().timeMode == TimeMode::Timed);
    GameplayLayout lay = computeGameplayLayout(false, timed, windowW_, windowH_);
    sf::FloatRect boardArea = lay.boardArea;

    if (!paused1P_ && !engine1P_.isFinished()) {
        if (delay1PRemaining_ > 0.0f) {
            delay1PRemaining_ -= dt;
            if (delay1PRemaining_ <= 0.0f) {
                delay1PRemaining_ = 0.0f;
                delayGoFlash1P_ = 0.55f;
            }
        } else {
            if (delayGoFlash1P_ > 0.0f) {
                delayGoFlash1P_ = std::max(0.0f, delayGoFlash1P_ - dt);
            }
            StepEvents ev = engine1P_.update(dt);
            if (ev.moved) sound_.playMove();
            if (ev.ateFood) {
                sound_.playEat();
                int pts = computeFoodPoints(engine1P_.config().snakeLevel, engine1P_.config().mapLevel);
                std::string pop = "+" + std::to_string(pts);
                if (ev.bonusTimeAdded > 0.0f) {
                    pop += " +" + std::to_string(static_cast<int>(std::round(ev.bonusTimeAdded))) + "s";
                }
                spawnEatParticles(boardArea, engine1P_, ev.eatenPos, pop);
                if (settings_.restoreSinglePlayer) save1PSessionNow();
            }
            if (ev.crashed) {
                sound_.playCrash();
                shakeTimer_ = 0.28f;
            }
            if (settings_.restoreSinglePlayer && !engine1P_.isFinished()) {
                session1PSaveAccum_ += dt;
                if (session1PSaveAccum_ >= 0.5f) {
                    session1PSaveAccum_ = 0.0f;
                    save1PSessionNow();
                }
            }
        }
    }

    drawBoard(target, engine1P_, boardArea, false, dt);
    drawGameplayHud(target,
                    lay.headerTop,
                    lay.headerH,
                    engine1P_.score(),
                    false,
                    0,
                    false,
                    false,
                    timed,
                    engine1P_.remainingSeconds(),
                    false,
                    0,
                    settings_.ingameName);

    if (!paused1P_ && (delay1PRemaining_ > 0.0f || delayGoFlash1P_ > 0.0f)) {
        drawCountdownOverlay(target, boardArea, delay1PRemaining_, delayGoFlash1P_);
    }

    // Bottom-right Pause icon button (usable during gameplay AND during 1P countdown)
    if (!engine1P_.isFinished()) {
        const bool mobile = (windowW_ < 600.0f);
        const float pauseW = mobile ? 120.0f : 148.0f;
        const float pauseH = mobile ? 32.0f : 36.0f;
        sf::FloatRect pauseRect{{windowW_ - lay.marginX - pauseW, windowH_ - (pauseH + 8.0f)}, {pauseW, pauseH}};
        if (drawButton(target, text_, pauseRect, tr("game.pause_btn"),
                       {ButtonStyle::Variant::Secondary, IconType::Pause, false, mobile ? 13u : 14u, false, paused1P_},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, !paused1P_)) {
            sound_.playClick();
            trigger1PPauseToggle();
        }
    }

    if (paused1P_ && !engine1P_.isFinished()) {
        sf::RectangleShape dim({windowW_, windowH_});
        dim.setFillColor(sf::Color(5, 10, 20, 175));
        target.draw(dim);

        float boxW = std::min(520.0f, windowW_ - 40.0f);
        sf::FloatRect box{{(windowW_ - boxW) * 0.5f, (windowH_ - 240.0f) * 0.5f}, {boxW, 240.0f}};
        drawRoundedRect(target, box, 18.0f, theme::BgSurface, theme::Emerald, 1.8f);

        float bx = box.position.x + 28.0f;
        float bw = box.size.x - 56.0f;
        drawIcon(target, IconType::Pause, {bx + 14.0f, box.position.y + 38.0f}, 22.0f, theme::EmeraldBright);
        text_.draw(target, tr("game.pause_1p_title"), {bx + 36.0f, box.position.y + 24.0f},
                   21, theme::TextPrimary, true);
        std::string body = trFmt("game.pause_1p_body", {settings_.keyPause.label});
        text_.draw(target, text_.ellipsize(body, 14, bw, false),
                   {bx, box.position.y + 80.0f}, 14, theme::TextSecondary, false);

        float btnW = std::min(220.0f, bw);
        if (drawButton(target, text_, {{box.position.x + (boxW - btnW) * 0.5f, box.position.y + box.size.y - 68.0f}, {btnW, 46.0f}},
                       tr("common.continue"), {ButtonStyle::Variant::Primary, IconType::Play, true, 16},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            sound_.playClick();
            trigger1PPauseToggle();
        }
    }

    if (engine1P_.isFinished()) {
        SessionStore::clear1P(opts_.dataDir + "/session_1p.json");
        if (!result1PRecorded_) {
            result1PRecorded_ = true;
            last1PRank_ = Leaderboard::recordAndRank1P(
                opts_.dataDir + "/scores_1p.json",
                settings_.ingameName,
                engine1P_.score(),
                engine1P_.outcome() == GameOutcome::Won);
        }
        switchScreen(Screen::SingleResult);
    }
}

void App::renderSingleResult(sf::RenderTarget& target, float dt) {
    UiViewportMetrics m = uiMetrics();
    sf::FloatRect card = responsivePanelRect(m, 560.0f, m.isMobile() ? 500.0f : 520.0f, 132.0f);
    drawRoundedRect(target, card, 18.0f, theme::BgSurface, theme::BorderSubtle, 1.3f);

    float pad = m.isMobile() ? 18.0f : 32.0f;
    float x = card.position.x + pad;
    float w = card.size.x - pad * 2.0f;
    float y = card.position.y + 22.0f;

    bool won = (engine1P_.outcome() == GameOutcome::Won);
    std::string heading = won ? tr("result.win")
                              : (engine1P_.outcome() == GameOutcome::Timeout ? tr("result.timeout") : tr("result.gameover"));
    text_.draw(target, text_.ellipsize(heading, m.isMobile() ? 22 : 26, w, true), {x + w * 0.5f, y},
               m.isMobile() ? 22 : 26, won ? theme::EmeraldBright : theme::RoseSoft, true, TextAlign::Center);

    std::string scoreTitle = won ? trFmt("result.max_score", {std::to_string(last1PRank_.playerScore)})
                                 : trFmt("result.your_score", {std::to_string(last1PRank_.playerScore)});
    text_.draw(target, text_.ellipsize(scoreTitle, m.isMobile() ? 16 : 18, w, true), {x + w * 0.5f, y + 38.0f},
               m.isMobile() ? 16 : 18, theme::Gold, true, TextAlign::Center);

    text_.draw(target, tr("result.top5"), {x, y + 78.0f}, 14, theme::TextSecondary, true);

    float rowH = m.isMobile() ? 36.0f : 40.0f;
    float rowStep = m.isMobile() ? 42.0f : 48.0f;
    float ry = y + 106.0f;
    for (size_t i = 0; i < last1PRank_.top5.size(); ++i) {
        int rankNum = static_cast<int>(i + 1);
        bool isCurrent = (last1PRank_.inTop5 && rankNum == last1PRank_.playerRank);
        sf::FloatRect row{{x, ry}, {w, rowH}};
        drawRoundedRect(target, row, 10.0f,
                        isCurrent ? sf::Color(16, 185, 129, 52) : theme::BgInput,
                        isCurrent ? theme::Emerald : theme::BorderSubtle,
                        isCurrent ? 1.6f : 1.0f);
        std::string leftTxt = std::to_string(rankNum) + "   " + last1PRank_.top5[i].playerName;
        text_.draw(target, text_.ellipsize(leftTxt, 15, std::max(80.0f, w - 104.0f), isCurrent),
                   {row.position.x + 14.0f, ry + (rowH - 18.0f) * 0.45f}, 15,
                   isCurrent ? theme::EmeraldBright : theme::TextPrimary, isCurrent);
        text_.draw(target, std::to_string(last1PRank_.top5[i].score),
                   {row.position.x + w - 14.0f, ry + (rowH - 18.0f) * 0.45f}, 15,
                   isCurrent ? theme::EmeraldBright : theme::TextPrimary, true, TextAlign::Right);
        ry += rowStep;
    }

    if (!last1PRank_.inTop5) {
        text_.draw(target, "...", {x + w * 0.5f, ry - 6.0f}, 18, theme::TextMuted, true, TextAlign::Center);
        ry += 22.0f;
        sf::FloatRect row{{x, ry}, {w, rowH}};
        drawRoundedRect(target, row, 10.0f, sf::Color(16, 185, 129, 52), theme::Emerald, 1.6f);
        std::string rankPrefix = (last1PRank_.playerRank > 0) ? std::to_string(last1PRank_.playerRank) : "-";
        std::string leftTxt = rankPrefix + "   " + settings_.ingameName;
        text_.draw(target, text_.ellipsize(leftTxt, 15, std::max(80.0f, w - 104.0f), true),
                   {row.position.x + 14.0f, ry + (rowH - 18.0f) * 0.45f}, 15, theme::EmeraldBright, true);
        text_.draw(target, std::to_string(last1PRank_.playerScore),
                   {row.position.x + w - 14.0f, ry + (rowH - 18.0f) * 0.45f}, 15, theme::EmeraldBright, true, TextAlign::Right);
    }

    float btnY = card.position.y + card.size.y - 60.0f;
    float btnW = std::min(210.0f, (w - 12.0f) * 0.5f);
    if (drawButton(target, text_, {{x, btnY}, {btnW, 46.0f}}, tr("result.replay"),
                   {ButtonStyle::Variant::Primary, IconType::Play, true, m.isMobile() ? 14u : 15u},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        pending1PConfig_.seed = 0;
        startSinglePlayerMatch();
    }
    if (drawButton(target, text_, {{x + w - btnW, btnY}, {btnW, 46.0f}}, tr("result.main_menu"),
                   {ButtonStyle::Variant::Secondary, IconType::Back, true, m.isMobile() ? 14u : 15u},
                   nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
        switchScreen(Screen::MainMenu);
    }
}

void App::renderGameplay2P(sf::RenderTarget& target, float dt) {
    auto snap = p2p_.snapshot();
    bool timed = (engine2P_.config().timeMode == TimeMode::Timed);
    GameplayLayout lay = computeGameplayLayout(true, timed, windowW_, windowH_);
    sf::FloatRect boardArea = lay.boardArea;

    const bool isInMatch = (snap.status == P2PStatus::InMatch);
    const bool isPaused2P = isInMatch && (snap.pausePhase == P2PPausePhase::Paused);
    const bool isWaitingReconnect = (snap.status == P2PStatus::WaitingReconnect);
    const bool isAborted = (snap.status == P2PStatus::MatchAborted);

    if (isInMatch && !isPaused2P && !engine2P_.isFinished()) {
        if (delay2PRemaining_ > 0.0f) {
            delay2PRemaining_ -= dt;
            if (delay2PRemaining_ <= 0.0f) {
                delay2PRemaining_ = 0.0f;
                delayGoFlash2P_ = 0.55f;
            }
        } else {
            if (delayGoFlash2P_ > 0.0f) {
                delayGoFlash2P_ = std::max(0.0f, delayGoFlash2P_ - dt);
            }
            StepEvents ev = engine2P_.update(dt);
            if (ev.moved) sound_.playMove();
            if (ev.ateFood) {
                sound_.playEat();
                int pts = computeFoodPoints(engine2P_.config().snakeLevel, engine2P_.config().mapLevel);
                spawnEatParticles(boardArea, engine2P_, ev.eatenPos, "+" + std::to_string(pts));
            }
            if (ev.crashed) {
                sound_.playCrash();
                shakeTimer_ = 0.28f;
            }
        }
        if (snap.lobbyConfig.reconnectWaitSec > 0) {
            session2PSaveAccum_ += dt;
            if (session2PSaveAccum_ >= 0.5f) {
                session2PSaveAccum_ = 0.0f;
                save2PReconnectNow();
            }
        }
    }

    if (isInMatch) {
        std::vector<Vec2i> bodyVec(engine2P_.snake().begin(), engine2P_.snake().end());
        p2p_.publishLocalGameState(bodyVec,
                                   engine2P_.food(),
                                   engine2P_.hasFood(),
                                   engine2P_.score(),
                                   engine2P_.remainingSeconds(),
                                   engine2P_.outcome(),
                                   engine2P_.currentDirection(),
                                   0.0f);
    }

    if (snap.remoteState.valid) {
        remoteView2P_.applyRemoteSnapshot(snap.remoteState.body,
                                          snap.remoteState.food,
                                          snap.remoteState.hasFood,
                                          snap.remoteState.score,
                                          snap.remoteState.remainingSeconds,
                                          snap.remoteState.outcome,
                                          snap.remoteState.dir);
    }

    const SnakeEngine& activeBoard = spectating2P_ ? remoteView2P_ : engine2P_;
    drawBoard(target, activeBoard, boardArea, spectating2P_, dt);

    bool myDone = engine2P_.isFinished();
    bool oppDone = snap.remoteState.valid && (snap.remoteState.outcome != GameOutcome::Playing);
    int oppScore = snap.remoteState.valid ? snap.remoteState.score : 0;
    float displayRemSec = spectating2P_ && snap.remoteState.valid ? snap.remoteState.remainingSeconds
                                                                 : engine2P_.remainingSeconds();
    int displayPing = spectating2P_ ? snap.opponentPingMs : snap.myPingMs;

    std::string badge = spectating2P_
                            ? trFmt("hud.spectating", {snap.opponentName})
                            : (snap.myName + "  vs  " + snap.opponentName);
    drawGameplayHud(target,
                    lay.headerTop,
                    lay.headerH,
                    engine2P_.score(),
                    true,
                    oppScore,
                    myDone && spectating2P_,
                    oppDone && !spectating2P_,
                    timed,
                    displayRemSec,
                    true,
                    displayPing,
                    badge);

    if (isInMatch && !isPaused2P && (delay2PRemaining_ > 0.0f || delayGoFlash2P_ > 0.0f)) {
        drawCountdownOverlay(target, boardArea, delay2PRemaining_, delayGoFlash2P_);
    }

    // Bottom-right Pause button (+ pending pause request indicator)
    if (isInMatch && !myDone && !spectating2P_) {
        const bool mobile = (windowW_ < 600.0f);
        const float pauseW = mobile ? 120.0f : 148.0f;
        const float pauseH = mobile ? 32.0f : 36.0f;
        sf::FloatRect pauseRect{{windowW_ - lay.marginX - pauseW, windowH_ - (pauseH + 8.0f)}, {pauseW, pauseH}};
        bool litUp = (snap.pausePhase == P2PPausePhase::WaitingConfirm &&
                      (snap.pauseRequestedByMe || snap.pauseRequestedByOpp));
        if (snap.pausePhase == P2PPausePhase::WaitingConfirm) {
            int remSec = static_cast<int>(std::ceil(std::max(0.0f, snap.pauseConfirmRemainingSec)));
            std::string note = snap.pauseRequestedByOpp
                                   ? trFmt("game.pause_opp_req", {snap.opponentName, std::to_string(remSec)})
                                   : trFmt("game.pause_wait_opp", {snap.opponentName, std::to_string(remSec)});
            if (windowW_ >= 680.0f) {
                float maxNoteW = std::max(120.0f, pauseRect.position.x - (lay.marginX + 120.0f));
                text_.draw(target, text_.ellipsize(note, 13, maxNoteW, true),
                           {pauseRect.position.x - 14.0f, pauseRect.position.y + 8.0f},
                           13, theme::Gold, true, TextAlign::Right);
            } else {
                text_.draw(target, text_.ellipsize(note, 12, windowW_ - lay.marginX * 2.0f, true),
                           {windowW_ - lay.marginX, pauseRect.position.y - 20.0f},
                           12, theme::Gold, true, TextAlign::Right);
            }
        }
        bool canClickPause = !isPaused2P && delay2PRemaining_ <= 0.0f;
        if (drawButton(target, text_, pauseRect, tr("game.pause_btn"),
                       {ButtonStyle::Variant::Secondary, IconType::Pause, false, mobile ? 13u : 14u, false, litUp},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, canClickPause)) {
            sound_.playClick();
            trigger2PPauseAction();
        }
    }

    // 1. Abrupt Disconnect / Reconnect Timeout Abort Modal
    if (isAborted) {
        SessionStore::clear2P(opts_.dataDir + "/session_2p_reconnect.json");
        sf::RectangleShape dim({windowW_, windowH_});
        dim.setFillColor(sf::Color(5, 10, 20, 195));
        target.draw(dim);

        float boxW = std::min(560.0f, windowW_ - 40.0f);
        sf::FloatRect box{{(windowW_ - boxW) * 0.5f, (windowH_ - 220.0f) * 0.5f}, {boxW, 220.0f}};
        drawRoundedRect(target, box, 18.0f, theme::BgSurface, theme::Rose, 1.8f);

        std::string msg = (snap.disconnectReason == P2PDisconnectReason::ReconnectTimeout)
                              ? trFmt("p2p.reconnect_timeout", {snap.opponentName})
                              : trFmt("p2p.abrupt_no_wait", {snap.opponentName});
        text_.draw(target, text_.ellipsize(msg, 15, boxW - 48.0f, true),
                   {box.position.x + boxW * 0.5f, box.position.y + 66.0f}, 15, theme::RoseSoft, true, TextAlign::Center);

        float btnW = 180.0f;
        if (drawButton(target, text_, {{box.position.x + (boxW - btnW) * 0.5f, box.position.y + box.size.y - 68.0f}, {btnW, 46.0f}},
                       tr("common.ok"), {ButtonStyle::Variant::Primary, IconType::Check, true, 15},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            sound_.playClick();
            if (snap.role == P2PRole::Host) {
                p2p_.requestReturnToLobby();
                lobbyDraftConfig_ = snap.lobbyConfig;
                lobbyInfoScrollY_ = 0.0f;
                switchScreen(Screen::MultiLobby);
            } else {
                p2p_.leaveRoom();
                switchScreen(Screen::MainMenu);
            }
        }
        return;
    }

    // 2. Waiting for Opponent Reconnect Modal
    if (isWaitingReconnect) {
        sf::RectangleShape dim({windowW_, windowH_});
        dim.setFillColor(sf::Color(5, 10, 20, 185));
        target.draw(dim);

        float boxW = std::min(580.0f, windowW_ - 40.0f);
        sf::FloatRect box{{(windowW_ - boxW) * 0.5f, (windowH_ - 190.0f) * 0.5f}, {boxW, 190.0f}};
        drawRoundedRect(target, box, 18.0f, theme::BgSurface, theme::Gold, 1.8f);

        int sec = static_cast<int>(std::ceil(std::max(0.0f, snap.reconnectRemainingSec)));
        std::string msg = trFmt("p2p.waiting_reconnect", {snap.opponentName, std::to_string(sec)});
        text_.draw(target, text_.ellipsize(msg, 16, boxW - 48.0f, true),
                   {box.position.x + boxW * 0.5f, box.position.y + 78.0f}, 16, theme::Gold, true, TextAlign::Center);
        return;
    }

    // 3. 2P Mutual Pause Modal
    if (isPaused2P) {
        sf::RectangleShape dim({windowW_, windowH_});
        dim.setFillColor(sf::Color(5, 10, 20, 180));
        target.draw(dim);

        float boxW = std::min(560.0f, windowW_ - 40.0f);
        sf::FloatRect box{{(windowW_ - boxW) * 0.5f, (windowH_ - 280.0f) * 0.5f}, {boxW, 280.0f}};
        drawRoundedRect(target, box, 18.0f, theme::BgSurface, theme::Emerald, 1.8f);

        float bx = box.position.x + 28.0f;
        float bw = box.size.x - 56.0f;
        drawIcon(target, IconType::Pause, {bx + 14.0f, box.position.y + 36.0f}, 22.0f, theme::EmeraldBright);
        text_.draw(target, tr("game.pause_1p_title"), {bx + 36.0f, box.position.y + 22.0f}, 21, theme::TextPrimary, true);
        std::string body = trFmt("game.pause_2p_body", {settings_.keyPause.label});
        text_.draw(target, text_.ellipsize(body, 14, bw, false),
                   {bx, box.position.y + 68.0f}, 14, theme::TextSecondary, false);

        std::string myStat = snap.myResumeReady ? tr("game.resume_ready_you") : tr("game.resume_wait_you");
        std::string oppStat = snap.oppResumeReady
                                  ? trFmt("game.resume_ready_opp", {snap.opponentName})
                                  : trFmt("game.resume_wait_opp", {snap.opponentName});
        sf::FloatRect s1{{bx, box.position.y + 108.0f}, {bw, 34.0f}};
        drawRoundedRect(target, s1, 8.0f, theme::BgInput, snap.myResumeReady ? theme::Emerald : theme::BorderSubtle, 1.0f);
        text_.draw(target, myStat, {bx + 14.0f, s1.position.y + 7.0f}, 14,
                   snap.myResumeReady ? theme::EmeraldBright : theme::TextSecondary, snap.myResumeReady);

        sf::FloatRect s2{{bx, box.position.y + 150.0f}, {bw, 34.0f}};
        drawRoundedRect(target, s2, 8.0f, theme::BgInput, snap.oppResumeReady ? theme::Sky : theme::BorderSubtle, 1.0f);
        text_.draw(target, oppStat, {bx + 14.0f, s2.position.y + 7.0f}, 14,
                   snap.oppResumeReady ? theme::Sky : theme::TextSecondary, snap.oppResumeReady);

        float btnW = std::min(220.0f, bw);
        if (drawButton(target, text_, {{box.position.x + (boxW - btnW) * 0.5f, box.position.y + box.size.y - 66.0f}, {btnW, 46.0f}},
                       tr("common.continue"), {ButtonStyle::Variant::Primary, IconType::Play, true, 16},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt, !snap.myResumeReady)) {
            sound_.playClick();
            p2p_.confirmResume();
        }
        return;
    }

    bool someoneWon = (engine2P_.outcome() == GameOutcome::Won) ||
                      (snap.remoteState.valid && snap.remoteState.outcome == GameOutcome::Won);
    bool bothFinished = myDone && (oppDone || !snap.opponentConnected);

    if (myDone && !someoneWon && !bothFinished && !spectating2P_) {
        sf::RectangleShape dim({windowW_, windowH_});
        dim.setFillColor(sf::Color(5, 10, 20, 165));
        target.draw(dim);

        float boxW = std::min(440.0f, windowW_ - 40.0f);
        sf::FloatRect box{{(windowW_ - boxW) * 0.5f, (windowH_ - 190.0f) * 0.5f - 20.0f}, {boxW, 190.0f}};
        drawRoundedRect(target, box, 16.0f, theme::BgSurface, theme::Sky, 1.6f);
        text_.draw(target,
                   engine2P_.outcome() == GameOutcome::Timeout ? tr("p2p.timeout") : tr("p2p.crashed"),
                   {box.position.x + boxW * 0.5f, box.position.y + 32.0f}, 20, theme::RoseSoft, true, TextAlign::Center);
        text_.draw(target, trFmt("p2p.cur_score", {std::to_string(engine2P_.score())}),
                   {box.position.x + boxW * 0.5f, box.position.y + 68.0f}, 16, theme::Gold, true, TextAlign::Center);

        float btnW = std::min(310.0f, boxW - 48.0f);
        if (drawButton(target, text_, {{box.position.x + (boxW - btnW) * 0.5f, box.position.y + 116.0f}, {btnW, 50.0f}},
                       tr("p2p.spectate"), {ButtonStyle::Variant::Primary, IconType::Eye, true, 16},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            spectating2P_ = true;
        }
    }

    if (someoneWon || bothFinished) {
        SessionStore::clear2P(opts_.dataDir + "/session_2p_reconnect.json");
        if (!match2PHistorySaved_) {
            match2PHistorySaved_ = true;
            std::string winName;
            int winScore = 0;
            std::string loseName;
            int loseScore = 0;

            if (engine2P_.outcome() == GameOutcome::Won) {
                winName = snap.myName;
                winScore = engine2P_.score();
                loseName = snap.opponentName;
                loseScore = oppScore;
                p2pWinnerBanner_ = trFmt("p2p.won_max", {winName, std::to_string(winScore)});
            } else if (snap.remoteState.valid && snap.remoteState.outcome == GameOutcome::Won) {
                winName = snap.opponentName;
                winScore = oppScore;
                loseName = snap.myName;
                loseScore = engine2P_.score();
                p2pWinnerBanner_ = trFmt("p2p.won_max", {winName, std::to_string(winScore)});
            } else if (engine2P_.score() > oppScore) {
                winName = snap.myName;
                winScore = engine2P_.score();
                loseName = snap.opponentName;
                loseScore = oppScore;
                p2pWinnerBanner_ = trFmt("p2p.won", {winName, std::to_string(winScore)});
            } else if (oppScore > engine2P_.score()) {
                winName = snap.opponentName;
                winScore = oppScore;
                loseName = snap.myName;
                loseScore = engine2P_.score();
                p2pWinnerBanner_ = trFmt("p2p.won", {winName, std::to_string(winScore)});
            } else {
                winName = tr("p2p.tie_label");
                p2pWinnerBanner_ = trFmt("p2p.tie", {std::to_string(engine2P_.score())});
                loseName = snap.opponentName;
                loseScore = oppScore;
            }
            p2pLoserSummary_ = trFmt("p2p.loser_score", {loseName, std::to_string(loseScore)});

            OnlineMatchRecord rec;
            rec.timestamp = Leaderboard::currentIsoTimestamp();
            rec.myName = snap.myName;
            rec.opponentName = snap.opponentName;
            rec.myScore = engine2P_.score();
            rec.opponentScore = oppScore;
            rec.winnerName = winName;
            rec.modeSummary = (engine2P_.config().timeMode == TimeMode::Timed ? "Timed" : "Untimed");
            Leaderboard::appendOnlineMatch(opts_.dataDir + "/online_history.json", rec);
        }

        sf::RectangleShape dim({windowW_, windowH_});
        dim.setFillColor(sf::Color(5, 10, 20, 190));
        target.draw(dim);

        float boxW = std::min(620.0f, windowW_ - 40.0f);
        sf::FloatRect box{{(windowW_ - boxW) * 0.5f, (windowH_ - 300.0f) * 0.5f}, {boxW, 300.0f}};
        drawRoundedRect(target, box, 18.0f, theme::BgSurface, theme::Emerald, 1.8f);

        text_.draw(target, text_.ellipsize(p2pWinnerBanner_, windowW_ < 600.0f ? 18 : 22, boxW - 36.0f, true),
                   {box.position.x + boxW * 0.5f, box.position.y + 52.0f},
                   windowW_ < 600.0f ? 18 : 22, theme::EmeraldBright, true, TextAlign::Center);

        float loseW = std::min(320.0f, boxW - 44.0f);
        sf::FloatRect loseBox{{box.position.x + (boxW - loseW) * 0.5f, box.position.y + 118.0f}, {loseW, 44.0f}};
        drawRoundedRect(target, loseBox, 10.0f, theme::BgInput, theme::BorderSubtle, 1.0f);
        text_.draw(target, text_.ellipsize(p2pLoserSummary_, 14, loseW - 20.0f, false),
                   {box.position.x + boxW * 0.5f, loseBox.position.y + 12.0f},
                   14, theme::TextSecondary, false, TextAlign::Center);

        float btnW = std::min(240.0f, boxW - 60.0f);
        if (drawButton(target, text_, {{box.position.x + (boxW - btnW) * 0.5f, box.position.y + 210.0f}, {btnW, 50.0f}},
                       tr("p2p.return"), {ButtonStyle::Variant::Primary, IconType::Back, true, 16},
                       nextBtn(), mousePos_, mousePressedEdge_, mouseDown_, dt)) {
            p2p_.requestReturnToLobby();
            lobbyDraftConfig_ = snap.lobbyConfig;
            lobbyInfoScrollY_ = 0.0f;
            switchScreen(Screen::MultiLobby);
        }
    }
}

} // namespace snake::ui
