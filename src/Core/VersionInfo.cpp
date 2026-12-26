#include "Core/VersionInfo.hpp"

#include <httplib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <winhttp.h>
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 0x00000800
#endif
#else
#include <cstdio>
#endif

namespace snake {

namespace {

std::vector<VersionEntry> builtinVersionHistory(const std::string& lang) {
    bool isEn = (lang == "en");
    if (isEn) {
        return {
            {
                "2.0.0",
                "2026-12-26",
                "Version 2.0.0 - Pause, Countdown Delay, Restore/Reconnect & Duplicate Guards",
                {
                    "Real-time duplicate key prevention with red warning triangle badges and Start Menu validation dialog.",
                    "Pause button & customizable shortcut (default P) for 1P and 2P (with configurable 10-180s opponent confirmation wait).",
                    "Countdown Delay before start, after pause, and after restore (Not set, 3s, 5s, 10s, 15s).",
                    "System tab for 1P crash/exit restore and 2P disconnect reconnect wait (60-600s).",
                    "Left-aligned vertical scrollable 2P lobby info, unique roomUid disambiguation on LAN, and international Unicode digit inputs."
                }
            },
            {
                "1.3.0",
                "2026-12-25",
                "Version 1.3.0 - Update Checker Fix & CI/CD E2E Gate",
                {
                    "Fixed crash/network error when GitHub Releases API returns null body/name fields (affected Windows, macOS, and Linux).",
                    "Added fallback update resolution via GitHub latest release redirect URL and git tags when API rate-limited.",
                    "Prompt update dialog automatically right at startup across menus when a newer release exists.",
                    "Added GitHub Actions CI test pipeline running C++ unit tests, 2-process P2P tests, Playwright E2E, and .deb checks."
                }
            },
            {
                "1.2.0",
                "2026-12-25",
                "Version 1.2.0 - Cross-OS LAN P2P Fix & Clean Title",
                {
                    "Added active Host multicast/broadcast beaconing + UDP hole punching across Windows Public Wi-Fi, macOS, and Linux.",
                    "Filtered 169.254.x.x APIPA and prioritized physical Wi-Fi/Ethernet IPs ahead of virtual WSL/VMware adapters.",
                    "Extended LAN search timeout to 10s for firewall prompts, added NSLocalNetworkUsageDescription on macOS and Firewall rule in Windows Setup.",
                    "Simplified window title to Snake Arena and removed OS labels from 2P lobby cards."
                }
            },
            {
                "1.1.0",
                "2026-12-25",
                "Version 1.1.0 - Version History, Update Checker & HUD Polish",
                {
                    "Added scrollable multi-language Version History dialog inside Game Details.",
                    "Added non-blocking background GitHub Release update checker and Check Update button.",
                    "Separated Score, Timer, and Ping HUD cards cleanly outside the playable board in 1P & 2P.",
                    "Removed redundant autosave notice text from Settings.",
                    "Updated README documentation with setup guides for Windows, macOS, and Ubuntu Linux."
                }
            },
            {
                "1.0.0",
                "2026-12-25",
                "Version 1.0.0 - Initial Cross-Platform Release",
                {
                    "Built smooth 2D Snake Arena gameplay in C++17 & SFML 3.1.0 with 30/60 FPS and procedural audio.",
                    "Single Player modes (Timed/Untimed, Normal/Special food, Top 5 leaderboard skipping score 0).",
                    "Serverless LAN/WiFi P2P 2-Player mode with 6-digit code, UTF-8 duplicate-name check, >600ms ping guard, and Spectator view.",
                    "Hamiltonian-cycle-preserving obstacle generation ensuring 100% solvable maps.",
                    "Full UTF-8 text input editing (Ctrl+A/C/V/X, selection) and first-launch ingame name prompt."
                }
            }
        };
    }
    return {
        {
            "2.0.0",
            "2026-12-26",
            "Phiên bản 2.0.0 - Pause game, Delay đếm ngược, Khôi phục phiên & Chống trùng phím/mã phòng",
            {
                "Chống trùng phím điều khiển realtime với tam giác đỏ cảnh báo ở Cài đặt, Điều khiển và nút Bắt đầu.",
                "Thêm nút & phím tắt Pause game (mặc định P) cho cả 1P và 2P (có thời gian chờ đối phương xác nhận 10-180s).",
                "Thêm thời gian Delay đếm ngược trước khi vào game, sau Pause và sau khi khôi phục (Không set, 3s, 5s, 10s, 15s).",
                "Thêm tab Hệ thống khôi phục phiên 1P khi thoát đột ngột và cơ chế chờ kết nối lại 2P (60-600s).",
                "Hiển thị thông tin sảnh chờ 2P theo hàng dọc căn trái có cuộn Y, roomUid chống trùng mã 6 số trên LAN và hỗ trợ số quốc tế Unicode."
            }
        },
        {
            "1.3.0",
            "2026-12-25",
            "Phiên bản 1.3.0 - Sửa lỗi Check cập nhật đa HĐH & CI/CD Test",
            {
                "Sửa lỗi parsing JSON khi GitHub Releases API trả về body/name = null (gây lỗi trên cả Windows, macOS và Linux).",
                "Thêm fallback kiểm tra qua redirect /releases/latest và git tags nếu GitHub API bị rate-limit.",
                "Tự động bật dialog Cập nhật ngay khi phát hiện phiên bản mới ở bất kỳ màn hình menu nào lúc vào game.",
                "Bổ sung job test tự động trên GitHub Actions CI/CD (unit tests, P2P 2 tiến trình, Playwright E2E, kiểm tra .deb)."
            }
        },
        {
            "1.2.0",
            "2026-12-25",
            "Phiên bản 1.2.0 - Sửa P2P đa nền tảng & Tối giản tiêu đề",
            {
                "Chủ phòng chủ động phát beacon multicast 239.255.77.88 + broadcast và UDP hole punching xuyên Windows Public Wi-Fi, macOS và Linux.",
                "Lọc bỏ 169.254.x.x APIPA, ưu tiên IP Wi-Fi/LAN thật lên đầu thay vì card ảo WSL/VMware.",
                "Tăng timeout tìm phòng LAN lên 10s, thêm NSLocalNetworkUsageDescription trên macOS và rule Firewall trong bộ cài đặt Windows.",
                "Rút gọn tiêu đề cửa sổ thành Snake Arena và bỏ nhãn hệ điều hành ở thẻ sảnh chờ 2 người."
            }
        },
        {
            "1.1.0",
            "2026-12-25",
            "Phiên bản 1.1.0 - Lịch sử phiên bản, Kiểm tra cập nhật & Tối ưu HUD",
            {
                "Thêm dialog Thông tin phiên bản (cuộn danh sách chi tiết các bản cập nhật) hỗ trợ đa ngôn ngữ.",
                "Thêm kiểm tra cập nhật song song khi vào game và nút Check cập nhật từ GitHub Releases.",
                "Tách hoàn toàn khung Điểm, Thời gian và Ping ra ngoài bản đồ chơi ở cả chế độ 1 người và 2 người.",
                "Bỏ dòng thông báo tự động lưu thừa ở màn hình Cài đặt.",
                "Cập nhật README chi tiết hướng dẫn cài đặt & build cho Windows, macOS và Linux."
            }
        },
        {
            "1.0.0",
            "2026-12-25",
            "Phiên bản 1.0.0 - Phát hành đa nền tảng đầu tiên",
            {
                "Hoàn thiện gameplay Rắn săn mồi 2D mượt mà với C++17 + SFML 3.1.0, hỗ trợ 30/60 FPS và âm thanh.",
                "Chế độ 1 người chơi (Có/Không thời gian, Mồi thường/đặc biệt, Top 5 BXH, không lưu điểm 0).",
                "Chế độ 2 người chơi LAN/WiFi P2P không máy chủ (mã 6 số, check trùng tên UTF-8, ping > 600ms, Quan sát đối phương).",
                "Thuật toán tạo vật cản bảo toàn chu trình Hamilton đảm bảo luôn thắng được mọi bản đồ.",
                "Hỗ trợ Ctrl+A/C/V/X, bôi đen nhập liệu UTF-8 và hỏi tên ingame ngay lần đầu vào game."
            }
        }
    };
}

std::string pickLocalizedString(const nlohmann::json& obj, const std::string& lang, const std::string& fallback = "") {
    if (!obj.is_object()) return fallback;
    if (obj.contains(lang) && obj[lang].is_string()) return obj[lang].get<std::string>();
    if (obj.contains("en") && obj["en"].is_string()) return obj["en"].get<std::string>();
    if (obj.contains("vi") && obj["vi"].is_string()) return obj["vi"].get<std::string>();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (it.value().is_string()) return it.value().get<std::string>();
    }
    return fallback;
}

std::vector<std::string> pickLocalizedList(const nlohmann::json& obj, const std::string& lang) {
    std::vector<std::string> out;
    if (!obj.is_object()) return out;
    const nlohmann::json* arr = nullptr;
    if (obj.contains(lang) && obj[lang].is_array()) arr = &obj[lang];
    else if (obj.contains("en") && obj["en"].is_array()) arr = &obj["en"];
    else if (obj.contains("vi") && obj["vi"].is_array()) arr = &obj["vi"];
    if (!arr) return out;
    for (const auto& item : *arr) {
        if (item.is_string()) out.push_back(item.get<std::string>());
    }
    return out;
}

bool parseHttpHostPortPath(const std::string& url,
                           bool& outHttps,
                           std::string& outHost,
                           int& outPort,
                           std::string& outPath) {
    outHttps = false;
    std::string rest = url;
    if (rest.rfind("https://", 0) == 0) {
        outHttps = true;
        rest = rest.substr(8);
        outPort = 443;
    } else if (rest.rfind("http://", 0) == 0) {
        outHttps = false;
        rest = rest.substr(7);
        outPort = 80;
    } else {
        return false;
    }

    size_t slash = rest.find('/');
    std::string hostPort = (slash == std::string::npos) ? rest : rest.substr(0, slash);
    outPath = (slash == std::string::npos) ? "/" : rest.substr(slash);

    size_t colon = hostPort.rfind(':');
    if (colon != std::string::npos) {
        outHost = hostPort.substr(0, colon);
        try {
            outPort = std::stoi(hostPort.substr(colon + 1));
        } catch (...) {
            return false;
        }
    } else {
        outHost = hostPort;
    }
    return !outHost.empty();
}

std::string fetchHttpPlain(const std::string& host, int port, const std::string& path) {
    httplib::Client cli(host, port);
    cli.set_connection_timeout(3, 0);
    cli.set_read_timeout(4, 0);
    httplib::Headers hdrs = {
        {"User-Agent", std::string("SnakeArena/") + kAppVersion},
        {"Accept", "application/vnd.github+json"}
    };
    auto res = cli.Get(path, hdrs);
    if (res && res->status >= 200 && res->status < 300) {
        return res->body;
    }
    return "";
}

#ifdef _WIN32
std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring w(needed, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), needed);
    return w;
}

std::string fetchHttpsWinHttp(const std::string& host, int port, const std::string& path) {
    std::string body;
    HINTERNET hSession = WinHttpOpen(L"SnakeArena/1.1",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return body;

    DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof(tls));
    WinHttpSetTimeouts(hSession, 3000, 3000, 5000, 5000);

    std::wstring wHost = toWide(host);
    std::wstring wPath = toWide(path);
    HINTERNET hConnect = WinHttpConnect(hSession, wHost.c_str(), static_cast<INTERNET_PORT>(port), 0);
    if (hConnect) {
        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", wPath.c_str(),
                                                nullptr, WINHTTP_NO_REFERER,
                                                WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                WINHTTP_FLAG_SECURE);
        if (hRequest) {
            LPCWSTR headers = L"Accept: application/vnd.github+json\r\n";
            BOOL ok = WinHttpSendRequest(hRequest, headers, static_cast<DWORD>(-1),
                                         WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
            if (ok && WinHttpReceiveResponse(hRequest, nullptr)) {
                DWORD status = 0;
                DWORD sz = sizeof(status);
                WinHttpQueryHeaders(hRequest,
                                    WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
                if (status >= 200 && status < 300) {
                    DWORD avail = 0;
                    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                        std::string chunk(avail, '\0');
                        DWORD read = 0;
                        if (WinHttpReadData(hRequest, chunk.data(), avail, &read) && read > 0) {
                            body.append(chunk.data(), read);
                        } else {
                            break;
                        }
                    }
                }
            }
            WinHttpCloseHandle(hRequest);
        }
        WinHttpCloseHandle(hConnect);
    }
    WinHttpCloseHandle(hSession);
    return body;
}

std::string fetchHttpsWinHttpRedirectLocation(const std::string& host, int port, const std::string& path) {
    std::string location;
    HINTERNET hSession = WinHttpOpen(L"SnakeArena/1.3",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return location;

    DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof(tls));
    WinHttpSetTimeouts(hSession, 3000, 3000, 5000, 5000);

    std::wstring wHost = toWide(host);
    std::wstring wPath = toWide(path);
    HINTERNET hConnect = WinHttpConnect(hSession, wHost.c_str(), static_cast<INTERNET_PORT>(port), 0);
    if (hConnect) {
        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", wPath.c_str(),
                                                nullptr, WINHTTP_NO_REFERER,
                                                WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                WINHTTP_FLAG_SECURE);
        if (hRequest) {
            DWORD disableRedir = WINHTTP_DISABLE_REDIRECTS;
            WinHttpSetOption(hRequest, WINHTTP_OPTION_DISABLE_FEATURE, &disableRedir, sizeof(disableRedir));
            BOOL ok = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                         WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
            if (ok && WinHttpReceiveResponse(hRequest, nullptr)) {
                DWORD bufSize = 0;
                WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                    nullptr, &bufSize, WINHTTP_NO_HEADER_INDEX);
                if (GetLastError() == ERROR_INSUFFICIENT_BUFFER && bufSize > 0) {
                    std::wstring wLoc(bufSize / sizeof(wchar_t), L'\0');
                    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                            wLoc.data(), &bufSize, WINHTTP_NO_HEADER_INDEX)) {
                        int utf8Len = WideCharToMultiByte(CP_UTF8, 0, wLoc.c_str(), -1, nullptr, 0, nullptr, nullptr);
                        if (utf8Len > 1) {
                            location.assign(utf8Len - 1, '\0');
                            WideCharToMultiByte(CP_UTF8, 0, wLoc.c_str(), -1, location.data(), utf8Len, nullptr, nullptr);
                        }
                    }
                }
            }
            WinHttpCloseHandle(hRequest);
        }
        WinHttpCloseHandle(hConnect);
    }
    WinHttpCloseHandle(hSession);
    return location;
}
#else
std::string runShellCapture(const std::string& cmd) {
    std::string out;
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) return out;
    char buf[1024];
    while (fgets(buf, sizeof(buf), pipe) != nullptr) {
        out += buf;
    }
    pclose(pipe);
    return out;
}
#endif

} // namespace

Semver parseSemver(const std::string& raw) {
    Semver sv;
    size_t i = 0;
    while (i < raw.size() && !std::isdigit(static_cast<unsigned char>(raw[i]))) {
        if (raw[i] == 'v' || raw[i] == 'V' || std::isspace(static_cast<unsigned char>(raw[i]))) {
            ++i;
            continue;
        }
        return sv;
    }
    if (i >= raw.size()) return sv;

    int parts[3] = {0, 0, 0};
    int partIdx = 0;
    while (i < raw.size() && partIdx < 3) {
        if (!std::isdigit(static_cast<unsigned char>(raw[i]))) return Semver{};
        int val = 0;
        while (i < raw.size() && std::isdigit(static_cast<unsigned char>(raw[i]))) {
            val = val * 10 + (raw[i] - '0');
            ++i;
        }
        parts[partIdx++] = val;
        if (i < raw.size() && raw[i] == '.') {
            ++i;
        } else {
            break;
        }
    }
    if (partIdx < 2) return sv;
    sv.major = parts[0];
    sv.minor = parts[1];
    sv.patch = parts[2];
    sv.valid = true;
    return sv;
}

int compareSemver(const Semver& a, const Semver& b) {
    if (a.major != b.major) return (a.major < b.major) ? -1 : 1;
    if (a.minor != b.minor) return (a.minor < b.minor) ? -1 : 1;
    if (a.patch != b.patch) return (a.patch < b.patch) ? -1 : 1;
    return 0;
}

std::vector<VersionEntry> loadVersionHistory(const std::string& assetsDir, const std::string& lang) {
    std::string path = assetsDir + "/versions.json";
    std::ifstream in(path);
    if (!in.is_open()) {
        return builtinVersionHistory(lang);
    }
    try {
        nlohmann::json root;
        in >> root;
        if (!root.contains("versions") || !root["versions"].is_array()) {
            return builtinVersionHistory(lang);
        }
        std::vector<VersionEntry> list;
        for (const auto& item : root["versions"]) {
            if (!item.is_object()) continue;
            VersionEntry entry;
            entry.version = item.value("version", "");
            entry.date = item.value("date", "");
            if (item.contains("titles")) {
                entry.title = pickLocalizedString(item["titles"], lang, entry.version);
            } else {
                entry.title = item.value("title", entry.version);
            }
            if (item.contains("notes")) {
                entry.notes = pickLocalizedList(item["notes"], lang);
            }
            if (!entry.version.empty()) {
                list.push_back(std::move(entry));
            }
        }
        return list.empty() ? builtinVersionHistory(lang) : list;
    } catch (...) {
        return builtinVersionHistory(lang);
    }
}

static std::string safeJsonStr(const nlohmann::json& j, const char* key, const std::string& def = "") {
    auto it = j.find(key);
    if (it != j.end() && it->is_string()) {
        return it->get<std::string>();
    }
    return def;
}

UpdateCheckResult parseGitHubReleaseJson(const std::string& jsonStr,
                                         const std::string& currentVersion) {
    UpdateCheckResult res;
    res.checked = true;
    res.releaseUrl = kGithubReleasesUrl;
    if (jsonStr.empty()) {
        res.fetchError = true;
        return res;
    }
    try {
        auto j = nlohmann::json::parse(jsonStr);
        std::string tag = safeJsonStr(j, "tag_name");
        if (tag.empty()) {
            res.fetchError = true;
            return res;
        }
        Semver remoteSv = parseSemver(tag);
        Semver curSv = parseSemver(currentVersion);
        if (!remoteSv.valid || !curSv.valid) {
            res.fetchError = true;
            return res;
        }
        res.latestVersion = (tag[0] == 'v' || tag[0] == 'V') ? tag : ("v" + tag);
        res.releaseName = safeJsonStr(j, "name", res.latestVersion);
        if (res.releaseName.empty()) res.releaseName = res.latestVersion;
        res.releaseNotes = safeJsonStr(j, "body", "");
        res.releaseUrl = safeJsonStr(j, "html_url", std::string(kGithubReleasesUrl));
        if (res.releaseUrl.empty()) res.releaseUrl = kGithubReleasesUrl;
        res.updateAvailable = (compareSemver(remoteSv, curSv) > 0);
        return res;
    } catch (...) {
        res.fetchError = true;
        return res;
    }
}

UpdateCheckResult parseReleaseRedirectUrl(const std::string& redirectUrl,
                                          const std::string& currentVersion) {
    UpdateCheckResult res;
    res.checked = true;
    res.releaseUrl = kGithubReleasesUrl;
    if (redirectUrl.empty()) {
        res.fetchError = true;
        return res;
    }
    size_t pos = redirectUrl.find("/releases/tag/");
    if (pos == std::string::npos) {
        res.fetchError = true;
        return res;
    }
    std::string tag = redirectUrl.substr(pos + 14);
    while (!tag.empty() && (tag.back() == '\r' || tag.back() == '\n' || tag.back() == '/' || tag.back() == ' ')) {
        tag.pop_back();
    }
    Semver remoteSv = parseSemver(tag);
    Semver curSv = parseSemver(currentVersion);
    if (!remoteSv.valid || !curSv.valid) {
        res.fetchError = true;
        return res;
    }
    res.latestVersion = (tag[0] == 'v' || tag[0] == 'V') ? tag : ("v" + tag);
    res.releaseName = "Snake Arena " + res.latestVersion;
    res.releaseUrl = redirectUrl;
    res.updateAvailable = (compareSemver(remoteSv, curSv) > 0);
    return res;
}

UpdateCheckResult parseGitLsRemoteTags(const std::string& lsRemoteOut,
                                       const std::string& currentVersion) {
    UpdateCheckResult res;
    res.checked = true;
    res.releaseUrl = kGithubReleasesUrl;
    Semver curSv = parseSemver(currentVersion);
    if (lsRemoteOut.empty() || !curSv.valid) {
        res.fetchError = true;
        return res;
    }

    Semver bestSv;
    std::string bestTag;
    std::istringstream iss(lsRemoteOut);
    std::string line;
    while (std::getline(iss, line)) {
        size_t pos = line.find("refs/tags/");
        if (pos == std::string::npos) continue;
        std::string tag = line.substr(pos + 10);
        while (!tag.empty() && (tag.back() == '\r' || tag.back() == '\n' || tag.back() == ' ')) {
            tag.pop_back();
        }
        Semver sv = parseSemver(tag);
        if (sv.valid && (!bestSv.valid || compareSemver(sv, bestSv) > 0)) {
            bestSv = sv;
            bestTag = (tag[0] == 'v' || tag[0] == 'V') ? tag : ("v" + tag);
        }
    }

    if (!bestSv.valid) {
        res.fetchError = true;
        return res;
    }
    res.latestVersion = bestTag;
    res.releaseName = "Snake Arena " + bestTag;
    res.updateAvailable = (compareSemver(bestSv, curSv) > 0);
    return res;
}

UpdateChecker::~UpdateChecker() {
    joinWorker();
}

void UpdateChecker::joinWorker() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

void UpdateChecker::startCheckAsync(const std::string& overrideUrl,
                                    const std::string& currentVersion) {
    if (inFlight_.load()) return;
    joinWorker();

    std::string targetUrl = overrideUrl;
    if (targetUrl.empty()) {
        if (const char* envUrl = std::getenv("SNAKE_UPDATE_URL")) {
            targetUrl = envUrl;
        }
    }
    if (targetUrl.empty()) {
        targetUrl = kGithubLatestApiUrl;
    }

    {
        std::lock_guard<std::mutex> lk(mtx_);
        result_.checking = true;
        result_.fetchError = false;
    }

    inFlight_.store(true);
    std::string curVer = currentVersion;
    worker_ = std::thread([this, targetUrl, curVer]() {
        UpdateCheckResult next;
        bool isHttps = false;
        std::string host;
        int port = 0;
        std::string path;

        if (parseHttpHostPortPath(targetUrl, isHttps, host, port, path)) {
            if (!isHttps) {
                std::string body = fetchHttpPlain(host, port, path);
                next = parseGitHubReleaseJson(body, curVer);
            } else {
#ifdef _WIN32
                std::string body = fetchHttpsWinHttp(host, port, path);
                next = parseGitHubReleaseJson(body, curVer);
                if (next.fetchError) {
                    std::string redir = fetchHttpsWinHttpRedirectLocation(
                        "github.com", 443, "/lkienkle11/SnakeGameCpp/releases/latest");
                    next = parseReleaseRedirectUrl(redir, curVer);
                }
#else
                std::string cmd = "curl -fsSL --max-time 5 -H \"Accept: application/vnd.github+json\" "
                                  "-H \"User-Agent: SnakeArena\" \"" + targetUrl + "\" 2>/dev/null";
                std::string body = runShellCapture(cmd);
                next = parseGitHubReleaseJson(body, curVer);
                if (next.fetchError) {
                    std::string effUrl = runShellCapture(
                        std::string("curl -fsSL -o /dev/null -w \"%{url_effective}\" --max-time 5 \"") +
                        kGithubReleasesUrl + "\" 2>/dev/null");
                    next = parseReleaseRedirectUrl(effUrl, curVer);
                }
                if (next.fetchError) {
                    std::string tags = runShellCapture(
                        std::string("git ls-remote --tags --refs \"") + kGithubRepoUrl + ".git\" 2>/dev/null");
                    next = parseGitLsRemoteTags(tags, curVer);
                }
#endif
            }
        } else {
            next.checked = true;
            next.fetchError = true;
        }

        next.checking = false;
        next.checked = true;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            result_ = next;
        }
        inFlight_.store(false);
    });
}

UpdateCheckResult UpdateChecker::snapshot() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return result_;
}

} // namespace snake
