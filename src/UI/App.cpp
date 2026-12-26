#include "UI/App.hpp"
#include "Core/DataMigrator.hpp"
#include "Core/I18n.hpp"
#include "Core/Utf8Utils.hpp"
#include "UI/LogoRenderer.hpp"
#include "UI/Theme.hpp"
#include "UI/WindowFocus.hpp"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <nlohmann/json.hpp>
#include <thread>

namespace snake::ui {

namespace {

int jsKeyToSfmlKey(const std::string& codeOrKey) {
    using K = sf::Keyboard::Key;
    if (codeOrKey == "ArrowLeft") return static_cast<int>(K::Left);
    if (codeOrKey == "ArrowRight") return static_cast<int>(K::Right);
    if (codeOrKey == "ArrowUp") return static_cast<int>(K::Up);
    if (codeOrKey == "ArrowDown") return static_cast<int>(K::Down);
    if (codeOrKey == "Space" || codeOrKey == " ") return static_cast<int>(K::Space);
    if (codeOrKey == "Enter") return static_cast<int>(K::Enter);
    if (codeOrKey == "Escape") return static_cast<int>(K::Escape);
    if (codeOrKey == "Backspace") return static_cast<int>(K::Backspace);
    if (codeOrKey == "Tab") return static_cast<int>(K::Tab);
    if (codeOrKey.size() == 4 && codeOrKey.rfind("Key", 0) == 0) {
        char c = codeOrKey[3];
        if (c >= 'A' && c <= 'Z') return static_cast<int>(K::A) + (c - 'A');
    }
    if (codeOrKey.size() == 6 && codeOrKey.rfind("Digit", 0) == 0) {
        char c = codeOrKey[5];
        if (c >= '0' && c <= '9') return static_cast<int>(K::Num0) + (c - '0');
    }
    if (codeOrKey.size() == 1) {
        char c = codeOrKey[0];
        if (c >= 'a' && c <= 'z') return static_cast<int>(K::A) + (c - 'a');
        if (c >= 'A' && c <= 'Z') return static_cast<int>(K::A) + (c - 'A');
        if (c >= '0' && c <= '9') return static_cast<int>(K::Num0) + (c - '0');
    }
    return static_cast<int>(K::Unknown);
}

const char* screenNameStr(Screen s) {
    switch (s) {
        case Screen::MainMenu: return "MainMenu";
        case Screen::Settings: return "Settings";
        case Screen::About: return "About";
        case Screen::EnterName: return "EnterName";
        case Screen::ModeSelect: return "ModeSelect";
        case Screen::SingleTimeMode: return "SingleTimeMode";
        case Screen::SingleTimeSource: return "SingleTimeSource";
        case Screen::SingleFoodMode: return "SingleFoodMode";
        case Screen::SingleSnakeLevel: return "SingleSnakeLevel";
        case Screen::SingleMapSize: return "SingleMapSize";
        case Screen::SingleMapLevel: return "SingleMapLevel";
        case Screen::SingleDelay: return "SingleDelay";
        case Screen::Gameplay1P: return "Gameplay1P";
        case Screen::SingleResult: return "SingleResult";
        case Screen::MultiMenu: return "MultiMenu";
        case Screen::MultiJoinCode: return "MultiJoinCode";
        case Screen::MultiLobby: return "MultiLobby";
        case Screen::Gameplay2P: return "Gameplay2P";
    }
    return "Unknown";
}

} // namespace

App::App(const AppOptions& opts) : opts_(opts) {}

void App::saveSettingsNow() {
    settings_.saveToFile(opts_.dataDir + "/setting.json");
}

void App::applyAudioAndFps(sf::RenderWindow& window) {
    sound_.applyVolumes(settings_.musicVolume,
                        settings_.moveVolume,
                        settings_.eatVolume,
                        settings_.crashVolume);
    if (appliedFps_ != settings_.targetFps) {
        appliedFps_ = settings_.targetFps;
        if (!opts_.headless) {
            window.setFramerateLimit(static_cast<unsigned int>(appliedFps_));
        }
    }
}

bool App::shouldShowLogo(Screen s) const {
    return s != Screen::MultiLobby && s != Screen::Gameplay1P && s != Screen::Gameplay2P;
}

void App::switchScreen(Screen next) {
    screen_ = next;
    screenFade_ = 0.0f;
    fpsDrop_.open = false;
    scorePosDrop_.open = false;
    foodShapeDrop_.open = false;
    langDrop_.open = false;
    restore1PDrop_.open = false;
    singleDelayDrop_.open = false;
    lobbyPauseWaitDrop_.open = false;
    lobbyDelayDrop_.open = false;
    lobbyReconnectDrop_.open = false;
    for (auto& d : colorDrops_) d.open = false;
}

sf::View App::computeUiView() const {
    if (screen_ == Screen::Gameplay1P || screen_ == Screen::Gameplay2P) {
        return sf::View(sf::FloatRect({0.0f, 0.0f}, {windowW_, windowH_}));
    }
    UiViewportMetrics m = uiMetrics();
    return sf::View(sf::FloatRect({0.0f, 0.0f}, {m.viewW, m.viewH}));
}

sf::Vector2f App::mapPixelToCurrentView(sf::Vector2i pixel) const {
    sf::View v = computeUiView();
    float nx = static_cast<float>(pixel.x) / std::max(1.0f, windowW_);
    float ny = static_cast<float>(pixel.y) / std::max(1.0f, windowH_);
    return {
        v.getCenter().x + (nx - 0.5f) * v.getSize().x,
        v.getCenter().y + (ny - 0.5f) * v.getSize().y
    };
}

static sf::Vector2u clampBridgeTargetSize(unsigned int w, unsigned int h) {
    unsigned int maxTex = sf::Texture::getMaximumSize();
    if (maxTex < 256u) maxTex = 1024u;
    unsigned int tw = std::max(1u, w);
    unsigned int th = std::max(1u, h);
    if (tw > maxTex || th > maxTex) {
        double scale = static_cast<double>(maxTex) / static_cast<double>(std::max(tw, th));
        tw = std::max(1u, static_cast<unsigned int>(tw * scale));
        th = std::max(1u, static_cast<unsigned int>(th * scale));
    }
    return {tw, th};
}

void App::handleResize(unsigned int w, unsigned int h) {
    windowW_ = static_cast<float>(std::max(320u, w));
    windowH_ = static_cast<float>(std::max(420u, h));
    if (bridge_.isRunning()) {
        auto sz = clampBridgeTargetSize(static_cast<unsigned int>(windowW_), static_cast<unsigned int>(windowH_));
        if (!bridgeTarget_.resize(sz) && (sz.x > 800u || sz.y > 520u)) {
            (void)bridgeTarget_.resize({std::min(sz.x, 800u), std::min(sz.y, 520u)});
        }
    }
}

int App::run() {
    I18n::instance().init(opts_.assetsDir);
    DataMigrator::migrateAll(opts_.dataDir);
    settings_ = GameSettings::defaults();
    settings_.loadFromFile(opts_.dataDir + "/setting.json");
    if (!I18n::instance().setLanguage(settings_.language)) {
        settings_.language = "vi";
        I18n::instance().setLanguage("vi");
    }

    nameInput_.filter = TextFilterMode::AnyUtf8;
    nameInput_.maxChars = 28;
    nameInput_.setValue(settings_.ingameName);

    firstTimeNameInput_.filter = TextFilterMode::AnyUtf8;
    firstTimeNameInput_.maxChars = 28;

    customMinInput_.filter = TextFilterMode::DigitsOnly;
    customMinInput_.maxChars = 2;
    customMinInput_.setValue("02");
    customSecInput_.filter = TextFilterMode::DigitsOnly;
    customSecInput_.maxChars = 2;
    customSecInput_.setValue("00");

    lobbyMinInput_.filter = TextFilterMode::DigitsOnly;
    lobbyMinInput_.maxChars = 2;
    lobbyMinInput_.setValue("02");
    lobbySecInput_.filter = TextFilterMode::DigitsOnly;
    lobbySecInput_.maxChars = 2;
    lobbySecInput_.setValue("00");

    lobbyPauseCustomInput_.filter = TextFilterMode::DigitsOnly;
    lobbyPauseCustomInput_.maxChars = 3;
    lobbyPauseCustomInput_.setValue("30");
    lobbyReconnectCustomInput_.filter = TextFilterMode::DigitsOnly;
    lobbyReconnectCustomInput_.maxChars = 3;
    lobbyReconnectCustomInput_.setValue("120");

    joinCodeInput_.filter = TextFilterMode::DigitsOnly;
    joinCodeInput_.maxChars = 6;
    joinIpInput_.filter = TextFilterMode::IpAddress;
    joinIpInput_.maxChars = 15;

    for (int i = 0; i < 5; ++i) {
        colorHexInputs_[i].filter = TextFilterMode::HexColor;
        colorHexInputs_[i].maxChars = 7;
    }
    colorHexInputs_[0].setValue(settings_.snakeColor.toHex());
    colorHexInputs_[1].setValue(settings_.wallColor.toHex());
    colorHexInputs_[2].setValue(settings_.foodColor.toHex());
    colorHexInputs_[3].setValue(settings_.scoreColor.toHex());
    colorHexInputs_[4].setValue(settings_.timerColor.toHex());

    text_.init(opts_.assetsDir);
    if (!opts_.headless) {
        sound_.init();
        sound_.applyVolumes(settings_.musicVolume,
                            settings_.moveVolume,
                            settings_.eatVolume,
                            settings_.crashVolume);
        sound_.startMusic();
    }

    windowW_ = theme::kWindowW;
    windowH_ = theme::kWindowH;
    const unsigned int W = static_cast<unsigned int>(windowW_);
    const unsigned int H = static_cast<unsigned int>(windowH_);

    sf::RenderWindow window;
    if (!opts_.headless) {
        window.create(sf::VideoMode({W, H}), "Snake Arena", sf::Style::Default);
        sf::Image iconImg;
        if (iconImg.loadFromFile(opts_.assetsDir + "/icons/app_icon.png")) {
            window.setIcon(iconImg.getSize(), iconImg.getPixelsPtr());
        }
        appliedFps_ = settings_.targetFps;
        window.setFramerateLimit(static_cast<unsigned int>(appliedFps_));
        auto sz = window.getSize();
        windowW_ = static_cast<float>(std::max(640u, sz.x));
        windowH_ = static_cast<float>(std::max(460u, sz.y));
    }

    // First-time launch: if no valid ingame name is saved in setting.json, prompt immediately!
    if (!validateIngameName(settings_.ingameName).valid) {
        enterNameFromStartup_ = true;
        firstTimeNameInput_.value.clear();
        firstTimeNameInput_.focused = true;
        firstTimeNameError_.clear();
        screen_ = Screen::EnterName;
    } else {
        // Check for active 2P reconnect session first, then 1P crash-restore session
        MultiReconnectRecord rec2p;
        std::string rec2pPath = opts_.dataDir + "/session_2p_reconnect.json";
        if (SessionStore::load2P(rec2pPath, rec2p)) {
            int64_t nowEpoch = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::system_clock::now().time_since_epoch())
                                   .count();
            int64_t ageMs = nowEpoch - rec2p.savedAtEpochMs;
            if (rec2p.reconnectWaitSec > 0 && ageMs >= 0 &&
                ageMs <= static_cast<int64_t>(rec2p.reconnectWaitSec) * 1000LL) {
                pendingReconnect2P_ = rec2p;
                if (p2p_.attemptReconnect(rec2p, 2000)) {
                    startup2PReconnecting_ = true;
                } else {
                    SessionStore::clear2P(rec2pPath);
                }
            } else {
                SessionStore::clear2P(rec2pPath);
            }
        }
        if (!startup2PReconnecting_) {
            checkPending1PRestoreOnStartup();
        }
    }

    // Start parallel non-blocking check for newer game version on GitHub
    updateChecker_.startCheckAsync(opts_.updateUrl);

    if (opts_.testBridgePort > 0) {
        auto sz = clampBridgeTargetSize(W, H);
        if (!bridgeTarget_.resize(sz) && (sz.x > 800u || sz.y > 520u)) {
            (void)bridgeTarget_.resize({std::min(sz.x, 800u), std::min(sz.y, 520u)});
        }
        bridge_.start(opts_.testBridgePort, static_cast<int>(W), static_cast<int>(H));
    }

    auto lastTime = std::chrono::steady_clock::now();

    while (!shouldQuit_ && (opts_.headless || window.isOpen())) {
        mousePressedEdge_ = false;
        wheelDeltaAccum_ = 0.0f;

        if (!opts_.headless) {
            processWindowEvents(window);
        }
        if (bridge_.isRunning()) {
            processBridgeInputs(opts_.headless ? nullptr : &window);
        }
        if (opts_.singleInstance && opts_.singleInstance->consumeActivationRequest()) {
            ++windowActivationCount_;
            if (!opts_.headless) {
                bringAppWindowToFront(window);
            }
        }
        mousePos_ = mapPixelToCurrentView(rawMousePixel_);

        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;
        dt = std::clamp(dt, 0.0001f, 0.05f);

        update(dt);
        if (!opts_.headless) {
            applyAudioAndFps(window);
        }

        if (bridge_.isRunning()) {
            bridgeTarget_.clear(theme::BgBase);
            render(bridgeTarget_, dt);
            bridgeTarget_.display();

            bridgePublishAccum_ += dt;
            if (bridgePublishAccum_ >= 0.03f) {
                bridgePublishAccum_ = 0.0f;
                sf::Image img = bridgeTarget_.getTexture().copyToImage();
                bridge_.publishFrameRGBA(img.getPixelsPtr(),
                                         static_cast<int>(bridgeTarget_.getSize().x),
                                         static_cast<int>(bridgeTarget_.getSize().y));
                bridge_.publishStateJson(buildBridgeStateJson());
            }

            if (!opts_.headless) {
                window.clear(theme::BgBase);
                render(window, 0.0f);
                window.display();
            } else {
                int targetMs = (settings_.targetFps == 60) ? 16 : 33;
                std::this_thread::sleep_for(std::chrono::milliseconds(targetMs));
            }
        } else {
            window.clear(theme::BgBase);
            render(window, dt);
            window.display();
        }
    }

    bridge_.stop();
    if (screen_ == Screen::Gameplay1P && !engine1P_.isFinished() && settings_.restoreSinglePlayer) {
        save1PSessionNow();
    }
    if (screen_ == Screen::Gameplay2P && !engine2P_.isFinished()) {
        auto snap = p2p_.snapshot();
        if (snap.status == P2PStatus::InMatch && snap.lobbyConfig.reconnectWaitSec > 0) {
            save2PReconnectNow();
        } else {
            SessionStore::clear2P(opts_.dataDir + "/session_2p_reconnect.json");
        }
        p2p_.notifyAbruptExitDuringMatch();
    } else {
        p2p_.leaveRoom();
    }
    sound_.stopMusic();
    return 0;
}

void App::checkPending1PRestoreOnStartup() {
    std::string sessPath = opts_.dataDir + "/session_1p.json";
    if (!settings_.restoreSinglePlayer) {
        SessionStore::clear1P(sessPath);
        return;
    }
    SingleSessionRecord rec;
    if (SessionStore::load1P(sessPath, rec)) {
        pendingRestore1P_ = std::move(rec);
        showRestore1PModal_ = true;
    } else {
        SessionStore::clear1P(sessPath);
    }
}

void App::processWindowEvents(sf::RenderWindow& window) {
    while (const std::optional event = window.pollEvent()) {
        if (event->is<sf::Event::Closed>()) {
            window.close();
        } else if (const auto* rs = event->getIf<sf::Event::Resized>()) {
            handleResize(rs->size.x, rs->size.y);
        } else if (const auto* mm = event->getIf<sf::Event::MouseMoved>()) {
            rawMousePixel_ = mm->position;
        } else if (const auto* mp = event->getIf<sf::Event::MouseButtonPressed>()) {
            if (mp->button == sf::Mouse::Button::Left) {
                rawMousePixel_ = mp->position;
                mouseDown_ = true;
                mousePressedEdge_ = true;
            }
        } else if (const auto* mr = event->getIf<sf::Event::MouseButtonReleased>()) {
            if (mr->button == sf::Mouse::Button::Left) {
                rawMousePixel_ = mr->position;
                mouseDown_ = false;
            }
        } else if (const auto* kp = event->getIf<sf::Event::KeyPressed>()) {
            handleKeyPressed(static_cast<int>(kp->code), kp->control, kp->shift);
        } else if (const auto* mw = event->getIf<sf::Event::MouseWheelScrolled>()) {
            if (mw->wheel == sf::Mouse::Wheel::Vertical) {
                wheelDeltaAccum_ += mw->delta;
            }
        } else if (const auto* te = event->getIf<sf::Event::TextEntered>()) {
            char32_t cp = te->unicode;
            // Control chars (< 32, including Backspace=8 and Ctrl+A/C/V/X=1..26) are handled in KeyPressed
            if (cp >= 32 && cp != 127) {
                handleTextEntered(encodeUtf8Codepoint(cp));
            }
        }
    }
}

void App::processBridgeInputs(sf::RenderWindow* window) {
    auto events = bridge_.drainInputs();
    for (const auto& ev : events) {
        switch (ev.type) {
            case BridgeInputEvent::Type::MouseMove:
                rawMousePixel_ = {ev.x, ev.y};
                break;
            case BridgeInputEvent::Type::MouseDown:
                rawMousePixel_ = {ev.x, ev.y};
                mouseDown_ = true;
                mousePressedEdge_ = true;
                break;
            case BridgeInputEvent::Type::MouseUp:
                rawMousePixel_ = {ev.x, ev.y};
                mouseDown_ = false;
                break;
            case BridgeInputEvent::Type::MouseWheel:
                rawMousePixel_ = {ev.x, ev.y};
                wheelDeltaAccum_ += ev.wheelDelta;
                break;
            case BridgeInputEvent::Type::KeyPress: {
                int code = jsKeyToSfmlKey(ev.keyName);
                if (code != static_cast<int>(sf::Keyboard::Key::Unknown)) {
                    handleKeyPressed(code, ev.ctrl, ev.shift);
                }
                break;
            }
            case BridgeInputEvent::Type::TextUtf8:
                handleTextEntered(ev.textUtf8);
                break;
            case BridgeInputEvent::Type::Resize:
                handleResize(static_cast<unsigned int>(ev.x), static_cast<unsigned int>(ev.y));
                if (window) {
                    window->setSize({static_cast<unsigned int>(windowW_), static_cast<unsigned int>(windowH_)});
                }
                break;
        }
    }
}

TextInputState* App::activeTextInput() {
    if (screen_ == Screen::Settings) {
        if (settingsTab_ == 0 && nameInput_.focused) return &nameInput_;
        if (settingsTab_ == 2) {
            for (int i = 0; i < 5; ++i) {
                if (colorHexInputs_[i].focused) return &colorHexInputs_[i];
            }
        }
    } else if (screen_ == Screen::EnterName && firstTimeNameInput_.focused) {
        return &firstTimeNameInput_;
    } else if (screen_ == Screen::SingleTimeSource) {
        if (customMinInput_.focused) return &customMinInput_;
        if (customSecInput_.focused) return &customSecInput_;
    } else if (screen_ == Screen::MultiJoinCode) {
        if (joinCodeInput_.focused) return &joinCodeInput_;
        if (joinIpInput_.focused) return &joinIpInput_;
    } else if (screen_ == Screen::MultiLobby && showLobbySettingsModal_) {
        if (lobbyMinInput_.focused) return &lobbyMinInput_;
        if (lobbySecInput_.focused) return &lobbySecInput_;
        if (lobbyPauseIsCustom_ && lobbyPauseCustomInput_.focused) return &lobbyPauseCustomInput_;
        if (lobbyReconnectIsCustom_ && lobbyReconnectCustomInput_.focused) return &lobbyReconnectCustomInput_;
    }
    return nullptr;
}

void App::onTextInputChanged(TextInputState* inp) {
    if (inp == &nameInput_) {
        auto vr = validateIngameName(nameInput_.value);
        if (vr.valid) {
            settings_.ingameName = nameInput_.value;
            nameError_.clear();
            saveSettingsNow();
        } else {
            nameError_ = vr.errorMessage;
        }
    } else if (inp == &firstTimeNameInput_) {
        firstTimeNameError_.clear();
    } else if (screen_ == Screen::Settings && settingsTab_ == 2) {
        ColorRGBA* targets[5] = {
            &settings_.snakeColor, &settings_.wallColor, &settings_.foodColor,
            &settings_.scoreColor, &settings_.timerColor};
        for (int i = 0; i < 5; ++i) {
            if (inp == &colorHexInputs_[i]) {
                ColorRGBA parsed;
                if (ColorRGBA::fromHex(colorHexInputs_[i].value, parsed)) {
                    *targets[i] = parsed;
                    saveSettingsNow();
                }
                break;
            }
        }
    }
}

void App::handleKeyPressed(int code, bool ctrl, bool shift) {
    if (screen_ == Screen::Settings && activeKeybindTarget_ >= 0) {
        capturedKeyCode_ = code;
        capturedKeyLabel_ = keyCodeToShortLabel(code);
        keybindConflictError_ = settings_.wouldKeyConflict(activeKeybindTarget_, code);
        return;
    }

    if (code == static_cast<int>(sf::Keyboard::Key::Enter) && screen_ == Screen::EnterName) {
        auto vr = validateIngameName(firstTimeNameInput_.value);
        if (vr.valid) {
            settings_.ingameName = firstTimeNameInput_.value;
            nameInput_.setValue(settings_.ingameName);
            saveSettingsNow();
            bool fromStart = enterNameFromStartup_;
            enterNameFromStartup_ = false;
            switchScreen(fromStart ? Screen::MainMenu : Screen::ModeSelect);
            if (fromStart) {
                checkPending1PRestoreOnStartup();
            }
        } else {
            firstTimeNameError_ = vr.errorMessage;
        }
        return;
    }

    if (TextInputState* active = activeTextInput()) {
        if (handleTextInputKey(*active, code, ctrl, shift)) {
            onTextInputChanged(active);
        }
        return;
    }

    auto dispatchDir = [&](SnakeEngine& eng) {
        if (code == settings_.keyLeft.keyCode) eng.queueDirection(Direction::Left);
        else if (code == settings_.keyRight.keyCode) eng.queueDirection(Direction::Right);
        else if (code == settings_.keyUp.keyCode) eng.queueDirection(Direction::Up);
        else if (code == settings_.keyDown.keyCode) eng.queueDirection(Direction::Down);
    };

    if (screen_ == Screen::Gameplay1P) {
        if (code == settings_.keyPause.keyCode && !engine1P_.isFinished()) {
            trigger1PPauseToggle();
        } else if (!paused1P_ && delay1PRemaining_ <= 0.0f) {
            dispatchDir(engine1P_);
        }
    } else if (screen_ == Screen::Gameplay2P) {
        auto snap = p2p_.snapshot();
        if (code == settings_.keyPause.keyCode && !engine2P_.isFinished() && !spectating2P_ &&
            snap.status == P2PStatus::InMatch && delay2PRemaining_ <= 0.0f) {
            trigger2PPauseAction();
        } else if (!spectating2P_ && delay2PRemaining_ <= 0.0f &&
                   snap.status == P2PStatus::InMatch &&
                   snap.pausePhase != P2PPausePhase::Paused) {
            dispatchDir(engine2P_);
        }
    }
}

void App::handleTextEntered(const std::string& utf8Char) {
    if (utf8Char.empty()) return;
    if (TextInputState* active = activeTextInput()) {
        if (handleTextInputText(*active, utf8Char)) {
            onTextInputChanged(active);
        }
    }
}

void App::update(float dt) {
    animTime_ += dt;
    screenFade_ = std::min(1.0f, screenFade_ + dt * 4.5f);
    if (shakeTimer_ > 0.0f) shakeTimer_ = std::max(0.0f, shakeTimer_ - dt);
    if (toastTimer_ > 0.0f) toastTimer_ = std::max(0.0f, toastTimer_ - dt);

    for (auto it = particles_.begin(); it != particles_.end();) {
        it->life += dt;
        it->pos += it->vel * dt;
        it->vel *= 0.92f;
        if (it->life >= it->maxLife) it = particles_.erase(it);
        else ++it;
    }
    for (auto it = floatTexts_.begin(); it != floatTexts_.end();) {
        it->life += dt;
        it->pos.y -= 32.0f * dt;
        if (it->life >= it->maxLife) it = floatTexts_.erase(it);
        else ++it;
    }

    // Startup 2P Reconnect probe state machine
    if (startup2PReconnecting_) {
        auto snap = p2p_.snapshot();
        if (snap.status == P2PStatus::InMatch && snap.reconnectedFlag) {
            p2p_.consumeReconnectedFlag();
            startup2PReconnecting_ = false;
            particles_.clear();
            floatTexts_.clear();
            shakeTimer_ = 0.0f;
            spectating2P_ = false;
            match2PHistorySaved_ = false;
            p2pWinnerBanner_.clear();
            p2pLoserSummary_.clear();
            if (snap.hasRestoredEngines) {
                if (!engine2P_.restoreFromSnapshot(snap.restoredMyEngine)) {
                    engine2P_.init(snap.lobbyConfig);
                }
                if (!snap.restoredOppEngine.snake.empty()) {
                    remoteView2P_.restoreFromSnapshot(snap.restoredOppEngine);
                } else {
                    remoteView2P_.init(snap.lobbyConfig);
                }
            } else {
                engine2P_.init(snap.lobbyConfig);
                remoteView2P_.init(snap.lobbyConfig);
            }
            if (snap.pausePhase == P2PPausePhase::None && snap.lobbyConfig.startDelaySec > 0) {
                delay2PRemaining_ = static_cast<float>(snap.lobbyConfig.startDelaySec);
            } else {
                delay2PRemaining_ = 0.0f;
            }
            delayGoFlash2P_ = 0.0f;
            session2PSaveAccum_ = 0.0f;
            switchScreen(Screen::Gameplay2P);
        } else if (snap.status == P2PStatus::ReconnectFailed || snap.status == P2PStatus::Error) {
            SessionStore::clear2P(opts_.dataDir + "/session_2p_reconnect.json");
            p2p_.leaveRoom();
            startup2PReconnecting_ = false;
            checkPending1PRestoreOnStartup();
        }
    }

    // P2P state transitions
    if (screen_ == Screen::MultiJoinCode) {
        auto snap = p2p_.snapshot();
        if (snap.status == P2PStatus::InLobby) {
            multiError_.clear();
            lobbyDraftConfig_ = snap.lobbyConfig;
            lobbyInfoScrollY_ = 0.0f;
            switchScreen(Screen::MultiLobby);
        } else if (snap.status == P2PStatus::Error) {
            multiError_ = snap.errorMessage;
        }
    } else if (screen_ == Screen::MultiLobby) {
        auto snap = p2p_.snapshot();
        if (!snap.peerVersionMismatchNotice.empty()) {
            std::string peerVer = snap.peerVersionMismatchNotice;
            p2p_.consumeVersionMismatchNotice();
            toastText_ = trFmt("err.p2p.host_peer_mismatch", {peerVer, std::string("v") + kAppVersion});
            toastTimer_ = 3.5f;
        }
        if (snap.matchStarted) {
            p2p_.consumeMatchStartedFlag();
            startMultiplayerMatch(snap.lobbyConfig);
        } else if (snap.peerLeft) {
            p2p_.consumePeerLeftFlag();
            toastText_ = tr("lobby.peer_left");
            toastTimer_ = 2.5f;
        } else if (snap.status == P2PStatus::Error) {
            multiError_ = snap.errorMessage;
            p2p_.leaveRoom();
            switchScreen(Screen::MultiMenu);
        }
    } else if (screen_ == Screen::Gameplay2P) {
        auto snap = p2p_.snapshot();
        if (snap.returnToLobbyRequested) {
            p2p_.consumeReturnToLobbyFlag();
            SessionStore::clear2P(opts_.dataDir + "/session_2p_reconnect.json");
            lobbyDraftConfig_ = snap.lobbyConfig;
            lobbyInfoScrollY_ = 0.0f;
            switchScreen(Screen::MultiLobby);
        } else if (snap.reconnectedFlag) {
            p2p_.consumeReconnectedFlag();
            if (snap.pausePhase == P2PPausePhase::None && snap.lobbyConfig.startDelaySec > 0) {
                delay2PRemaining_ = static_cast<float>(snap.lobbyConfig.startDelaySec);
            }
            delayGoFlash2P_ = 0.0f;
        } else if (snap.pauseJustResumed) {
            p2p_.consumePauseResumedFlag();
            if (snap.lobbyConfig.startDelaySec > 0) {
                delay2PRemaining_ = static_cast<float>(snap.lobbyConfig.startDelaySec);
            }
            delayGoFlash2P_ = 0.0f;
        }
    }

    // Surface background update check results cleanly as soon as the user is in menus
    auto inst = updateChecker_.installSnapshot();
    if (inst.phase == UpdateInstallPhase::ReadyToRestart) {
        shouldQuit_ = true;
    }

    auto upd = updateChecker_.snapshot();
    if (!startupUpdatePrompted_ && upd.checked && !upd.checking && upd.updateAvailable &&
        !startup2PReconnecting_ && !showRestore1PModal_ && !showDupKeysDialog_ &&
        screen_ != Screen::EnterName && screen_ != Screen::Gameplay1P && screen_ != Screen::Gameplay2P) {
        startupUpdatePrompted_ = true;
        showUpdateModal_ = true;
    }
    if (manualCheckPendingToast_ && upd.checked && !upd.checking) {
        manualCheckPendingToast_ = false;
        if (upd.updateAvailable) {
            startupUpdatePrompted_ = true;
            showUpdateModal_ = true;
        } else if (upd.fetchError) {
            toastText_ = tr("about.check_failed");
            toastTimer_ = 2.6f;
        } else {
            toastText_ = trFmt("about.up_to_date", {std::string("v") + kAppVersion});
            toastTimer_ = 2.6f;
        }
    }
}

void App::render(sf::RenderTarget& target, float dt) {
    btnCounter_ = 0;

    // Draw full-window seamless backdrop in pixel coordinates first
    target.setView(sf::View(sf::FloatRect({0.0f, 0.0f}, {windowW_, windowH_})));
    sf::RectangleShape bg({windowW_, windowH_});
    bg.setFillColor(theme::BgBase);
    target.draw(bg);

    sf::VertexArray topGlow(sf::PrimitiveType::TriangleStrip, 4);
    topGlow[0] = sf::Vertex{{0.0f, 0.0f}, sf::Color(16, 185, 129, 24)};
    topGlow[1] = sf::Vertex{{windowW_, 0.0f}, sf::Color(16, 185, 129, 24)};
    topGlow[2] = sf::Vertex{{0.0f, windowH_ * 0.46f}, sf::Color(16, 185, 129, 0)};
    topGlow[3] = sf::Vertex{{windowW_, windowH_ * 0.46f}, sf::Color(16, 185, 129, 0)};
    target.draw(topGlow);

    // Apply responsive view (1:1 dynamic for Gameplay, fluid viewW/viewH for UI panels)
    UiViewportMetrics m = uiMetrics();
    sf::View activeView = computeUiView();
    target.setView(activeView);

    if (shouldShowLogo(screen_)) {
        LogoRenderer::draw(target, text_, {m.viewW * 0.5f, m.logoTop()}, animTime_, screenFade_, m.logoScale());
    }

    bool blockingModal = showVersionHistoryModal_ || showUpdateModal_ || showDupKeysDialog_ ||
                         showRestore1PModal_ || startup2PReconnecting_;
    bool savedPressed = mousePressedEdge_;
    bool savedDown = mouseDown_;
    if (blockingModal) {
        mousePressedEdge_ = false;
        mouseDown_ = false;
    }

    switch (screen_) {
        case Screen::MainMenu: renderMainMenu(target, dt); break;
        case Screen::About: renderAbout(target, dt); break;
        case Screen::Settings: renderSettings(target, dt); break;
        case Screen::EnterName: renderEnterName(target, dt); break;
        case Screen::ModeSelect: renderModeSelect(target, dt); break;
        case Screen::SingleTimeMode:
        case Screen::SingleTimeSource:
        case Screen::SingleFoodMode:
        case Screen::SingleSnakeLevel:
        case Screen::SingleMapSize:
        case Screen::SingleMapLevel:
        case Screen::SingleDelay:
            renderSingleSetup(target, dt);
            break;
        case Screen::Gameplay1P: renderGameplay1P(target, dt); break;
        case Screen::SingleResult: renderSingleResult(target, dt); break;
        case Screen::MultiMenu: renderMultiMenu(target, dt); break;
        case Screen::MultiJoinCode: renderMultiJoinCode(target, dt); break;
        case Screen::MultiLobby: renderMultiLobby(target, dt); break;
        case Screen::Gameplay2P: renderGameplay2P(target, dt); break;
    }

    if (blockingModal) {
        mousePressedEdge_ = savedPressed;
        mouseDown_ = savedDown;
        if (startup2PReconnecting_) {
            renderReconnectingStartupModal(target, dt);
        } else if (showRestore1PModal_) {
            renderRestore1PModal(target, dt);
        } else if (showDupKeysDialog_) {
            renderDupKeysModal(target, dt);
        } else if (showVersionHistoryModal_) {
            renderVersionHistoryModal(target, dt);
        } else if (showUpdateModal_) {
            renderUpdateModal(target, dt);
        }
    }

    if (toastTimer_ > 0.0f && !toastText_.empty()) {
        float maxToastW = std::max(220.0f, m.viewW - m.outerMargin() * 2.0f);
        float w = std::min({560.0f, maxToastW, text_.measureWidth(toastText_, 14, true) + 40.0f});
        sf::FloatRect tr{{(m.viewW - w) * 0.5f, m.viewH - 54.0f}, {w, 36.0f}};
        drawRoundedRect(target, tr, 10.0f, sf::Color(19, 28, 49, 240), theme::Emerald, 1.2f);
        text_.draw(target, text_.ellipsize(toastText_, 14, std::max(80.0f, w - 24.0f), true),
                   {m.viewW * 0.5f, tr.position.y + 8.0f}, 14, theme::TextPrimary, true, TextAlign::Center);
    }
}

std::string App::buildBridgeStateJson() const {
    auto snap = p2p_.snapshot();
    auto upd = updateChecker_.snapshot();
    UiViewportMetrics m = uiMetrics();
    const char* devStr = m.isMobile() ? "mobile" : (m.isTablet() ? "tablet" : "desktop");
    nlohmann::json j = {
        {"screen", screenNameStr(screen_)},
        {"language", settings_.language},
        {"windowActivationCount", windowActivationCount_},
        {"windowW", static_cast<int>(windowW_)},
        {"windowH", static_cast<int>(windowH_)},
        {"viewW", static_cast<int>(m.viewW)},
        {"viewH", static_cast<int>(m.viewH)},
        {"deviceClass", devStr},
        {"ingameName", settings_.ingameName},
        {"targetFps", settings_.targetFps},
        {"appVersion", kAppVersion},
        {"updateAvailable", upd.updateAvailable},
        {"latestVersion", upd.latestVersion},
        {"showVersionHistoryModal", showVersionHistoryModal_},
        {"showUpdateModal", showUpdateModal_},
        {"showDupKeysDialog", showDupKeysDialog_},
        {"showRestore1PModal", showRestore1PModal_},
        {"startup2PReconnecting", startup2PReconnecting_},
        {"hasDuplicateControls", settings_.hasDuplicateControls()},
        {"paused1P", paused1P_},
        {"delay1PRemaining", delay1PRemaining_},
        {"delay2PRemaining", delay2PRemaining_},
        {"pausePhase2P", static_cast<int>(snap.pausePhase)},
        {"pauseRequestedByMe", snap.pauseRequestedByMe},
        {"pauseRequestedByOpp", snap.pauseRequestedByOpp},
        {"myResumeReady", snap.myResumeReady},
        {"oppResumeReady", snap.oppResumeReady},
        {"reconnectRemainingSec", snap.reconnectRemainingSec},
        {"lobbyInfoScrollY", lobbyInfoScrollY_},
        {"lobbyInfoMaxScrollY", lobbyInfoMaxScrollY_},
        {"discoveredRoomsCount", static_cast<int>(snap.discoveredRooms.size())},
        {"versionScrollY", versionHistoryScrollY_},
        {"score", (screen_ == Screen::Gameplay2P) ? engine2P_.score() : engine1P_.score()},
        {"outcome", static_cast<int>((screen_ == Screen::Gameplay2P) ? engine2P_.outcome() : engine1P_.outcome())},
        {"roomCode", snap.roomCode},
        {"p2pStatus", static_cast<int>(snap.status)},
        {"opponentConnected", snap.opponentConnected},
        {"opponentName", snap.opponentName},
        {"multiError", multiError_},
        {"spectating", spectating2P_},
        {"snakeLen1P", static_cast<int>(engine1P_.snake().size())},
        {"maxLen1P", engine1P_.maxLength()},
    };
    return j.dump();
}

} // namespace snake::ui
