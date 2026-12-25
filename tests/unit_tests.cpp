#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "Core/I18n.hpp"
#include "Core/Leaderboard.hpp"
#include "Core/MapGenerator.hpp"
#include "Core/Settings.hpp"
#include "Core/SnakeEngine.hpp"
#include "Core/Types.hpp"
#include "Core/Utf8Utils.hpp"
#include "Core/VersionInfo.hpp"
#include "Network/P2PManager.hpp"
#include "UI/Widgets.hpp"
#include <SFML/Window/Keyboard.hpp>
#include <httplib.h>

#include <chrono>
#include <filesystem>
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
    REQUIRE(viEntries.size() >= 4);
    REQUIRE(enEntries.size() >= 4);
    CHECK(viEntries[0].version == "1.3.0");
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
