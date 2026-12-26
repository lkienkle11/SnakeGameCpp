#include "Core/Settings.hpp"
#include "Core/I18n.hpp"
#include "Core/Utf8Utils.hpp"
#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

namespace snake {

const std::vector<PresetColor>& GameSettings::getColorPresets() {
    static std::vector<PresetColor> presets;
    presets = {
        {tr("color.green"), {34, 197, 94, 255}},
        {tr("color.blue"), {59, 130, 246, 255}},
        {tr("color.red"), {239, 68, 68, 255}},
        {tr("color.purple"), {168, 85, 247, 255}},
        {tr("color.yellow"), {234, 179, 8, 255}},
        {tr("color.pink"), {236, 72, 153, 255}},
        {tr("color.darkgray"), {51, 65, 85, 255}},
        {tr("color.white"), {248, 250, 252, 255}},
        {tr("color.black"), {15, 23, 42, 255}},
    };
    return presets;
}

GameSettings GameSettings::defaults() {
    return GameSettings{};
}

static int clampVol(int v) {
    return std::max(0, std::min(100, v));
}

bool GameSettings::loadFromFile(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) return false;
    try {
        nlohmann::json j;
        in >> j;

        if (j.contains("language") && j["language"].is_string()) {
            language = j["language"].get<std::string>();
            if (language.empty()) language = "vi";
        }
        if (j.contains("ingameName") && j["ingameName"].is_string()) {
            std::string candidate = j["ingameName"].get<std::string>();
            if (validateIngameName(candidate).valid) {
                ingameName = candidate;
            }
        }
        if (j.contains("audio") && j["audio"].is_object()) {
            const auto& a = j["audio"];
            if (a.contains("musicVolume") && a["musicVolume"].is_number_integer())
                musicVolume = clampVol(a["musicVolume"].get<int>());
            if (a.contains("moveVolume") && a["moveVolume"].is_number_integer())
                moveVolume = clampVol(a["moveVolume"].get<int>());
            if (a.contains("eatVolume") && a["eatVolume"].is_number_integer())
                eatVolume = clampVol(a["eatVolume"].get<int>());
            if (a.contains("crashVolume") && a["crashVolume"].is_number_integer())
                crashVolume = clampVol(a["crashVolume"].get<int>());
        }
        if (j.contains("visual") && j["visual"].is_object()) {
            const auto& v = j["visual"];
            if (v.contains("targetFps") && v["targetFps"].is_number_integer()) {
                int fps = v["targetFps"].get<int>();
                targetFps = (fps == 60) ? 60 : 30;
            }
            auto loadCol = [&](const char* key, ColorRGBA& target) {
                if (v.contains(key) && v[key].is_string()) {
                    ColorRGBA parsed;
                    if (ColorRGBA::fromHex(v[key].get<std::string>(), parsed)) {
                        target = parsed;
                    }
                }
            };
            loadCol("snakeColor", snakeColor);
            loadCol("wallColor", wallColor);
            loadCol("foodColor", foodColor);
            loadCol("scoreColor", scoreColor);
            loadCol("timerColor", timerColor);

            if (v.contains("scorePosition") && v["scorePosition"].is_string()) {
                scorePosition = (v["scorePosition"].get<std::string>() == "TopLeft")
                                    ? ScorePosition::TopLeft
                                    : ScorePosition::TopRight;
            }
            if (v.contains("foodShape") && v["foodShape"].is_string()) {
                foodShape = (v["foodShape"].get<std::string>() == "Square")
                                ? FoodShape::Square
                                : FoodShape::Circle;
            }
        }
        if (j.contains("controls") && j["controls"].is_object()) {
            const auto& c = j["controls"];
            auto loadKey = [&](const char* key, KeyBinding& kb) {
                if (c.contains(key) && c[key].is_object()) {
                    if (c[key].contains("keyCode") && c[key]["keyCode"].is_number_integer())
                        kb.keyCode = c[key]["keyCode"].get<int>();
                    if (c[key].contains("label") && c[key]["label"].is_string())
                        kb.label = c[key]["label"].get<std::string>();
                }
            };
            loadKey("left", keyLeft);
            loadKey("right", keyRight);
            loadKey("up", keyUp);
            loadKey("down", keyDown);
            loadKey("pause", keyPause);
        }
        if (j.contains("system") && j["system"].is_object()) {
            const auto& sys = j["system"];
            if (sys.contains("restoreSinglePlayer") && sys["restoreSinglePlayer"].is_boolean()) {
                restoreSinglePlayer = sys["restoreSinglePlayer"].get<bool>();
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

std::array<bool, 5> GameSettings::duplicateControlFlags() const {
    const int codes[5] = {keyLeft.keyCode, keyRight.keyCode, keyUp.keyCode, keyDown.keyCode, keyPause.keyCode};
    std::array<bool, 5> dup{false, false, false, false, false};
    for (int i = 0; i < 5; ++i) {
        if (codes[i] < 0) continue;
        for (int j = i + 1; j < 5; ++j) {
            if (codes[i] == codes[j]) {
                dup[i] = true;
                dup[j] = true;
            }
        }
    }
    return dup;
}

bool GameSettings::hasDuplicateControls() const {
    auto flags = duplicateControlFlags();
    for (bool b : flags) {
        if (b) return true;
    }
    return false;
}

bool GameSettings::wouldKeyConflict(int targetIdx, int keyCode) const {
    if (keyCode < 0) return false;
    const int codes[5] = {keyLeft.keyCode, keyRight.keyCode, keyUp.keyCode, keyDown.keyCode, keyPause.keyCode};
    for (int i = 0; i < 5; ++i) {
        if (i != targetIdx && codes[i] == keyCode) return true;
    }
    return false;
}

bool GameSettings::saveToFile(const std::string& path) const {
    nlohmann::json j;
    j["schemaVersion"] = 3;
    j["language"] = language.empty() ? "vi" : language;
    // Never persist an invalid ingameName
    if (!ingameName.empty() && validateIngameName(ingameName).valid) {
        j["ingameName"] = ingameName;
    } else {
        j["ingameName"] = "";
    }
    j["audio"] = {
        {"musicVolume", clampVol(musicVolume)},
        {"moveVolume", clampVol(moveVolume)},
        {"eatVolume", clampVol(eatVolume)},
        {"crashVolume", clampVol(crashVolume)},
    };
    j["visual"] = {
        {"targetFps", (targetFps == 60) ? 60 : 30},
        {"snakeColor", snakeColor.toHex()},
        {"wallColor", wallColor.toHex()},
        {"foodColor", foodColor.toHex()},
        {"scoreColor", scoreColor.toHex()},
        {"timerColor", timerColor.toHex()},
        {"scorePosition", scorePosition == ScorePosition::TopLeft ? "TopLeft" : "TopRight"},
        {"foodShape", foodShape == FoodShape::Square ? "Square" : "Circle"},
    };
    j["controls"] = {
        {"left", {{"keyCode", keyLeft.keyCode}, {"label", keyLeft.label}}},
        {"right", {{"keyCode", keyRight.keyCode}, {"label", keyRight.label}}},
        {"up", {{"keyCode", keyUp.keyCode}, {"label", keyUp.label}}},
        {"down", {{"keyCode", keyDown.keyCode}, {"label", keyDown.label}}},
        {"pause", {{"keyCode", keyPause.keyCode}, {"label", keyPause.label}}},
    };
    j["system"] = {
        {"restoreSinglePlayer", restoreSinglePlayer},
    };

    std::ofstream out(path);
    if (!out.is_open()) return false;
    out << j.dump(2) << std::endl;
    return out.good();
}

} // namespace snake
