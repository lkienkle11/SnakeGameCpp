#include "UI/App.hpp"
#include "Core/Utf8Utils.hpp"
#include "UI/LogoRenderer.hpp"
#include "UI/Theme.hpp"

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
    for (auto& d : colorDrops_) d.open = false;
}

int App::run() {
    settings_ = GameSettings::defaults();
    settings_.loadFromFile(opts_.dataDir + "/setting.json");

    nameInput_.value = settings_.ingameName;
    customMinInput_.value = "02";
    customSecInput_.value = "00";
    lobbyMinInput_.value = "02";
    lobbySecInput_.value = "00";

    colorHexInputs_[0].value = settings_.snakeColor.toHex();
    colorHexInputs_[1].value = settings_.wallColor.toHex();
    colorHexInputs_[2].value = settings_.foodColor.toHex();
    colorHexInputs_[3].value = settings_.scoreColor.toHex();
    colorHexInputs_[4].value = settings_.timerColor.toHex();

    text_.init(opts_.assetsDir);
    if (!opts_.headless) {
        sound_.init();
        sound_.applyVolumes(settings_.musicVolume,
                            settings_.moveVolume,
                            settings_.eatVolume,
                            settings_.crashVolume);
        sound_.startMusic();
    }

    const unsigned int W = static_cast<unsigned int>(theme::kWindowW);
    const unsigned int H = static_cast<unsigned int>(theme::kWindowH);

    sf::RenderWindow window;
    if (!opts_.headless) {
        window.create(sf::VideoMode({W, H}), "Snake Arena - SFML 3", sf::Style::Titlebar | sf::Style::Close);
        appliedFps_ = settings_.targetFps;
        window.setFramerateLimit(static_cast<unsigned int>(appliedFps_));
    }

    if (opts_.testBridgePort > 0) {
        (void)bridgeTarget_.resize({W, H});
        bridge_.start(opts_.testBridgePort, static_cast<int>(W), static_cast<int>(H));
    }

    auto lastTime = std::chrono::steady_clock::now();

    while (!shouldQuit_ && (opts_.headless || window.isOpen())) {
        mousePressedEdge_ = false;

        if (!opts_.headless) {
            processWindowEvents(window);
        }
        if (bridge_.isRunning()) {
            processBridgeInputs();
        }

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
                bridge_.publishFrameRGBA(img.getPixelsPtr(), static_cast<int>(W), static_cast<int>(H));
                bridge_.publishStateJson(buildBridgeStateJson());
            }

            if (!opts_.headless) {
                window.clear(theme::BgBase);
                render(window, 0.0f);
                window.display();
            } else {
                // Pace loop cleanly at target FPS in headless mode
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
    p2p_.leaveRoom();
    sound_.stopMusic();
    return 0;
}

void App::processWindowEvents(sf::RenderWindow& window) {
    while (const std::optional event = window.pollEvent()) {
        if (event->is<sf::Event::Closed>()) {
            window.close();
        } else if (const auto* mm = event->getIf<sf::Event::MouseMoved>()) {
            mousePos_ = {static_cast<float>(mm->position.x), static_cast<float>(mm->position.y)};
        } else if (const auto* mp = event->getIf<sf::Event::MouseButtonPressed>()) {
            if (mp->button == sf::Mouse::Button::Left) {
                mousePos_ = {static_cast<float>(mp->position.x), static_cast<float>(mp->position.y)};
                mouseDown_ = true;
                mousePressedEdge_ = true;
            }
        } else if (const auto* mr = event->getIf<sf::Event::MouseButtonReleased>()) {
            if (mr->button == sf::Mouse::Button::Left) {
                mousePos_ = {static_cast<float>(mr->position.x), static_cast<float>(mr->position.y)};
                mouseDown_ = false;
            }
        } else if (const auto* kp = event->getIf<sf::Event::KeyPressed>()) {
            handleKeyPressed(static_cast<int>(kp->code));
        } else if (const auto* te = event->getIf<sf::Event::TextEntered>()) {
            char32_t cp = te->unicode;
            if (cp == 8) {
                handleBackspace();
            } else if (cp >= 32 && cp != 127) {
                handleTextEntered(encodeUtf8Codepoint(cp));
            }
        }
    }
}

void App::processBridgeInputs() {
    auto events = bridge_.drainInputs();
    for (const auto& ev : events) {
        switch (ev.type) {
            case BridgeInputEvent::Type::MouseMove:
                mousePos_ = {static_cast<float>(ev.x), static_cast<float>(ev.y)};
                break;
            case BridgeInputEvent::Type::MouseDown:
                mousePos_ = {static_cast<float>(ev.x), static_cast<float>(ev.y)};
                mouseDown_ = true;
                mousePressedEdge_ = true;
                break;
            case BridgeInputEvent::Type::MouseUp:
                mousePos_ = {static_cast<float>(ev.x), static_cast<float>(ev.y)};
                mouseDown_ = false;
                break;
            case BridgeInputEvent::Type::KeyPress: {
                int code = jsKeyToSfmlKey(ev.keyName);
                if (ev.keyName == "Backspace") {
                    handleBackspace();
                } else if (code != static_cast<int>(sf::Keyboard::Key::Unknown)) {
                    handleKeyPressed(code);
                }
                break;
            }
            case BridgeInputEvent::Type::TextUtf8:
                handleTextEntered(ev.textUtf8);
                break;
        }
    }
}

void App::handleKeyPressed(int code) {
    // Keybind modal captures any key!
    if (screen_ == Screen::Settings && activeKeybindTarget_ >= 0) {
        capturedKeyCode_ = code;
        capturedKeyLabel_ = keyCodeToShortLabel(code);
        return;
    }

    if (code == static_cast<int>(sf::Keyboard::Key::Backspace)) {
        handleBackspace();
        return;
    }

    // Gameplay directional controls (customizable!)
    auto dispatchDir = [&](SnakeEngine& eng) {
        if (code == settings_.keyLeft.keyCode) eng.queueDirection(Direction::Left);
        else if (code == settings_.keyRight.keyCode) eng.queueDirection(Direction::Right);
        else if (code == settings_.keyUp.keyCode) eng.queueDirection(Direction::Up);
        else if (code == settings_.keyDown.keyCode) eng.queueDirection(Direction::Down);
    };

    if (screen_ == Screen::Gameplay1P) {
        dispatchDir(engine1P_);
    } else if (screen_ == Screen::Gameplay2P && !spectating2P_) {
        dispatchDir(engine2P_);
    }
}

void App::handleBackspace() {
    if (screen_ == Screen::Settings) {
        if (settingsTab_ == 0 && nameInput_.focused) {
            popBackUtf8(nameInput_.value);
            auto vr = validateIngameName(nameInput_.value);
            if (vr.valid) {
                settings_.ingameName = nameInput_.value;
                nameError_.clear();
                saveSettingsNow();
            } else {
                nameError_ = vr.errorMessage;
            }
        } else if (settingsTab_ == 2) {
            for (int i = 0; i < 5; ++i) {
                if (colorHexInputs_[i].focused) {
                    popBackUtf8(colorHexInputs_[i].value);
                }
            }
        }
    } else if (screen_ == Screen::EnterName && firstTimeNameInput_.focused) {
        popBackUtf8(firstTimeNameInput_.value);
        firstTimeNameError_.clear();
    } else if (screen_ == Screen::SingleTimeSource) {
        if (customMinInput_.focused && !customMinInput_.value.empty()) customMinInput_.value.pop_back();
        if (customSecInput_.focused && !customSecInput_.value.empty()) customSecInput_.value.pop_back();
    } else if (screen_ == Screen::MultiJoinCode && joinCodeInput_.focused) {
        if (!joinCodeInput_.value.empty()) joinCodeInput_.value.pop_back();
    } else if (screen_ == Screen::MultiLobby && showLobbySettingsModal_) {
        if (lobbyMinInput_.focused && !lobbyMinInput_.value.empty()) lobbyMinInput_.value.pop_back();
        if (lobbySecInput_.focused && !lobbySecInput_.value.empty()) lobbySecInput_.value.pop_back();
    }
}

void App::handleTextEntered(const std::string& utf8Char) {
    if (utf8Char.empty()) return;

    auto appendDigitsOnly = [&](TextInputState& inp, size_t maxLen) {
        if (utf8Char.size() == 1 && utf8Char[0] >= '0' && utf8Char[0] <= '9' && inp.value.size() < maxLen) {
            inp.value += utf8Char;
        }
    };

    if (screen_ == Screen::Settings) {
        if (settingsTab_ == 0 && nameInput_.focused) {
            if (utf8Length(nameInput_.value) < 28) {
                nameInput_.value += utf8Char;
            }
            auto vr = validateIngameName(nameInput_.value);
            if (vr.valid) {
                settings_.ingameName = nameInput_.value;
                nameError_.clear();
                saveSettingsNow();
            } else {
                nameError_ = vr.errorMessage;
            }
        } else if (settingsTab_ == 2) {
            ColorRGBA* targets[5] = {
                &settings_.snakeColor, &settings_.wallColor, &settings_.foodColor,
                &settings_.scoreColor, &settings_.timerColor};
            for (int i = 0; i < 5; ++i) {
                if (colorHexInputs_[i].focused && colorHexInputs_[i].value.size() < 7) {
                    colorHexInputs_[i].value += utf8Char;
                    ColorRGBA parsed;
                    if (ColorRGBA::fromHex(colorHexInputs_[i].value, parsed)) {
                        *targets[i] = parsed;
                        saveSettingsNow();
                    }
                }
            }
        }
    } else if (screen_ == Screen::EnterName && firstTimeNameInput_.focused) {
        if (utf8Length(firstTimeNameInput_.value) < 28) {
            firstTimeNameInput_.value += utf8Char;
            firstTimeNameError_.clear();
        }
    } else if (screen_ == Screen::SingleTimeSource) {
        if (customMinInput_.focused) appendDigitsOnly(customMinInput_, 2);
        if (customSecInput_.focused) appendDigitsOnly(customSecInput_, 2);
    } else if (screen_ == Screen::MultiJoinCode && joinCodeInput_.focused) {
        appendDigitsOnly(joinCodeInput_, 6);
    } else if (screen_ == Screen::MultiLobby && showLobbySettingsModal_) {
        if (lobbyMinInput_.focused) appendDigitsOnly(lobbyMinInput_, 2);
        if (lobbySecInput_.focused) appendDigitsOnly(lobbySecInput_, 2);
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

    // P2P state transitions
    if (screen_ == Screen::MultiJoinCode) {
        auto snap = p2p_.snapshot();
        if (snap.status == P2PStatus::InLobby) {
            multiError_.clear();
            lobbyDraftConfig_ = snap.lobbyConfig;
            switchScreen(Screen::MultiLobby);
        } else if (snap.status == P2PStatus::Error) {
            multiError_ = snap.errorMessage;
        }
    } else if (screen_ == Screen::MultiLobby) {
        auto snap = p2p_.snapshot();
        if (snap.matchStarted) {
            p2p_.consumeMatchStartedFlag();
            startMultiplayerMatch(snap.lobbyConfig);
        } else if (snap.peerLeft) {
            p2p_.consumePeerLeftFlag();
            toastText_ = "Đối phương đã rời phòng";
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
            lobbyDraftConfig_ = snap.lobbyConfig;
            switchScreen(Screen::MultiLobby);
        }
    }
}

void App::render(sf::RenderTarget& target, float dt) {
    btnCounter_ = 0;

    // Subtle smooth vertical ambient backdrop gradient (zero hard seam)
    sf::RectangleShape bg({theme::kWindowW, theme::kWindowH});
    bg.setFillColor(theme::BgBase);
    target.draw(bg);

    sf::VertexArray topGlow(sf::PrimitiveType::TriangleStrip, 4);
    topGlow[0] = sf::Vertex{{0.0f, 0.0f}, sf::Color(16, 185, 129, 24)};
    topGlow[1] = sf::Vertex{{theme::kWindowW, 0.0f}, sf::Color(16, 185, 129, 24)};
    topGlow[2] = sf::Vertex{{0.0f, 320.0f}, sf::Color(16, 185, 129, 0)};
    topGlow[3] = sf::Vertex{{theme::kWindowW, 320.0f}, sf::Color(16, 185, 129, 0)};
    target.draw(topGlow);

    if (shouldShowLogo(screen_)) {
        LogoRenderer::draw(target, text_, {theme::kWindowW * 0.5f, 22.0f}, animTime_, screenFade_);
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
            renderSingleSetup(target, dt);
            break;
        case Screen::Gameplay1P: renderGameplay1P(target, dt); break;
        case Screen::SingleResult: renderSingleResult(target, dt); break;
        case Screen::MultiMenu: renderMultiMenu(target, dt); break;
        case Screen::MultiJoinCode: renderMultiJoinCode(target, dt); break;
        case Screen::MultiLobby: renderMultiLobby(target, dt); break;
        case Screen::Gameplay2P: renderGameplay2P(target, dt); break;
    }

    if (toastTimer_ > 0.0f && !toastText_.empty()) {
        float w = std::min(560.0f, text_.measureWidth(toastText_, 14, true) + 40.0f);
        sf::FloatRect tr{{(theme::kWindowW - w) * 0.5f, theme::kWindowH - 54.0f}, {w, 36.0f}};
        drawRoundedRect(target, tr, 10.0f, sf::Color(19, 28, 49, 240), theme::Emerald, 1.2f);
        text_.draw(target, toastText_, {theme::kWindowW * 0.5f, tr.position.y + 8.0f}, 14, theme::TextPrimary, true, TextAlign::Center);
    }
}

std::string App::buildBridgeStateJson() const {
    auto snap = p2p_.snapshot();
    nlohmann::json j = {
        {"screen", screenNameStr(screen_)},
        {"ingameName", settings_.ingameName},
        {"targetFps", settings_.targetFps},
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
