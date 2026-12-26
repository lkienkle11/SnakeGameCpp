#pragma once

#include "Audio/SoundManager.hpp"
#include "Bridge/TestBridge.hpp"
#include "Core/Leaderboard.hpp"
#include "Core/SessionStore.hpp"
#include "Core/Settings.hpp"
#include "Core/SingleInstance.hpp"
#include "Core/SnakeEngine.hpp"
#include "Core/VersionInfo.hpp"
#include "Network/P2PManager.hpp"
#include "UI/ResponsiveLayout.hpp"
#include "UI/TextRenderer.hpp"
#include "UI/Widgets.hpp"

#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Event.hpp>
#include <array>
#include <string>
#include <vector>

namespace snake::ui {

enum class Screen {
    MainMenu,
    Settings,
    About,
    EnterName,
    ModeSelect,
    SingleTimeMode,
    SingleTimeSource,
    SingleFoodMode,
    SingleSnakeLevel,
    SingleMapSize,
    SingleMapLevel,
    SingleDelay,
    Gameplay1P,
    SingleResult,
    MultiMenu,
    MultiJoinCode,
    MultiLobby,
    Gameplay2P
};

struct Particle {
    sf::Vector2f pos;
    sf::Vector2f vel;
    sf::Color color;
    float life = 0.0f;
    float maxLife = 0.4f;
    float size = 4.0f;
};

struct FloatingText {
    sf::Vector2f pos;
    std::string text;
    sf::Color color;
    float life = 0.0f;
    float maxLife = 0.9f;
};

struct AppOptions {
    int testBridgePort = 0;
    bool headless = false;
    std::string dataDir = ".";
    std::string assetsDir = "assets";
    std::string executablePath;
    uint16_t discoveryPort = 0; // optional override for testing
    std::string updateUrl;      // optional override for testing
    SingleInstanceGuard* singleInstance = nullptr;
};

class App {
public:
    explicit App(const AppOptions& opts = {});
    int run();

private:
    void switchScreen(Screen next);
    bool shouldShowLogo(Screen s) const;

    void processWindowEvents(sf::RenderWindow& window);
    void processBridgeInputs(sf::RenderWindow* window);
    void handleResize(unsigned int w, unsigned int h);
    sf::View computeUiView() const;
    UiViewportMetrics uiMetrics() const { return computeUiMetrics(windowW_, windowH_); }
    sf::Vector2f mapPixelToCurrentView(sf::Vector2i pixel) const;
    void handleKeyPressed(int sfmlKeyCode, bool ctrl = false, bool shift = false);
    void handleTextEntered(const std::string& utf8Char);
    TextInputState* activeTextInput();
    void onTextInputChanged(TextInputState* inp);

    void update(float dt);
    void render(sf::RenderTarget& target, float dt);

    // Menu & setup screens (AppScreensMenu.cpp)
    void renderMainMenu(sf::RenderTarget& target, float dt);
    void renderAbout(sf::RenderTarget& target, float dt);
    void renderVersionHistoryModal(sf::RenderTarget& target, float dt);
    void renderUpdateModal(sf::RenderTarget& target, float dt);
    void renderDupKeysModal(sf::RenderTarget& target, float dt);
    void renderRestore1PModal(sf::RenderTarget& target, float dt);
    void renderReconnectingStartupModal(sf::RenderTarget& target, float dt);
    void renderSettings(sf::RenderTarget& target, float dt);
    void renderEnterName(sf::RenderTarget& target, float dt);
    void renderModeSelect(sf::RenderTarget& target, float dt);
    void renderSingleSetup(sf::RenderTarget& target, float dt);
    void renderMultiMenu(sf::RenderTarget& target, float dt);
    void renderMultiJoinCode(sf::RenderTarget& target, float dt);
    void renderMultiLobby(sf::RenderTarget& target, float dt);

    // Gameplay & results (AppScreensPlay.cpp)
    void startSinglePlayerMatch();
    void startMultiplayerMatch(const MatchConfig& cfg);
    void restoreSinglePlayerSession(const SingleSessionRecord& rec);
    void save1PSessionNow();
    void save2PReconnectNow();
    void trigger1PPauseToggle();
    void trigger2PPauseAction();
    void renderGameplay1P(sf::RenderTarget& target, float dt);
    void renderSingleResult(sf::RenderTarget& target, float dt);
    void renderGameplay2P(sf::RenderTarget& target, float dt);
    void drawBoard(sf::RenderTarget& target,
                   const SnakeEngine& eng,
                   sf::FloatRect area,
                   bool isSpectating,
                   float dt);
    void drawCountdownOverlay(sf::RenderTarget& target,
                              sf::FloatRect boardArea,
                              float delayRemaining,
                              float goFlashTimer);
    void drawGameplayHud(sf::RenderTarget& target,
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
                         const std::string& statusBadge);
    void spawnEatParticles(sf::FloatRect boardArea, const SnakeEngine& eng, Vec2i cell, const std::string& popLabel);

    void saveSettingsNow();
    void applyAudioAndFps(sf::RenderWindow& window);
    void checkPending1PRestoreOnStartup();
    std::string buildBridgeStateJson() const;

    AppOptions opts_;
    GameSettings settings_;
    SoundManager sound_;
    TextRenderer text_;
    P2PManager p2p_;
    TestBridge bridge_;

    Screen screen_ = Screen::MainMenu;
    float screenFade_ = 1.0f;
    float animTime_ = 0.0f;
    int appliedFps_ = 30;

    // Responsive window dimensions & input state
    float windowW_ = 1120.0f;
    float windowH_ = 700.0f;
    sf::Vector2i rawMousePixel_{0, 0};
    sf::Vector2f mousePos_{0.0f, 0.0f};
    bool mouseDown_ = false;
    bool mousePressedEdge_ = false;
    bool shouldQuit_ = false;

    // Shared UI widget states
    std::array<ButtonState, 36> btnStates_{};
    int btnCounter_ = 0;
    ButtonState& nextBtn() { return btnStates_[(btnCounter_++) % btnStates_.size()]; }

    // Settings screen state
    int settingsTab_ = 0; // 0: Profile&Audio, 1: Visuals, 2: Colors, 3: Controls, 4: System
    TextInputState nameInput_;
    std::string nameError_;
    bool sliderDrag_[4] = {false, false, false, false};
    DropdownState fpsDrop_;
    DropdownState scorePosDrop_;
    DropdownState foodShapeDrop_;
    DropdownState langDrop_;
    DropdownState restore1PDrop_;
    DropdownState colorDrops_[5];
    TextInputState colorHexInputs_[5];
    int activeKeybindTarget_ = -1; // -1 none, 0=left,1=right,2=up,3=down,4=pause
    int capturedKeyCode_ = -1;
    std::string capturedKeyLabel_;
    bool keybindConflictError_ = false;
    bool showDupKeysDialog_ = false;

    // Enter name & 1P setup state
    TextInputState firstTimeNameInput_;
    std::string firstTimeNameError_;
    bool enterNameFromStartup_ = false;
    MatchConfig pending1PConfig_{};
    TextInputState customMinInput_;
    TextInputState customSecInput_;
    std::string customTimeError_;
    DropdownState singleDelayDrop_;

    // 1P gameplay, pause, delay, restore & result
    SnakeEngine engine1P_;
    RankedResult1P last1PRank_;
    bool result1PRecorded_ = false;
    bool paused1P_ = false;
    float delay1PRemaining_ = 0.0f;
    float delayGoFlash1P_ = 0.0f;
    std::string match1PStartedIso_;
    float session1PSaveAccum_ = 0.0f;
    bool showRestore1PModal_ = false;
    SingleSessionRecord pendingRestore1P_{};

    // 2P state
    TextInputState joinCodeInput_;
    TextInputState joinIpInput_;
    std::string multiError_;
    bool showLobbySettingsModal_ = false;
    bool showExitConfirmModal_ = false;
    TextInputState lobbyMinInput_;
    TextInputState lobbySecInput_;
    DropdownState lobbyPauseWaitDrop_;
    TextInputState lobbyPauseCustomInput_;
    bool lobbyPauseIsCustom_ = false;
    DropdownState lobbyDelayDrop_;
    DropdownState lobbyReconnectDrop_;
    TextInputState lobbyReconnectCustomInput_;
    bool lobbyReconnectIsCustom_ = false;
    std::string lobbySettingsError_;
    MatchConfig lobbyDraftConfig_{};

    float lobbyInfoScrollY_ = 0.0f;
    float lobbyInfoMaxScrollY_ = 0.0f;
    sf::RenderTexture lobbyInfoTarget_;

    SnakeEngine engine2P_;
    SnakeEngine remoteView2P_;
    bool spectating2P_ = false;
    bool match2PHistorySaved_ = false;
    std::string p2pWinnerBanner_;
    std::string p2pLoserSummary_;
    float delay2PRemaining_ = 0.0f;
    float delayGoFlash2P_ = 0.0f;
    float session2PSaveAccum_ = 0.0f;
    bool startup2PReconnecting_ = false;
    MultiReconnectRecord pendingReconnect2P_{};

    // Visual juice
    std::vector<Particle> particles_;
    std::vector<FloatingText> floatTexts_;
    float shakeTimer_ = 0.0f;
    float toastTimer_ = 0.0f;
    std::string toastText_;

    // Offscreen render target for test bridge
    sf::RenderTexture bridgeTarget_;
    float bridgePublishAccum_ = 0.0f;

    // Version history & background update checker state
    UpdateChecker updateChecker_;
    bool showVersionHistoryModal_ = false;
    float versionHistoryScrollY_ = 0.0f;
    float versionHistoryMaxScrollY_ = 0.0f;
    sf::RenderTexture versionListTarget_;
    bool showUpdateModal_ = false;
    bool startupUpdatePrompted_ = false;
    bool manualCheckPendingToast_ = false;
    float wheelDeltaAccum_ = 0.0f;
    int windowActivationCount_ = 0;
};

} // namespace snake::ui
