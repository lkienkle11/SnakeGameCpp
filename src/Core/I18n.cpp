#include "Core/I18n.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace snake {

I18n& I18n::instance() {
    static I18n inst;
    return inst;
}

I18n::I18n() {
    loadBuiltins();
}

void I18n::loadBuiltins() {
    // Built-in minimal fallback tables (overridden & extended by assets/locales/*.json)
    tables_["vi"] = {
        {"err.name.empty", "Tên ingame không được để trống"},
        {"err.name.utf8", "Tên chứa mã UTF-8 không hợp lệ"},
        {"err.name.trim", "Tên không được chứa khoảng trắng ở đầu hoặc cuối"},
        {"err.name.ctrl", "Tên không được chứa ký tự điều khiển"},
        {"err.name.spaces", "Tên không được chỉ chứa khoảng trắng"},
        {"err.name.minlen", "Tên phải có ít nhất 3 ký tự (không tính khoảng trắng)"},
        {"err.name.maxlen", "Tên tối đa 28 ký tự"},
        {"err.p2p.socket", "Không thể mở cổng mạng cục bộ"},
        {"err.p2p.discovery", "Không thể mở cổng tìm phòng LAN"},
        {"err.p2p.not_found", "Không tìm thấy phòng (sai mã hoặc khác mạng LAN/WiFi)"},
        {"err.p2p.full", "Phòng đã đầy (tối đa 2 người chơi)"},
        {"err.p2p.dup_name", "Tên ingame của đối phương trùng với bạn, vui lòng đổi tên trong cài đặt"},
        {"err.p2p.ping", "Kết nối mạng chập chờn (ping > 600ms), không vào được phòng"},
        {"err.p2p.host_left", "Chủ phòng đã thoát"},
        {"err.p2p.generic", "Không thể gia nhập phòng"},
        {"err.p2p.version_mismatch", "Khác phiên bản app (bạn: {0}, đối phương: {1}). Vui lòng cập nhật lên bản mới nhất để chơi cùng nhau!"},
        {"err.p2p.host_peer_mismatch", "Đối phương dùng phiên bản {0} khác với bạn ({1}), cần cập nhật để tham gia!"},
        {"key.left", "Mũi tên trái"},
        {"key.right", "Mũi tên phải"},
        {"key.up", "Mũi tên lên"},
        {"key.down", "Mũi tên xuống"},
        {"about.version_history", "Thông tin phiên bản"},
        {"about.check_update", "Check cập nhật"},
        {"about.update_available_btn", "Đã có bản cập nhật mới"},
        {"about.checking", "Đang kiểm tra cập nhật..."},
        {"about.up_to_date", "Đang dùng phiên bản mới nhất ({0})"},
        {"about.check_failed", "Không thể kiểm tra cập nhật (kiểm tra mạng)"},
        {"about.history_title", "Danh sách bản cập nhật"},
        {"about.scroll_hint", "Cuộn chuột hoặc bấm nút Lên/Xuống để xem toàn bộ"},
        {"update.dialog_title", "Đã có bản cập nhật mới"},
        {"update.dialog_body", "Đã có bản cập nhật {0} (hiện tại: {1}). Bạn có muốn cập nhật ngay?"},
        {"update.now", "Cập nhật ngay"},
        {"update.later", "Để sau"},
        {"update.opened", "Đã mở trang phát hành bản {0}"},
    };
    tables_["en"] = {
        {"err.name.empty", "Ingame name cannot be empty"},
        {"err.name.utf8", "Name contains invalid UTF-8 sequence"},
        {"err.name.trim", "Name must not have leading or trailing spaces"},
        {"err.name.ctrl", "Name must not contain control characters"},
        {"err.name.spaces", "Name cannot consist only of spaces"},
        {"err.name.minlen", "Name needs at least 3 non-space characters"},
        {"err.name.maxlen", "Name can be at most 28 characters"},
        {"err.p2p.socket", "Failed to open local network port"},
        {"err.p2p.discovery", "Failed to open LAN discovery port"},
        {"err.p2p.not_found", "Room not found (wrong code or different LAN/WiFi)"},
        {"err.p2p.full", "Room is full (max 2 players)"},
        {"err.p2p.dup_name", "Opponent has the same ingame name; please change yours in Settings"},
        {"err.p2p.ping", "Unstable network connection (ping > 600ms), cannot join"},
        {"err.p2p.host_left", "Host closed the room"},
        {"err.p2p.generic", "Unable to join room"},
        {"err.p2p.version_mismatch", "App version mismatch (yours: {0}, peer: {1}). Please update to the latest version to play together!"},
        {"err.p2p.host_peer_mismatch", "Peer is on version {0} (yours: {1}); both players must be on the same latest version!"},
        {"key.left", "Left Arrow"},
        {"key.right", "Right Arrow"},
        {"key.up", "Up Arrow"},
        {"key.down", "Down Arrow"},
        {"about.version_history", "Version History"},
        {"about.check_update", "Check for Updates"},
        {"about.update_available_btn", "New Update Available"},
        {"about.checking", "Checking for updates..."},
        {"about.up_to_date", "You are on the latest version ({0})"},
        {"about.check_failed", "Could not check updates (check connection)"},
        {"about.history_title", "Version Update History"},
        {"about.scroll_hint", "Scroll mouse wheel or use Up/Down buttons to read all"},
        {"update.dialog_title", "New Update Available"},
        {"update.dialog_body", "Update {0} is available (current: {1}). Update now?"},
        {"update.now", "Update Now"},
        {"update.later", "Later"},
        {"update.opened", "Opened release page for {0}"},
    };
    languages_ = {{"vi", "Tiếng Việt"}, {"en", "English"}};
}

void I18n::init(const std::string& assetsDir) {
    assetsDir_ = assetsDir;
    namespace fs = std::filesystem;
    std::string dir = assetsDir + "/locales";
    if (!fs::exists(dir) || !fs::is_directory(dir)) return;

    std::vector<LocaleInfo> discovered;
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        std::ifstream in(entry.path());
        if (!in.is_open()) continue;
        try {
            nlohmann::json j;
            in >> j;
            std::string code = entry.path().stem().string();
            std::string disp = code;
            if (j.contains("_meta") && j["_meta"].is_object()) {
                code = j["_meta"].value("code", code);
                disp = j["_meta"].value("name", disp);
            }
            auto& tbl = tables_[code];
            for (auto it = j.begin(); it != j.end(); ++it) {
                if (it.key() == "_meta" || !it.value().is_string()) continue;
                tbl[it.key()] = it.value().get<std::string>();
            }
            discovered.push_back({code, disp});
        } catch (...) {
        }
    }
    if (!discovered.empty()) {
        // Put vi first, en second, then alphabetical for any added languages
        std::sort(discovered.begin(), discovered.end(), [](const LocaleInfo& a, const LocaleInfo& b) {
            if (a.code == "vi") return true;
            if (b.code == "vi") return false;
            if (a.code == "en") return true;
            if (b.code == "en") return false;
            return a.code < b.code;
        });
        languages_ = std::move(discovered);
    }
}

bool I18n::setLanguage(const std::string& code) {
    if (tables_.find(code) == tables_.end()) return false;
    currentLang_ = code;
    return true;
}

std::string I18n::tr(const std::string& key) const {
    auto langIt = tables_.find(currentLang_);
    if (langIt != tables_.end()) {
        auto it = langIt->second.find(key);
        if (it != langIt->second.end()) return it->second;
    }
    auto viIt = tables_.find("vi");
    if (viIt != tables_.end()) {
        auto it = viIt->second.find(key);
        if (it != viIt->second.end()) return it->second;
    }
    return key;
}

std::string I18n::trFmt(const std::string& key, const std::vector<std::string>& args) const {
    std::string out = tr(key);
    for (size_t i = 0; i < args.size(); ++i) {
        std::string token = "{" + std::to_string(i) + "}";
        size_t pos = 0;
        while ((pos = out.find(token, pos)) != std::string::npos) {
            out.replace(pos, token.size(), args[i]);
            pos += args[i].size();
        }
    }
    return out;
}

} // namespace snake
