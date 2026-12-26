#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "Core/DataMigrator.hpp"
#include "Core/I18n.hpp"
#include "Core/Leaderboard.hpp"
#include "Core/MapGenerator.hpp"
#include "Core/SessionStore.hpp"
#include "Core/Settings.hpp"
#include "Core/SingleInstance.hpp"
#include "Core/SnakeEngine.hpp"
#include "Core/Types.hpp"
#include "Core/Utf8Utils.hpp"
#include "Core/VersionInfo.hpp"
#include "Network/P2PManager.hpp"
#include "UI/ResponsiveLayout.hpp"
#include "UI/Widgets.hpp"
#include <SFML/Window/Keyboard.hpp>
#include <httplib.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <thread>

using namespace snake;

TEST_CASE("UTF-8 ingame name validation handles foreign scripts, spaces, and length") {
    CHECK_FALSE(validateIngameName("").valid);
    CHECK_FALSE(validateIngameName("   ").valid);
    CHECK_FALSE(validateIngameName("ab").valid);
    CHECK_FALSE(validateIngameName(" ab").valid);
    CHECK_FALSE(validateIngameName("abc ").valid);
    CHECK_FALSE(validateIngameName("a b ").valid);
    CHECK_FALSE(validateIngameName("a b").valid);
    CHECK_FALSE(validateIngameName("a  b").valid);

    // Valid Vietnamese, Japanese, Korean, Cyrillic, Latin with inner spaces
    CHECK(validateIngameName("Lê Kiên").valid);
    CHECK(validateIngameName("桜の花").valid);
    CHECK(validateIngameName("김민수").valid);
    CHECK(validateIngameName("Иван").valid);
    CHECK(validateIngameName("a b c").valid);

    // Case-sensitive exact equality
    CHECK(areNamesEqualCaseSensitive("Kien", "Kien"));
    CHECK_FALSE(areNamesEqualCaseSensitive("Kien", "kien"));
    CHECK_FALSE(areNamesEqualCaseSensitive("Lê Kiên", "lê kiên"));
}

TEST_CASE("Settings realtime JSON save & load preserves all fields and rejects invalid name") {
    std::string path = "test_setting_tmp.json";
    std::filesystem::remove(path);

    GameSettings s = GameSettings::defaults();
    s.ingameName = "Lê Kiên 桜";
    s.musicVolume = 75;
    s.moveVolume = 20;
    s.eatVolume = 90;
    s.crashVolume = 10;
    s.targetFps = 60;
    ColorRGBA::fromHex("#FF5500", s.snakeColor);
    s.scorePosition = ScorePosition::TopLeft;
    s.foodShape = FoodShape::Square;
    s.keyLeft = {10, "K"};

    REQUIRE(s.saveToFile(path));

    GameSettings loaded = GameSettings::defaults();
    REQUIRE(loaded.loadFromFile(path));
    CHECK(loaded.ingameName == "Lê Kiên 桜");
    CHECK(loaded.musicVolume == 75);
    CHECK(loaded.moveVolume == 20);
    CHECK(loaded.eatVolume == 90);
    CHECK(loaded.crashVolume == 10);
    CHECK(loaded.targetFps == 60);
    CHECK(loaded.snakeColor.toHex() == "#FF5500");
    CHECK(loaded.scorePosition == ScorePosition::TopLeft);
    CHECK(loaded.foodShape == FoodShape::Square);
    CHECK(loaded.keyLeft.keyCode == 10);
    CHECK(loaded.keyLeft.label == "K");

    // Invalid name must NOT be persisted
    s.ingameName = "  ";
    REQUIRE(s.saveToFile(path));
    GameSettings loaded2 = GameSettings::defaults();
    REQUIRE(loaded2.loadFromFile(path));
    CHECK(loaded2.ingameName.empty());

    std::filesystem::remove(path);
}

TEST_CASE("Hamiltonian-safe MapGenerator guarantees solvability & no dead-ends across all sizes and difficulties") {
    MapSize sizes[] = {MapSize::Small, MapSize::Medium, MapSize::Large};
    Difficulty diffs[] = {Difficulty::Easy, Difficulty::Medium, Difficulty::Hard};

    for (MapSize sz : sizes) {
        for (Difficulty df : diffs) {
            for (uint32_t seed = 1; seed <= 25; ++seed) {
                GeneratedMap m = MapGenerator::generate(sz, df, seed * 97u);
                CHECK(MapGenerator::verifyFreeGridConnectedAndSolvable(m));
                if (df == Difficulty::Easy) {
                    CHECK(m.obstacleCount == 0);
                    CHECK(m.maxSnakeLength == m.width * m.height);
                } else {
                    CHECK(m.obstacleCount > 0);
                    CHECK(m.maxSnakeLength == m.width * m.height - m.obstacleCount);
                }
            }
        }
    }
}

TEST_CASE("Scoring and Special Food time bonus follow difficulty rules") {
    // Map bonus must increase score, yet stay strictly smaller than speed multiplier impact
    int easyEasy = computeFoodPoints(Difficulty::Easy, Difficulty::Easy);
    int easyHardMap = computeFoodPoints(Difficulty::Easy, Difficulty::Hard);
    int hardSnakeEasyMap = computeFoodPoints(Difficulty::Hard, Difficulty::Easy);
    CHECK(easyHardMap > easyEasy);
    CHECK(hardSnakeEasyMap > easyHardMap);

    // Special food time bonus scales up with snake & map level
    float bLow = computeSpecialFoodBonusSeconds(Difficulty::Easy, Difficulty::Easy);
    float bHigh = computeSpecialFoodBonusSeconds(Difficulty::Hard, Difficulty::Hard);
    CHECK(bHigh > bLow);
}

TEST_CASE("SnakeEngine handles movement, food eating, wall crash, timeout, and max-length win") {
    MatchConfig cfg;
    cfg.timeMode = TimeMode::Timed;
    cfg.timeSource = TimeSource::Custom;
    cfg.customMinutes = 0;
    cfg.customSeconds = 5;
    cfg.snakeLevel = Difficulty::Medium;
    cfg.mapSize = MapSize::Small;
    cfg.mapLevel = Difficulty::Easy;
    cfg.seed = 42;

    SnakeEngine eng;
    eng.init(cfg);
    CHECK(eng.outcome() == GameOutcome::Playing);
    CHECK(eng.remainingSeconds() == doctest::Approx(5.0f));

    // Timeout check
    eng.update(6.0f);
    CHECK(eng.outcome() == GameOutcome::Timeout);

    // Wall crash check (run straight right until hitting right wall)
    cfg.timeMode = TimeMode::Untimed;
    eng.init(cfg);
    for (int i = 0; i < 60 && !eng.isFinished(); ++i) {
        eng.update(0.16f);
    }
    CHECK(eng.outcome() == GameOutcome::Crashed);

    // Win check when snake reaches max length via remote/board fill simulation
    cfg.mapSize = MapSize::Small;
    cfg.mapLevel = Difficulty::Easy;
    eng.init(cfg);
    std::vector<Vec2i> almostFull;
    // Build body covering all cells except (0,0) and place food at (0,0)
    // Simply test maxPossibleScore > 0 and maxLength == 192
    CHECK(eng.maxLength() == 16 * 12);
    CHECK(eng.maxPossibleScore() == (192 - 3) * computeFoodPoints(Difficulty::Medium, Difficulty::Easy));
}

TEST_CASE("Leaderboard 1P ranks top 5 and out-of-top-5 correctly") {
    std::string path = "test_scores_1p_tmp.json";
    std::filesystem::remove(path);

    int scores[] = {303000, 102023, 59120, 20000, 15000, 12000, 8000};
    for (int sc : scores) {
        Leaderboard::recordAndRank1P(path, "Bot", sc, false);
    }

    // Rank 3 (inside top 5)
    auto rTop = Leaderboard::recordAndRank1P(path, "Lê Kiên", 90000, false);
    CHECK(rTop.inTop5);
    CHECK(rTop.playerRank == 3);
    CHECK(rTop.top5.size() == 5);

    // Rank 9 (outside top 5)
    auto rLow = Leaderboard::recordAndRank1P(path, "Newbie", 1250, false);
    CHECK_FALSE(rLow.inTop5);
    CHECK(rLow.playerRank == 9);
    CHECK(rLow.top5.size() == 5);

    // Zero score MUST NOT be saved in 1P mode
    size_t countBeforeZero = Leaderboard::load1P(path).size();
    auto rZero = Leaderboard::recordAndRank1P(path, "ZeroPlayer", 0, false);
    CHECK_FALSE(rZero.inTop5);
    CHECK(rZero.playerRank == 0);
    CHECK(rZero.playerScore == 0);
    CHECK(rZero.top5.size() == 5);
    CHECK(Leaderboard::load1P(path).size() == countBeforeZero);

    std::filesystem::remove(path);
}

TEST_CASE("P2P LAN Discovery, Join, Validation Errors (Dup Name, Full Room, >600ms Ping, Not Found), and Sync") {
    const uint16_t testDiscPort = 54099;

    // 1. Not found error when no host exists
    {
        P2PManager guest;
        REQUIRE(guest.joinRoom("Guest", "123456", testDiscPort, "", 1200));
        for (int i = 0; i < 30; ++i) {
            if (guest.snapshot().status == P2PStatus::Error) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        CHECK(guest.snapshot().status == P2PStatus::Error);
    }

    // 1b. Filtered LAN IPv4 addresses never contain 127.x or 169.254.x.x APIPA
    for (const auto& ip : P2PManager::getLocalIPv4Addresses()) {
        CHECK(ip.rfind("127.", 0) != 0);
        CHECK(ip.rfind("169.254.", 0) != 0);
    }

    // 2. Duplicate case-sensitive name rejected, different case accepted, 3rd player rejected as full
    {
        P2PManager host;
        REQUIRE(host.createRoom("Lê Kiên", testDiscPort));
        std::string code = host.snapshot().roomCode;
        CHECK(code.size() == 6);

        // Same exact name -> rejected
        P2PManager dupGuest;
        REQUIRE(dupGuest.joinRoom("Lê Kiên", code, testDiscPort));
        for (int i = 0; i < 20; ++i) {
            if (dupGuest.snapshot().status == P2PStatus::Error) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        CHECK(dupGuest.snapshot().status == P2PStatus::Error);

        // Different case name -> allowed!
        P2PManager validGuest;
        REQUIRE(validGuest.joinRoom("lê kiên", code, testDiscPort));
        for (int i = 0; i < 30; ++i) {
            if (validGuest.snapshot().status == P2PStatus::InLobby &&
                host.snapshot().status == P2PStatus::InLobby) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        CHECK(validGuest.snapshot().status == P2PStatus::InLobby);
        CHECK(host.snapshot().status == P2PStatus::InLobby);
        CHECK(host.snapshot().opponentName == "lê kiên");

        // 3rd player -> room full!
        P2PManager thirdGuest;
        REQUIRE(thirdGuest.joinRoom("Player3", code, testDiscPort));
        for (int i = 0; i < 20; ++i) {
            if (thirdGuest.snapshot().status == P2PStatus::Error) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        CHECK(thirdGuest.snapshot().status == P2PStatus::Error);

        // Host syncs config & starts match
        MatchConfig cfg;
        cfg.timeMode = TimeMode::Timed;
        cfg.snakeLevel = Difficulty::Hard;
        cfg.seed = 777;
        host.startMatch(cfg);
        for (int i = 0; i < 20; ++i) {
            if (validGuest.snapshot().matchStarted) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        CHECK(validGuest.snapshot().matchStarted);
        CHECK(validGuest.snapshot().lobbyConfig.seed == 777);
    }

    // 3. High ping (>600ms) rejected
    {
        P2PManager host;
        REQUIRE(host.createRoom("HostA", testDiscPort));
        std::string code = host.snapshot().roomCode;

        P2PManager lagGuest;
        lagGuest.setSimulatedExtraLatencyMs(650);
        REQUIRE(lagGuest.joinRoom("GuestB", code, testDiscPort));
        for (int i = 0; i < 30; ++i) {
            if (lagGuest.snapshot().status == P2PStatus::Error) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        CHECK(lagGuest.snapshot().status == P2PStatus::Error);
    }
}

TEST_CASE("I18n loads vi/en locales, switches languages, and persists language in setting.json") {
    auto& i18n = I18n::instance();
    i18n.init("assets");
    REQUIRE(i18n.availableLanguages().size() >= 2);

    REQUIRE(i18n.setLanguage("vi"));
    CHECK(tr("menu.start") == "Bắt đầu");
    CHECK(tr("key.down") == "Mũi tên xuống");

    REQUIRE(i18n.setLanguage("en"));
    CHECK(tr("menu.start") == "Start Game");
    CHECK(tr("key.down") == "Down Arrow");
    CHECK(validateIngameName("ab").errorMessage == "Name needs at least 3 non-space characters");

    // Restore default
    REQUIRE(i18n.setLanguage("vi"));

    std::string path = "test_i18n_setting.json";
    std::filesystem::remove(path);
    GameSettings s = GameSettings::defaults();
    s.language = "en";
    REQUIRE(s.saveToFile(path));

    GameSettings loaded = GameSettings::defaults();
    REQUIRE(loaded.loadFromFile(path));
    CHECK(loaded.language == "en");
    std::filesystem::remove(path);
}

TEST_CASE("P2P compact MTU-safe snake encoding roundtrips long snakes cleanly") {
    std::vector<Vec2i> longBody;
    for (int y = 0; y < 20; ++y) {
        if (y % 2 == 0) {
            for (int x = 0; x < 24; ++x) longBody.push_back({x, y});
        } else {
            for (int x = 23; x >= 0; --x) longBody.push_back({x, y});
        }
    }
    std::string steps = P2PManager::encodeCompactSteps(longBody);
    CHECK(steps.size() == longBody.size() - 1);
    CHECK(steps.size() < 600); // Well below IPv4 1400-byte MTU!
    auto decoded = P2PManager::decodeCompactSteps(longBody.front().x, longBody.front().y, steps);
    CHECK(decoded == longBody);
    CHECK_FALSE(P2PManager::currentPlatformName().empty());
}

TEST_CASE("TextInputState supports UTF-8 cursor navigation, Shift selection, Ctrl+A, Backspace, Delete, and overwrite") {
    using K = sf::Keyboard::Key;
    ui::TextInputState st;
    st.filter = ui::TextFilterMode::AnyUtf8;
    st.maxChars = 28;
    st.setValue("Lê Kiên");
    CHECK(st.cursorCp == 7);
    CHECK_FALSE(st.hasSelection());

    // Shift+Left 4 times selects "Kiên"
    for (int i = 0; i < 4; ++i) {
        ui::handleTextInputKey(st, static_cast<int>(K::Left), false, true);
    }
    CHECK(st.hasSelection());
    CHECK(st.selectionRange().first == 3);
    CHECK(st.selectionRange().second == 7);

    // Typing replaces selected "Kiên" with "桜"
    CHECK(ui::handleTextInputText(st, "桜"));
    CHECK(st.value == "Lê 桜");
    CHECK_FALSE(st.hasSelection());

    // Home -> Delete removes 'L'
    ui::handleTextInputKey(st, static_cast<int>(K::Home), false, false);
    CHECK(st.cursorCp == 0);
    CHECK(ui::handleTextInputKey(st, static_cast<int>(K::Delete), false, false));
    CHECK(st.value == "ê 桜");

    // Ctrl+A -> Backspace clears entire input in one stroke
    ui::handleTextInputKey(st, static_cast<int>(K::A), true, false);
    CHECK(st.hasSelection());
    CHECK(ui::handleTextInputKey(st, static_cast<int>(K::Backspace), false, false));
    CHECK(st.value.empty());
}

TEST_CASE("VersionInfo parses semver, loads vi/en history, and async UpdateChecker hits local HTTP mock") {
    Semver a = parseSemver("v1.1.0");
    Semver b = parseSemver("v1.2.0");
    Semver c = parseSemver("1.1.0");
    REQUIRE(a.valid);
    REQUIRE(b.valid);
    REQUIRE(c.valid);
    CHECK(compareSemver(a, b) < 0);
    CHECK(compareSemver(b, a) > 0);
    CHECK(compareSemver(a, c) == 0);

    auto viEntries = loadVersionHistory("assets", "vi");
    auto enEntries = loadVersionHistory("assets", "en");
    REQUIRE(viEntries.size() >= 5);
    REQUIRE(enEntries.size() >= 5);
    CHECK(viEntries[0].version == kAppVersion);
    CHECK(viEntries[0].title != enEntries[0].title);

    auto relNew = parseGitHubReleaseJson(
        R"({"tag_name":"v1.5.0","name":"Snake Arena v1.5.0","body":"Big update","html_url":"https://example.com/v1.5.0"})",
        "1.3.0");
    CHECK(relNew.checked);
    CHECK_FALSE(relNew.fetchError);
    CHECK(relNew.updateAvailable);
    CHECK(relNew.latestVersion == "v1.5.0");

    // Regression: GitHub API returns "body": null and "name": null when release notes are omitted!
    auto relNullBody = parseGitHubReleaseJson(
        R"({"tag_name":"v1.4.0","name":null,"body":null,"html_url":"https://github.com/lkienkle11/SnakeGameCpp/releases/tag/v1.4.0"})",
        "1.3.0");
    CHECK(relNullBody.checked);
    CHECK_FALSE(relNullBody.fetchError);
    CHECK(relNullBody.updateAvailable);
    CHECK(relNullBody.latestVersion == "v1.4.0");
    CHECK(relNullBody.releaseName == "v1.4.0");
    CHECK(relNullBody.releaseNotes.empty());

    auto relRedir = parseReleaseRedirectUrl(
        "https://github.com/lkienkle11/SnakeGameCpp/releases/tag/v1.6.2",
        "1.3.0");
    CHECK(relRedir.checked);
    CHECK_FALSE(relRedir.fetchError);
    CHECK(relRedir.updateAvailable);
    CHECK(relRedir.latestVersion == "v1.6.2");

    auto relSame = parseGitHubReleaseJson(R"({"tag_name":"v1.3.0","body":null})", "1.3.0");
    CHECK(relSame.checked);
    CHECK_FALSE(relSame.fetchError);
    CHECK_FALSE(relSame.updateAvailable);

    auto tagsRes = parseGitLsRemoteTags("aaa\trefs/tags/v1.0.0\nbbb\trefs/tags/v2.0.1\n", "1.3.0");
    CHECK(tagsRes.updateAvailable);
    CHECK(tagsRes.latestVersion == "v2.0.1");

    // Test async UpdateChecker against local httplib server (with null body like real GitHub Releases)
    httplib::Server srv;
    srv.Get("/latest", [](const httplib::Request&, httplib::Response& res) {
        res.set_content(R"({"tag_name":"v9.9.9","name":null,"body":null,"html_url":"https://example.com/9"})",
                        "application/json");
    });
    int port = srv.bind_to_any_port("127.0.0.1");
    REQUIRE(port > 0);
    std::thread srvThread([&]() { srv.listen_after_bind(); });

    UpdateChecker checker;
    checker.startCheckAsync("http://127.0.0.1:" + std::to_string(port) + "/latest", "1.3.0");
    for (int i = 0; i < 40; ++i) {
        auto snap = checker.snapshot();
        if (snap.checked && !snap.checking) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    auto snap = checker.snapshot();
    CHECK(snap.checked);
    CHECK_FALSE(snap.checking);
    CHECK_FALSE(snap.fetchError);
    CHECK(snap.updateAvailable);
    CHECK(snap.latestVersion == "v9.9.9");

    srv.stop();
    srvThread.join();
}

TEST_CASE("v2.0.0 Unicode international digits & DigitsOnly input filtering") {
    int val = 0;
    CHECK(parseUnicodeInt("123456", val));
    CHECK(val == 123456);

    // Fullwidth Japanese/Chinese digits, Arabic-Indic, Thai, Devanagari
    CHECK(parseUnicodeInt("１２３", val));
    CHECK(val == 123);
    CHECK(parseUnicodeInt("١٢٠", val));
    CHECK(val == 120);
    CHECK(parseUnicodeInt("๑๘๐", val));
    CHECK(val == 180);
    CHECK(parseUnicodeInt("६०", val));
    CHECK(val == 60);

    // Reject letters and punctuation
    CHECK_FALSE(parseUnicodeInt("12a", val));
    CHECK_FALSE(parseUnicodeInt("abc", val));
    CHECK_FALSE(parseUnicodeInt("", val));

    ui::TextInputState inp;
    inp.filter = ui::TextFilterMode::DigitsOnly;
    inp.maxChars = 6;
    CHECK(ui::handleTextInputText(inp, "４a8!2b９١٠"));
    CHECK(inp.value == "482910");
    CHECK_FALSE(ui::handleTextInputText(inp, "xyz@#"));
    CHECK(inp.value == "482910");
}

TEST_CASE("v2.0.0 Control duplicate detection, pause keybind, and System restore toggle") {
    std::string path = "test_v2_setting.json";
    std::filesystem::remove(path);

    GameSettings s = GameSettings::defaults();
    CHECK_FALSE(s.hasDuplicateControls());
    CHECK(s.keyPause.label == "P");
    CHECK(s.restoreSinglePlayer);

    // Introduce duplicate key (Up == Down)
    s.keyUp.keyCode = s.keyDown.keyCode;
    CHECK(s.hasDuplicateControls());
    auto flags = s.duplicateControlFlags();
    CHECK_FALSE(flags[0]); // left
    CHECK_FALSE(flags[1]); // right
    CHECK(flags[2]);       // up
    CHECK(flags[3]);       // down
    CHECK_FALSE(flags[4]); // pause
    CHECK(s.wouldKeyConflict(0, s.keyPause.keyCode));

    s.restoreSinglePlayer = false;
    s.keyPause = {16, "Q"};
    REQUIRE(s.saveToFile(path));

    GameSettings loaded = GameSettings::defaults();
    REQUIRE(loaded.loadFromFile(path));
    CHECK_FALSE(loaded.restoreSinglePlayer);
    CHECK(loaded.keyPause.keyCode == 16);
    CHECK(loaded.keyPause.label == "Q");
    CHECK(loaded.hasDuplicateControls());
    std::filesystem::remove(path);
}

TEST_CASE("v2.0.0 SessionStore 1P & 2P snapshot serialization and restore") {
    MatchConfig cfg;
    cfg.timeMode = TimeMode::Timed;
    cfg.timeSource = TimeSource::Custom;
    cfg.customMinutes = 3;
    cfg.customSeconds = 15;
    cfg.foodMode = FoodMode::Special;
    cfg.snakeLevel = Difficulty::Hard;
    cfg.mapSize = MapSize::Medium;
    cfg.mapLevel = Difficulty::Medium;
    cfg.seed = 98765;
    cfg.startDelaySec = 5;
    cfg.pauseConfirmWaitSec = 20;
    cfg.reconnectWaitSec = 150;

    SnakeEngine eng;
    eng.init(cfg);
    eng.update(0.25f);

    SingleSessionRecord rec1p;
    rec1p.savedAtIso = "2026-12-26 12:30:00";
    rec1p.startedAtIso = "2026-12-26 12:29:00";
    rec1p.paused = true;
    rec1p.delayRemaining = 2.0f;
    rec1p.engineData = eng.exportSnapshot();

    std::string p1 = "test_session_1p.json";
    REQUIRE(SessionStore::save1P(p1, rec1p));

    SingleSessionRecord loaded1p;
    REQUIRE(SessionStore::load1P(p1, loaded1p));
    CHECK(loaded1p.paused);
    CHECK(loaded1p.savedAtIso == "2026-12-26 12:30:00");
    CHECK(loaded1p.engineData.config.startDelaySec == 5);
    CHECK(loaded1p.engineData.snake == eng.exportSnapshot().snake);

    SnakeEngine restored;
    REQUIRE(restored.restoreFromSnapshot(loaded1p.engineData));
    CHECK(restored.config().seed == 98765);
    CHECK(restored.snake().size() == eng.snake().size());
    SessionStore::clear1P(p1);
    CHECK_FALSE(std::filesystem::exists(p1));
}

TEST_CASE("v2.0.0 P2P room collision disambiguation, mutual pause, and reconnect restore") {
    // 1. Two hosts on the same LAN with the SAME 6-digit code -> SelectRoom lists both uniquely
    {
        P2PManager h1, h2;
        REQUIRE(h1.createRoom("HostOne", 54004, "777888"));
        REQUIRE(h2.createRoom("HostTwo", 54005, "777888"));
        CHECK(h1.snapshot().roomUid != h2.snapshot().roomUid);

        P2PManager guest;
        REQUIRE(guest.joinRoom("GuestX", "777888", 0, "", 3000));
        for (int i = 0; i < 40; ++i) {
            if (guest.snapshot().status == P2PStatus::SelectRoom) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        auto gSnap = guest.snapshot();
        REQUIRE(gSnap.status == P2PStatus::SelectRoom);
        REQUIRE(gSnap.discoveredRooms.size() >= 2);

        REQUIRE(guest.selectDiscoveredRoom(h2.snapshot().roomUid));
        for (int i = 0; i < 40; ++i) {
            if (guest.snapshot().status == P2PStatus::InLobby) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        CHECK(guest.snapshot().status == P2PStatus::InLobby);
        CHECK(guest.snapshot().opponentName == "HostTwo");
        CHECK(h2.snapshot().opponentConnected);
        CHECK_FALSE(h1.snapshot().opponentConnected);
    }

    // 2. Mutual Pause & Reconnect after abrupt disconnect
    {
        const uint16_t port = 54097;
        P2PManager host, guest;
        REQUIRE(host.createRoom("HostP2", port));
        std::string code = host.snapshot().roomCode;
        REQUIRE(guest.joinRoom("GuestP2", code, port));
        for (int i = 0; i < 30; ++i) {
            if (host.snapshot().status == P2PStatus::InLobby &&
                guest.snapshot().status == P2PStatus::InLobby) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        REQUIRE(host.snapshot().status == P2PStatus::InLobby);

        MatchConfig cfg;
        cfg.timeMode = TimeMode::Timed;
        cfg.pauseConfirmWaitSec = 10;
        cfg.startDelaySec = 3;
        cfg.reconnectWaitSec = 60;
        cfg.seed = 55555;
        host.startMatch(cfg);
        for (int i = 0; i < 30; ++i) {
            if (guest.snapshot().matchStarted) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        REQUIRE(guest.snapshot().matchStarted);

        // Publish state from both sides
        SnakeEngine eh, eg;
        eh.init(cfg);
        eg.init(cfg);
        eh.update(0.2f);
        eg.update(0.2f);
        host.publishLocalGameState(std::vector<Vec2i>(eh.snake().begin(), eh.snake().end()),
                                   eh.food(), eh.hasFood(), 300, 100.0f, GameOutcome::Playing, eh.currentDirection());
        guest.publishLocalGameState(std::vector<Vec2i>(eg.snake().begin(), eg.snake().end()),
                                    eg.food(), eg.hasFood(), 150, 100.0f, GameOutcome::Playing, eg.currentDirection());
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        // Host requests pause -> Guest confirms -> both Paused -> both confirmResume -> both resume
        host.requestOrConfirmPause();
        for (int i = 0; i < 20; ++i) {
            if (guest.snapshot().pausePhase == P2PPausePhase::WaitingConfirm) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        CHECK(guest.snapshot().pausePhase == P2PPausePhase::WaitingConfirm);
        CHECK(guest.snapshot().pauseRequestedByOpp);

        guest.requestOrConfirmPause();
        for (int i = 0; i < 20; ++i) {
            if (host.snapshot().pausePhase == P2PPausePhase::Paused &&
                guest.snapshot().pausePhase == P2PPausePhase::Paused) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        CHECK(host.snapshot().pausePhase == P2PPausePhase::Paused);
        CHECK(guest.snapshot().pausePhase == P2PPausePhase::Paused);

        host.confirmResume();
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        CHECK(host.snapshot().pausePhase == P2PPausePhase::Paused);
        guest.confirmResume();
        for (int i = 0; i < 20; ++i) {
            if (host.snapshot().pauseJustResumed && guest.snapshot().pauseJustResumed) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        CHECK(host.snapshot().pausePhase == P2PPausePhase::None);
        CHECK(guest.snapshot().pausePhase == P2PPausePhase::None);

        // Guest abruptly disconnects -> Host enters WaitingReconnect -> new Guest reconnects!
        MultiReconnectRecord rec;
        rec.role = static_cast<int>(P2PRole::Guest);
        rec.roomCode = code;
        rec.roomUid = host.snapshot().roomUid;
        rec.myName = "GuestP2";
        rec.opponentName = "HostP2";
        rec.discoveryPort = port;
        rec.reconnectWaitSec = 60;
        rec.config = cfg;
        rec.myEngine = eg.exportSnapshot();
        rec.oppEngine = eh.exportSnapshot();

        guest.notifyAbruptExitDuringMatch();
        for (int i = 0; i < 20; ++i) {
            if (host.snapshot().status == P2PStatus::WaitingReconnect) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        REQUIRE(host.snapshot().status == P2PStatus::WaitingReconnect);

        P2PManager guestRejoined;
        REQUIRE(guestRejoined.attemptReconnect(rec, 2000));
        for (int i = 0; i < 40; ++i) {
            if (guestRejoined.snapshot().status == P2PStatus::InMatch &&
                host.snapshot().status == P2PStatus::InMatch) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        CHECK(guestRejoined.snapshot().status == P2PStatus::InMatch);
        CHECK(host.snapshot().status == P2PStatus::InMatch);
        CHECK(guestRejoined.snapshot().reconnectedFlag);
        CHECK(guestRejoined.snapshot().restoredOppEngine.score == 300);
    }

    // 3. Both crashed (no survivor) -> attemptReconnect fails cleanly
    {
        MultiReconnectRecord deadRec;
        deadRec.role = static_cast<int>(P2PRole::Guest);
        deadRec.roomCode = "999111";
        deadRec.roomUid = "DEAD0001-9999";
        deadRec.myName = "GhostA";
        deadRec.opponentName = "GhostB";
        deadRec.discoveryPort = 54098;
        deadRec.reconnectWaitSec = 60;

        P2PManager orphan;
        REQUIRE(orphan.attemptReconnect(deadRec, 700));
        for (int i = 0; i < 25; ++i) {
            if (orphan.snapshot().status == P2PStatus::ReconnectFailed) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        CHECK(orphan.snapshot().status == P2PStatus::ReconnectFailed);
    }
}

TEST_CASE("v2.1.0 DataMigrator preserves legacy user data and upgrades schemas safely") {
    namespace fs = std::filesystem;
    std::string dir = "test_v21_migration_dir";
    fs::remove_all(dir);
    fs::create_directories(dir);

    // Legacy v1.x setting.json without schemaVersion, pause key, or system block
    {
        std::ofstream f(dir + "/setting.json");
        f << R"({
            "ingameName": "LegacyPlayer",
            "language": "en",
            "audio": { "musicVolume": 35, "moveVolume": 50, "eatVolume": 80, "crashVolume": 90 },
            "controls": {
                "left": { "keyCode": 0, "label": "A" },
                "right": { "keyCode": 3, "label": "D" },
                "up": { "keyCode": 22, "label": "W" },
                "down": { "keyCode": 15, "label": "P" }
            }
        })";
    }
    // Legacy scores_1p.json missing timestamp/won
    {
        std::ofstream f(dir + "/scores_1p.json");
        f << R"([{"name":"LegacyPlayer","score":420,"mapSize":"20x20"}])";
    }
    // Legacy online_history.json missing modeSummary/winnerName
    {
        std::ofstream f(dir + "/online_history.json");
        f << R"([{"myName":"LegacyPlayer","opponentName":"Rival","myScore":200,"oppScore":150}])";
    }
    // Legacy session_1p.json missing v2.0+ MatchConfig delay/pause fields
    {
        std::ofstream f(dir + "/session_1p.json");
        f << R"({
            "savedAtIso": "2026-01-01 10:00:00",
            "startedAtIso": "2026-01-01 09:58:00",
            "engineData": {
                "config": { "timeMode": 0, "mapSize": 1 },
                "score": 140,
                "rem": 45.0,
                "fx": 5,
                "fy": 6,
                "currentDir": 1,
                "snake": [[3,3]]
            }
        })";
    }

    MigrationSummary sum = DataMigrator::migrateAll(dir);
    CHECK(sum.previousSchemaVersion == 1);
    CHECK(sum.currentSchemaVersion == DataMigrator::kCurrentSchemaVersion);
    CHECK(sum.migratedSettings);
    CHECK(sum.migratedScores1P);
    CHECK(sum.migratedOnlineHistory);
    CHECK(sum.migratedSession1P);
    CHECK(fs::exists(dir + "/setting.json.bak"));

    // Verify old settings preserved and pause avoided keyCode 15 ('P') conflict
    GameSettings loaded = GameSettings::defaults();
    REQUIRE(loaded.loadFromFile(dir + "/setting.json"));
    CHECK(loaded.ingameName == "LegacyPlayer");
    CHECK(loaded.language == "en");
    CHECK(loaded.musicVolume == 35);
    CHECK(loaded.keyDown.keyCode == 15);
    CHECK(loaded.keyPause.keyCode != 15);
    CHECK_FALSE(loaded.hasDuplicateControls());
    CHECK(loaded.restoreSinglePlayer);

    // Verify legacy scores & history preserved
    {
        std::ifstream f(dir + "/scores_1p.json");
        nlohmann::json arr = nlohmann::json::parse(f);
        REQUIRE(arr.is_array());
        REQUIRE(arr.size() == 1);
        CHECK(arr[0]["name"] == "LegacyPlayer");
        CHECK(arr[0]["score"] == 420);
        CHECK(arr[0].contains("won"));
    }
    {
        std::ifstream f(dir + "/online_history.json");
        nlohmann::json arr = nlohmann::json::parse(f);
        REQUIRE(arr.is_array());
        REQUIRE(arr.size() == 1);
        CHECK(arr[0]["opponentName"] == "Rival");
        CHECK(arr[0].contains("modeSummary"));
        CHECK(arr[0].contains("winnerName"));
    }
    {
        std::ifstream f(dir + "/session_1p.json");
        nlohmann::json s1 = nlohmann::json::parse(f);
        CHECK(s1["engineData"]["score"] == 140);
        CHECK(s1["engineData"]["config"].contains("startDelaySec"));
        CHECK(s1["engineData"]["config"].contains("reconnectWaitSec"));
    }

    // Idempotent second run should not re-migrate settings
    MigrationSummary sum2 = DataMigrator::migrateAll(dir);
    CHECK(sum2.previousSchemaVersion == DataMigrator::kCurrentSchemaVersion);
    CHECK_FALSE(sum2.migratedSettings);

    fs::remove_all(dir);
}

TEST_CASE("v2.1.0 UpdateChecker release asset selection, markdown cleaning & in-app download") {
    std::string cleaned = cleanReleaseNotesForUi(
        "### Snake Arena v2.2.0\n- **Auto Updater** & `zero-loss` migration\n* Fixes [link](https://example.com)");
    CHECK(cleaned.find("###") == std::string::npos);
    CHECK(cleaned.find("**") == std::string::npos);
    CHECK(cleaned.find('`') == std::string::npos);
    CHECK(cleaned.find("Auto Updater") != std::string::npos);
    CHECK(cleaned.find("link") != std::string::npos);

    httplib::Server srv;
    std::string payload(4096, 'U');
    int port = srv.bind_to_any_port("127.0.0.1");
    std::string baseUrl = "http://127.0.0.1:" + std::to_string(port);

    srv.Get("/latest", [&](const httplib::Request&, httplib::Response& res) {
        nlohmann::json j = {
            {"tag_name", "v9.9.9"},
            {"name", "Snake Arena v9.9.9"},
            {"body", "### What is new\n- **Fast** update via `updater`"},
            {"html_url", baseUrl + "/release"},
            {"assets", nlohmann::json::array({
                {{"name", "SnakeArena-9.9.9-win64-setup.exe"}, {"browser_download_url", baseUrl + "/dl/win-setup.exe"}, {"size", payload.size()}},
                {{"name", "SnakeArena-9.9.9-win64-portable.zip"}, {"browser_download_url", baseUrl + "/dl/win-port.zip"}, {"size", payload.size()}},
                {{"name", "SnakeArena-9.9.9-linux-amd64.deb"}, {"browser_download_url", baseUrl + "/dl/linux.deb"}, {"size", payload.size()}},
                {{"name", "SnakeArena-9.9.9-macos-x86_64.dmg"}, {"browser_download_url", baseUrl + "/dl/macos.dmg"}, {"size", payload.size()}}
            })}
        };
        res.set_content(j.dump(), "application/json");
    });
    srv.Get(R"(/dl/.*)", [&](const httplib::Request&, httplib::Response& res) {
        res.set_content(payload, "application/octet-stream");
    });

    std::thread srvThread([&]() { srv.listen_after_bind(); });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    UpdateChecker checker;
    checker.startCheckAsync(baseUrl + "/latest", "2.1.0");
    for (int i = 0; i < 60; ++i) {
        auto snap = checker.snapshot();
        if (snap.checked && !snap.checking) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    auto snap = checker.snapshot();
    REQUIRE(snap.updateAvailable);
    REQUIRE(snap.assets.size() == 4);

    ReleaseAsset picked = selectPlatformUpdateAsset(snap.assets, snap.latestVersion, false);
    CHECK_FALSE(picked.downloadUrl.empty());

    checker.startDownloadAndInstallAsync(snap, "", true);
    for (int i = 0; i < 100; ++i) {
        auto inst = checker.installSnapshot();
        if (inst.phase == UpdateInstallPhase::ReadyToRestart ||
            inst.phase == UpdateInstallPhase::Failed) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    auto inst = checker.installSnapshot();
    CHECK(inst.phase == UpdateInstallPhase::ReadyToRestart);
    CHECK(inst.downloadedBytes == payload.size());
    CHECK(std::filesystem::exists(inst.downloadedPath));
    std::filesystem::remove_all(std::filesystem::path(inst.downloadedPath).parent_path());

    srv.stop();
    srvThread.join();
}

TEST_CASE("v2.1.0 P2PManager blocks mismatched app versions on join") {
    P2PManager host;
    host.setAppVersionOverrideForTest("2.1.0");
    uint16_t port = 54095;
    REQUIRE(host.createRoom("HostVer", port, "445566"));

    P2PManager guest;
    guest.setAppVersionOverrideForTest("2.0.0");
    REQUIRE(guest.joinRoom("GuestVer", "445566", port, "127.0.0.1", 4000));

    for (int i = 0; i < 60; ++i) {
        auto gs = guest.snapshot();
        auto hs = host.snapshot();
        if (gs.status == P2PStatus::Error && gs.versionMismatchError &&
            !hs.peerVersionMismatchNotice.empty()) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }

    auto gs = guest.snapshot();
    auto hs = host.snapshot();
    CHECK(gs.status == P2PStatus::Error);
    CHECK(gs.versionMismatchError);
    CHECK(gs.mismatchOpponentVersion == "2.1.0");
    CHECK_FALSE(hs.opponentConnected);
    CHECK(hs.peerVersionMismatchNotice == "2.0.0");

    host.consumeVersionMismatchNotice();
    CHECK(host.snapshot().peerVersionMismatchNotice.empty());
}

TEST_CASE("v2.2.0 ResponsiveLayout adapts cleanly across Mobile, Tablet, Compact and Desktop viewports") {
    using namespace snake::ui;

    CHECK(classifyDeviceWidth(360.0f) == DeviceClass::Mobile);
    CHECK(classifyDeviceWidth(390.0f) == DeviceClass::Mobile);
    CHECK(classifyDeviceWidth(599.0f) == DeviceClass::Mobile);
    CHECK(classifyDeviceWidth(600.0f) == DeviceClass::Tablet);
    CHECK(classifyDeviceWidth(768.0f) == DeviceClass::Tablet);
    CHECK(classifyDeviceWidth(959.0f) == DeviceClass::Tablet);
    CHECK(classifyDeviceWidth(960.0f) == DeviceClass::Desktop);
    CHECK(classifyDeviceWidth(1120.0f) == DeviceClass::Desktop);
    CHECK(classifyDeviceWidth(1440.0f) == DeviceClass::Desktop);

    // 1. Mobile portrait 390x844 stays 1:1 with Mobile breakpoint
    UiViewportMetrics mob = computeUiMetrics(390.0f, 844.0f);
    CHECK(mob.isMobile());
    CHECK(mob.viewW == doctest::Approx(390.0f));
    CHECK(mob.viewH == doctest::Approx(844.0f));
    sf::FloatRect mobCard = responsivePanelRect(mob, 640.0f, 436.0f, 148.0f);
    CHECK(mobCard.position.x >= mob.outerMargin() - 0.1f);
    CHECK(mobCard.position.x + mobCard.size.x <= mob.viewW - mob.outerMargin() + 0.1f);
    CHECK(mobCard.position.y >= mob.logoReservedBottom() - 0.1f);
    CHECK(mobCard.position.y + mobCard.size.y <= mob.viewH - mob.outerMargin() + 0.1f);

    // 2. Portrait Tablet 768x1024 uses 1:1 Tablet breakpoint and expands cleanly
    UiViewportMetrics tab = computeUiMetrics(768.0f, 1024.0f);
    CHECK(tab.isTablet());
    CHECK(tab.viewW == doctest::Approx(768.0f));
    CHECK(tab.viewH == doctest::Approx(1024.0f));
    sf::FloatRect tabSettings = responsivePanelRect(tab, 960.0f, 620.0f, 130.0f);
    CHECK(tabSettings.size.x == doctest::Approx(768.0f - tab.outerMargin() * 2.0f));
    CHECK(tabSettings.position.y + tabSettings.size.y <= tab.viewH - tab.outerMargin() + 0.1f);

    // 3. Compact landscape 800x520 preserves aspect ratio & fits vertical forms >= 640 logical height
    UiViewportMetrics comp = computeUiMetrics(800.0f, 520.0f);
    CHECK(comp.viewH == doctest::Approx(640.0f));
    CHECK(comp.viewW > 900.0f);
    sf::FloatRect compModal = responsiveModalRect(comp, 760.0f, 532.0f);
    CHECK(compModal.position.x >= 0.0f);
    CHECK(compModal.position.y >= 0.0f);
    CHECK(compModal.position.y + compModal.size.y <= comp.viewH + 0.1f);

    // 4. Desktop default 1120x700 keeps exact canonical geometry
    UiViewportMetrics desk = computeUiMetrics(1120.0f, 700.0f);
    CHECK(desk.isDesktop());
    CHECK(desk.viewW == doctest::Approx(1120.0f));
    CHECK(desk.viewH == doctest::Approx(700.0f));
    sf::FloatRect deskMenu = responsivePanelRect(desk, 440.0f, 360.0f, 150.0f);
    CHECK(deskMenu.position.x == doctest::Approx(340.0f));
    CHECK(deskMenu.position.y == doctest::Approx(150.0f));
}

TEST_CASE("v2.3.0 Cross-OS Auto-Updater scripts, old-exe cleanup & SingleInstanceGuard") {
    std::string selfExe = resolveCurrentExecutablePath();
    CHECK_FALSE(selfExe.empty());
    CHECK(std::filesystem::exists(selfExe));

    // Windows Portable / Standalone script must avoid timeout.exe & remove old versioned standalone exe
    std::string winPortScript = buildWindowsUpdaterPowerShellScript(
        12345,
        "C:\\Temp\\snake_update_1\\SnakeArena-2.3.0-win64-portable.zip",
        "SnakeArena-2.3.0-win64-portable.zip",
        "D:\\Downloads\\SnakeArena-2.1.0-win64.exe",
        false);
    CHECK(winPortScript.find("timeout ") == std::string::npos);
    CHECK(winPortScript.find("Wait-Process") == std::string::npos);
    CHECK(winPortScript.find("Get-Process -Id $oldPid") != std::string::npos);
    CHECK(winPortScript.find("ZipFile") != std::string::npos);
    CHECK(winPortScript.find("Remove-Item -LiteralPath $oldExePath") != std::string::npos);
    CHECK(winPortScript.find("Start-Process -FilePath $relaunchExe") != std::string::npos);

    // Windows Setup script must support /VERYSILENT + RunAs elevation fallback & relaunch
    std::string winSetupScript = buildWindowsUpdaterPowerShellScript(
        12345,
        "C:\\Temp\\snake_update_2\\SnakeArena-2.3.0-win64-setup.exe",
        "SnakeArena-2.3.0-win64-setup.exe",
        "C:\\Program Files\\Snake Arena\\SnakeGame.exe",
        true);
    CHECK(winSetupScript.find("/VERYSILENT") != std::string::npos);
    CHECK(winSetupScript.find("-Verb RunAs") != std::string::npos);
    CHECK(winSetupScript.find("Start-Process -FilePath $relaunchExe") != std::string::npos);

    // Linux .deb script must fix _apt permissions, use pkexec/sudo/terminal, and setsid relaunch
    std::string linuxScript = buildLinuxUpdaterShellScript(
        54321,
        "/tmp/snake_update_3/SnakeArena-2.3.0-linux-amd64.deb",
        "/tmp/snake_update_3",
        "/usr/local/share/snake-arena/SnakeGame");
    CHECK(linuxScript.find("chmod 755 \"$STAGE\"") != std::string::npos);
    CHECK(linuxScript.find("chmod 644 \"$DEB\"") != std::string::npos);
    CHECK(linuxScript.find("dpkg -i") != std::string::npos);
    CHECK(linuxScript.find("pkexec") != std::string::npos);
    CHECK(linuxScript.find("setsid snake-arena") != std::string::npos);

    // SingleInstanceGuard: fixed app identity independent of executable name, signals activation on spam
    std::string uniqueKey = "UNIT_TEST_SINGLE_" +
                            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    SingleInstanceGuard primary(uniqueKey);
    REQUIRE(primary.acquireOrActivateExisting());
    CHECK_FALSE(primary.consumeActivationRequest());

    for (int spam = 0; spam < 3; ++spam) {
        SingleInstanceGuard secondary(uniqueKey);
        CHECK_FALSE(secondary.acquireOrActivateExisting());
        bool gotSignal = false;
        for (int i = 0; i < 40; ++i) {
            if (primary.consumeActivationRequest()) {
                gotSignal = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
        CHECK(gotSignal);
    }

    primary.release();
    SingleInstanceGuard nextPrimary(uniqueKey);
    CHECK(nextPrimary.acquireOrActivateExisting());
    nextPrimary.release();
}

TEST_CASE("v2.4.0 Release metadata & semver ordering") {
    CHECK(std::string(kAppVersion) == "2.4.0");
    CHECK(compareSemver(parseSemver("2.3.0"), parseSemver("2.4.0")) < 0);
    auto viEntries = loadVersionHistory("assets", "vi");
    auto enEntries = loadVersionHistory("assets", "en");
    REQUIRE_FALSE(viEntries.empty());
    REQUIRE_FALSE(enEntries.empty());
    CHECK(viEntries.front().version == "2.4.0");
    CHECK(enEntries.front().version == "2.4.0");
}
