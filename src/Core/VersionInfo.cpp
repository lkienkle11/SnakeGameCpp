#include "Core/VersionInfo.hpp"

#include <httplib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 0x00000800
#endif
#else
#include <cstdio>
#include <fcntl.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace snake {

namespace {

namespace fs = std::filesystem;

std::string stripLeadingV(const std::string& v) {
    if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) return v.substr(1);
    return v;
}

std::string shellSingleQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out.push_back(c);
    }
    out.push_back('\'');
    return out;
}

std::vector<VersionEntry> builtinVersionHistory(const std::string& lang) {
    bool isEn = (lang == "en");
    if (isEn) {
        return {
            {
                "2.4.0",
                "2026-12-26",
                "Version 2.4.0 - CI/CD Pipeline Speedup & Cached Build Reuse",
                {
                    "Cached prebuilt static SFML 3.1.0 + codecs across Windows, Linux, and macOS (actions/cache) plus ccache on Linux.",
                    "Eliminated duplicate Stage 2 CD C++ compilation by reusing verified Stage 1 CI binaries directly into packaging.",
                    "Added PR concurrency cancellation and SNAKE_PREBUILT_SFML_DIR / SNAKE_PREBUILT_BIN_DIR support."
                }
            },
            {
                "2.3.0",
                "2026-12-26",
                "Version 2.3.0 - Windows/Linux Auto-Updater Fix & Single-Instance Guard",
                {
                    "Fixed Windows & Linux auto-updater: replaced .bat/timeout bug with PowerShell UTF-8 BOM updater, old-exe cleanup, Setup elevation fallback, and Linux setsid/dpkg relaunch.",
                    "Added strict cross-OS single-instance lock (immune to executable/app rename) on Windows, macOS, and Linux.",
                    "Repeated launches un-minimize, unhide, and bring the existing primary window straight to front."
                }
            },
            {
                "2.2.0",
                "2026-12-26",
                "Version 2.2.0 - Mobile & Tablet Responsive UI + Header Overlap Fix",
                {
                    "Added full Mobile (<600px), Tablet (600-959px), and Desktop responsive layouts across Menu, Settings, 2P Lobby, Modals, and Gameplay HUD.",
                    "Fixed long Version History titles colliding with release dates via bold-width wrapping.",
                    "Added adaptive logo scaling, narrow stacked action rows, and collision-free mobile gameplay HUD."
                }
            },
            {
                "2.1.0",
                "2026-12-26",
                "Version 2.1.0 - In-App Auto-Updater, Data Migration & 2P Version Guard",
                {
                    "Update Now downloads, installs, replaces the old app, and relaunches in-app instead of opening GitHub in a browser.",
                    "Preserves all existing user data (setting.json, scores_1p.json, online_history.json, session_1p.json) and runs automatic schema migration.",
                    "Added strict 2P version matching on LAN: players on different app versions are blocked with a clear update prompt.",
                    "Cleaned markdown formatting in the Update Available modal preview."
                }
            },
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
            "2.4.0",
            "2026-12-26",
            "Phiên bản 2.4.0 - Tối ưu tốc độ CI/CD & Tái sử dụng Build",
            {
                "Cache thư viện SFML 3.1.0 tĩnh đã build sẵn trên Windows, Linux và macOS (kèm ccache trên Linux), bỏ qua compile lại từ đầu.",
                "Tái sử dụng trực tiếp binary đã pass Stage 1 CI sang Stage 2 CD đóng gói (.exe/.zip, .deb, .dmg/.pkg), không biên dịch lại 2 lần.",
                "Bổ sung tự động hủy job PR cũ khi push mới và hỗ trợ SNAKE_PREBUILT_SFML_DIR / SNAKE_PREBUILT_BIN_DIR."
            }
        },
        {
            "2.3.0",
            "2026-12-26",
            "Phiên bản 2.3.0 - Sửa Auto-Updater Windows/Linux & Chống mở trùng app",
            {
                "Sửa lỗi Auto-Updater trên Windows & Linux: chờ đúng tiến trình cũ thoát, xóa/thay thế bản cũ an toàn và tự khởi động lại bản mới.",
                "Chống mở trùng app trên Windows, macOS & Linux bất kể đổi tên file/ứng dụng.",
                "Spam mở lần 2+ sẽ tự bỏ ẩn/bỏ thu nhỏ và đưa cửa sổ instance đầu tiên lên trên cùng."
            }
        },
        {
            "2.2.0",
            "2026-12-26",
            "Phiên bản 2.2.0 - Giao diện Responsive đa thiết bị & Sửa chồng chữ Lịch sử",
            {
                "Nâng cấp responsive cho Mobile (<600px), Tablet (600-959px) và Desktop trên mọi màn hình Menu, Cài đặt, Sảnh chờ 2P, Modal và Gameplay HUD.",
                "Sửa lỗi tiêu đề phiên bản dài bị ghi đè lên ngày tháng ở danh sách bản cập nhật.",
                "Tự động thu phóng logo, chia hàng nút gọn trên màn hình nhỏ và chống đè chữ HUD khi chơi."
            }
        },
        {
            "2.1.0",
            "2026-12-26",
            "Phiên bản 2.1.0 - Tự động tải & cài đặt cập nhật, Migrate Data & Chặn lệch version 2P",
            {
                "Bấm Cập nhật ngay sẽ tự tải gói mới, cài đặt/thay thế bản cũ và khởi động lại trực tiếp trong app (không mở trình duyệt GitHub).",
                "Giữ nguyên toàn bộ dữ liệu cũ (setting.json, scores_1p.json, online_history.json, session_1p.json) và tự động migrate schema khi nâng cấp.",
                "Chế độ 2P kiểm tra phiên bản app giữa chủ phòng và người chơi: khác version sẽ không vào được phòng và nhắc cập nhật.",
                "Làm sạch định dạng Markdown trong hộp thoại thông báo cập nhật mới."
            }
        },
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

std::string toUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string s(needed, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), needed, nullptr, nullptr);
    return s;
}

fs::path utf8ToFsPath(const std::string& utf8) {
    return fs::path(toWide(utf8));
}

std::string fsPathToUtf8(const fs::path& p) {
    return toUtf8(p.wstring());
}

std::string fetchHttpsWinHttp(const std::string& host, int port, const std::string& path) {
    std::string body;
    HINTERNET hSession = WinHttpOpen(L"SnakeArena/2.1",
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
    HINTERNET hSession = WinHttpOpen(L"SnakeArena/2.1",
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

bool downloadHttpsWinHttpToFile(const std::string& url,
                                const std::string& destPath,
                                uint64_t expectedBytes,
                                const std::function<void(uint64_t, uint64_t)>& onProgress,
                                std::string* outError) {
    bool isHttps = false;
    std::string host, path;
    int port = 443;
    if (!parseHttpHostPortPath(url, isHttps, host, port, path) || !isHttps) {
        if (outError) *outError = "Invalid HTTPS URL";
        return false;
    }

    HINTERNET hSession = WinHttpOpen(L"SnakeArena/2.1",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        if (outError) *outError = "WinHttpOpen failed";
        return false;
    }

    DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof(tls));
    WinHttpSetTimeouts(hSession, 5000, 5000, 30000, 60000);

    bool success = false;
    HINTERNET hConnect = WinHttpConnect(hSession, toWide(host).c_str(), static_cast<INTERNET_PORT>(port), 0);
    if (hConnect) {
        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", toWide(path).c_str(),
                                                nullptr, WINHTTP_NO_REFERER,
                                                WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                WINHTTP_FLAG_SECURE);
        if (hRequest) {
            DWORD redirPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
            WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirPolicy, sizeof(redirPolicy));
            if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(hRequest, nullptr)) {
                DWORD status = 0;
                DWORD sz = sizeof(status);
                WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
                if (status >= 200 && status < 300) {
                    uint64_t total = expectedBytes;
                    DWORD clBuf = 0, clSz = sizeof(clBuf);
                    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                            WINHTTP_HEADER_NAME_BY_INDEX, &clBuf, &clSz, WINHTTP_NO_HEADER_INDEX) &&
                        clBuf > 0) {
                        total = clBuf;
                    }
                    std::ofstream out(utf8ToFsPath(destPath), std::ios::binary);
                    if (out.is_open()) {
                        uint64_t downloaded = 0;
                        DWORD avail = 0;
                        bool writeOk = true;
                        while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                            std::vector<char> buf(avail);
                            DWORD read = 0;
                            if (WinHttpReadData(hRequest, buf.data(), avail, &read) && read > 0) {
                                out.write(buf.data(), static_cast<std::streamsize>(read));
                                if (!out.good()) { writeOk = false; break; }
                                downloaded += read;
                                if (onProgress) onProgress(downloaded, total);
                            } else {
                                break;
                            }
                        }
                        out.close();
                        success = writeOk && downloaded > 0;
                    }
                } else if (outError) {
                    *outError = "HTTP " + std::to_string(status);
                }
            }
            WinHttpCloseHandle(hRequest);
        }
        WinHttpCloseHandle(hConnect);
    }
    WinHttpCloseHandle(hSession);
    if (!success && outError && outError->empty()) {
        *outError = "Failed to download update package";
    }
    return success;
}
#else
fs::path utf8ToFsPath(const std::string& utf8) {
    return fs::path(utf8);
}

std::string fsPathToUtf8(const fs::path& p) {
    return p.string();
}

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

bool spawnDetachedShScript(const std::string& scriptPath) {
    ::chmod(scriptPath.c_str(), 0755);
    pid_t pid = ::fork();
    if (pid < 0) return false;
    if (pid == 0) {
        ::setsid();
        pid_t grand = ::fork();
        if (grand > 0) {
            ::_exit(0);
        }
        int devNull = ::open("/dev/null", O_RDWR);
        if (devNull >= 0) {
            ::dup2(devNull, STDIN_FILENO);
            ::dup2(devNull, STDOUT_FILENO);
            ::dup2(devNull, STDERR_FILENO);
            if (devNull > 2) ::close(devNull);
        }
        ::execl("/bin/sh", "sh", scriptPath.c_str(), static_cast<char*>(nullptr));
        ::_exit(127);
    }
    int st = 0;
    (void)::waitpid(pid, &st, 0);
    return true;
}
#endif

static std::string psSingleQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "''";
        else out.push_back(c);
    }
    out.push_back('\'');
    return out;
}

bool launchPlatformInstallerAndRelaunch(const std::string& packagePath,
                                        const std::string& assetName,
                                        const std::string& currentExePath,
                                        std::string* outError) {
#ifdef _WIN32
    std::string resolvedExe = currentExePath.empty() ? resolveCurrentExecutablePath() : currentExePath;
    fs::path exeP = resolvedExe.empty() ? (fs::current_path() / "SnakeGame.exe") : utf8ToFsPath(resolvedExe);
    if (!exeP.has_parent_path()) {
        std::string fallback = resolveCurrentExecutablePath();
        if (!fallback.empty()) exeP = utf8ToFsPath(fallback);
    }
    std::string exeUtf8 = fsPathToUtf8(exeP);
    fs::path exeDir = exeP.parent_path();
    bool isSetup = !(assetName.size() >= 4 && assetName.substr(assetName.size() - 4) == ".zip") &&
                   (assetName.find("setup") != std::string::npos || fs::exists(exeDir / L"unins000.exe"));

    std::string stageDirUtf8 = fsPathToUtf8(utf8ToFsPath(packagePath).parent_path());
    std::string ps1Path = (utf8ToFsPath(stageDirUtf8) / L"apply_snake_update.ps1").string();
    std::string ps1Utf8 = fsPathToUtf8(utf8ToFsPath(stageDirUtf8) / L"apply_snake_update.ps1");
    (void)ps1Path;

    std::string psScript = buildWindowsUpdaterPowerShellScript(
        static_cast<uint32_t>(GetCurrentProcessId()),
        packagePath,
        assetName,
        exeUtf8,
        isSetup);

    {
        std::ofstream ps1(utf8ToFsPath(ps1Utf8), std::ios::binary);
        if (!ps1.is_open()) {
            if (outError) *outError = "Failed to create Windows PowerShell updater script";
            return false;
        }
        // Write UTF-8 BOM so PowerShell 5.1 reads non-ASCII / Unicode paths cleanly
        const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
        ps1.write(reinterpret_cast<const char*>(bom), 3);
        ps1.write(psScript.data(), static_cast<std::streamsize>(psScript.size()));
    }

    std::wstring cmdW = toWide(
        "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + ps1Utf8 + "\"");
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmdW.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        if (outError) *outError = "Failed to start Windows PowerShell updater";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;

#elif defined(__APPLE__)
    (void)assetName;
    std::string stageDir = fs::path(packagePath).parent_path().string();
    std::string mountPoint = stageDir + "/mnt";
    std::error_code ec;
    fs::create_directories(mountPoint, ec);

    std::string attachCmd = "hdiutil attach -nobrowse -readonly -mountpoint " +
                            shellSingleQuote(mountPoint) + " " + shellSingleQuote(packagePath) + " >/dev/null 2>&1";
    if (std::system(attachCmd.c_str()) != 0) {
        if (outError) *outError = "Failed to mount macOS update DMG";
        return false;
    }

    std::string srcApp = mountPoint + "/Snake Arena.app";
    if (!fs::exists(srcApp + "/Contents/MacOS/SnakeArena", ec)) {
        std::system(("hdiutil detach " + shellSingleQuote(mountPoint) + " -force >/dev/null 2>&1").c_str());
        if (outError) *outError = "Updated Snake Arena.app missing inside DMG";
        return false;
    }

    std::string resolvedExe = currentExePath.empty() ? resolveCurrentExecutablePath() : currentExePath;
    std::string targetApp = "/Applications/Snake Arena.app";
    if (!resolvedExe.empty()) {
        size_t pos = resolvedExe.find(".app/Contents/");
        if (pos != std::string::npos) {
            targetApp = resolvedExe.substr(0, pos + 4);
        }
    }

    std::string scriptPath = stageDir + "/apply_snake_update.sh";
    long pid = static_cast<long>(getpid());
    {
        std::ofstream sh(scriptPath);
        if (!sh.is_open()) {
            std::system(("hdiutil detach " + shellSingleQuote(mountPoint) + " -force >/dev/null 2>&1").c_str());
            if (outError) *outError = "Failed to create macOS updater script";
            return false;
        }
        sh << "#!/bin/sh\n";
        sh << "PID=" << pid << "\n";
        sh << "TRIES=0\n";
        sh << "while kill -0 \"$PID\" 2>/dev/null && [ $TRIES -lt 75 ]; do\n";
        sh << "  sleep 0.2\n";
        sh << "  TRIES=$((TRIES + 1))\n";
        sh << "done\n";
        sh << "sleep 0.3\n";
        sh << "SRC=" << shellSingleQuote(srcApp) << "\n";
        sh << "DST=" << shellSingleQuote(targetApp) << "\n";
        sh << "BAK=" << shellSingleQuote(targetApp + ".old") << "\n";
        sh << "MNT=" << shellSingleQuote(mountPoint) << "\n";
        sh << "STAGE=" << shellSingleQuote(stageDir) << "\n";
        sh << "rm -rf \"$BAK\"\n";
        sh << "if [ -e \"$DST\" ]; then mv \"$DST\" \"$BAK\"; fi\n";
        sh << "if ditto \"$SRC\" \"$DST\"; then\n";
        sh << "  rm -rf \"$BAK\"\n";
        sh << "  xattr -cr \"$DST\" 2>/dev/null || true\n";
        sh << "else\n";
        sh << "  rm -rf \"$DST\"\n";
        sh << "  if [ -e \"$BAK\" ]; then mv \"$BAK\" \"$DST\"; fi\n";
        sh << "fi\n";
        sh << "hdiutil detach \"$MNT\" -force >/dev/null 2>&1 || true\n";
        sh << "rm -rf \"$STAGE\"\n";
        sh << "open -n \"$DST\" >/dev/null 2>&1 &\n";
    }
    if (!spawnDetachedShScript(scriptPath)) {
        if (outError) *outError = "Failed to launch macOS updater script";
        return false;
    }
    return true;

#else
    (void)assetName;
    std::string stageDir = fs::path(packagePath).parent_path().string();
    ::chmod(stageDir.c_str(), 0755);
    ::chmod(packagePath.c_str(), 0644);
    std::string resolvedExe = currentExePath.empty() ? resolveCurrentExecutablePath() : currentExePath;
    std::string scriptPath = stageDir + "/apply_snake_update.sh";
    long pid = static_cast<long>(getpid());
    std::string scriptBody = buildLinuxUpdaterShellScript(pid, packagePath, stageDir, resolvedExe);
    {
        std::ofstream sh(scriptPath);
        if (!sh.is_open()) {
            if (outError) *outError = "Failed to create Linux updater script";
            return false;
        }
        sh << scriptBody;
    }
    if (!spawnDetachedShScript(scriptPath)) {
        if (outError) *outError = "Failed to launch Linux updater script";
        return false;
    }
    return true;
#endif
}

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

std::vector<ReleaseAsset> synthesizeReleaseAssets(const std::string& tag) {
    if (tag.empty()) return {};
    std::string t = (tag[0] == 'v' || tag[0] == 'V') ? tag : ("v" + tag);
    std::string v = stripLeadingV(t);
    std::string base = std::string(kGithubRepoUrl) + "/releases/download/" + t + "/";
    return {
        {"SnakeArena-" + v + "-win64-setup.exe", base + "SnakeArena-" + v + "-win64-setup.exe", 0},
        {"SnakeArena-" + v + "-win64-portable.zip", base + "SnakeArena-" + v + "-win64-portable.zip", 0},
        {"SnakeArena-" + v + "-macos-x86_64.dmg", base + "SnakeArena-" + v + "-macos-x86_64.dmg", 0},
        {"SnakeArena-" + v + "-linux-amd64.deb", base + "SnakeArena-" + v + "-linux-amd64.deb", 0},
    };
}

ReleaseAsset selectPlatformUpdateAsset(const std::vector<ReleaseAsset>& assets,
                                       const std::string& latestVersion,
                                       bool preferWindowsPortable) {
    const std::vector<ReleaseAsset> pool =
        assets.empty() ? synthesizeReleaseAssets(latestVersion) : assets;

    auto findByTokens = [&](const std::vector<const char*>& mustContain) -> std::optional<ReleaseAsset> {
        for (const auto& a : pool) {
            bool ok = true;
            for (const char* tok : mustContain) {
                if (a.name.find(tok) == std::string::npos) { ok = false; break; }
            }
            if (ok && !a.downloadUrl.empty()) return a;
        }
        return std::nullopt;
    };

#if defined(_WIN32)
    if (preferWindowsPortable) {
        if (auto r = findByTokens({"win64-portable.zip"})) return *r;
    }
    if (auto r = findByTokens({"win64-setup.exe"})) return *r;
    if (auto r = findByTokens({"win64-portable.zip"})) return *r;
#elif defined(__APPLE__)
    (void)preferWindowsPortable;
    if (auto r = findByTokens({"macos", ".dmg"})) return *r;
#else
    (void)preferWindowsPortable;
#if defined(__aarch64__) || defined(_M_ARM64)
    if (auto r = findByTokens({"linux-arm64", ".deb"})) return *r;
#else
    if (auto r = findByTokens({"linux-amd64", ".deb"})) return *r;
#endif
    if (auto r = findByTokens({"linux", ".deb"})) return *r;
#endif
    return ReleaseAsset{};
}

std::string cleanReleaseNotesForUi(const std::string& raw) {
    if (raw.empty()) return "";
    std::istringstream iss(raw);
    std::string line;
    std::vector<std::string> cleaned;
    while (std::getline(iss, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        size_t pos = 0;
        while (pos < line.size() && (line[pos] == ' ' || line[pos] == '#')) ++pos;
        std::string s = line.substr(pos);
        if (s.rfind("- ", 0) == 0 || s.rfind("* ", 0) == 0) {
            s = "• " + s.substr(2);
        }
        std::string noMd;
        noMd.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '*' && i + 1 < s.size() && s[i + 1] == '*') {
                ++i;
                continue;
            }
            if (s[i] == '`') continue;
            noMd.push_back(s[i]);
        }
        if (!noMd.empty()) cleaned.push_back(noMd);
    }
    std::string out;
    for (size_t i = 0; i < cleaned.size(); ++i) {
        if (i > 0) out += "  ";
        out += cleaned[i];
    }
    return out;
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

        if (j.contains("assets") && j["assets"].is_array()) {
            for (const auto& a : j["assets"]) {
                if (!a.is_object()) continue;
                ReleaseAsset ra;
                ra.name = safeJsonStr(a, "name");
                ra.downloadUrl = safeJsonStr(a, "browser_download_url");
                if (a.contains("size") && a["size"].is_number_unsigned()) {
                    ra.sizeBytes = a["size"].get<uint64_t>();
                }
                if (!ra.name.empty() && !ra.downloadUrl.empty()) {
                    res.assets.push_back(std::move(ra));
                }
            }
        }
        if (res.assets.empty()) {
            res.assets = synthesizeReleaseAssets(res.latestVersion);
        }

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
    res.assets = synthesizeReleaseAssets(res.latestVersion);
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
    res.assets = synthesizeReleaseAssets(bestTag);
    res.updateAvailable = (compareSemver(bestSv, curSv) > 0);
    return res;
}

bool downloadUrlToFile(const std::string& url,
                       const std::string& destPath,
                       uint64_t expectedBytes,
                       const std::function<void(uint64_t, uint64_t)>& onProgress,
                       std::string* outError) {
    bool isHttps = false;
    std::string host, path;
    int port = 80;
    if (!parseHttpHostPortPath(url, isHttps, host, port, path)) {
        if (outError) *outError = "Invalid download URL";
        return false;
    }

    std::error_code ec;
    fs::create_directories(utf8ToFsPath(destPath).parent_path(), ec);

    if (!isHttps) {
        httplib::Client cli(host, port);
        cli.set_follow_location(true);
        cli.set_connection_timeout(5, 0);
        cli.set_read_timeout(60, 0);

        std::ofstream out(utf8ToFsPath(destPath), std::ios::binary);
        if (!out.is_open()) {
            if (outError) *outError = "Cannot open destination file";
            return false;
        }
        uint64_t downloaded = 0;
        uint64_t total = expectedBytes;
        auto res = cli.Get(
            path,
            [&](const httplib::Response& resp) {
                if (resp.has_header("Content-Length")) {
                    try {
                        uint64_t cl = std::stoull(resp.get_header_value("Content-Length"));
                        if (cl > 0) total = cl;
                    } catch (...) {
                    }
                }
                return resp.status >= 200 && resp.status < 300;
            },
            [&](const char* data, size_t len) {
                out.write(data, static_cast<std::streamsize>(len));
                if (!out.good()) return false;
                downloaded += len;
                if (onProgress) onProgress(downloaded, total);
                return true;
            });
        out.close();
        if (!res || res->status < 200 || res->status >= 300 || downloaded == 0) {
            if (outError) {
                *outError = res ? ("HTTP " + std::to_string(res->status)) : "HTTP download failed";
            }
            return false;
        }
        return true;
    }

#ifdef _WIN32
    if (downloadHttpsWinHttpToFile(url, destPath, expectedBytes, onProgress, outError)) {
        return true;
    }
    // Fallback to curl.exe (built-in on Win10/11) if WinHTTP fails proxy/TLS/CDN redirect
    {
        std::string cmd = "curl.exe -fsSL --connect-timeout 10 --max-time 240 -o \"" + destPath + "\" \"" + url + "\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        std::wstring cmdW = toWide(cmd);
        if (CreateProcessW(nullptr, cmdW.data(), nullptr, nullptr, FALSE,
                           CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            WaitForSingleObject(pi.hProcess, 240000);
            DWORD exitCode = 1;
            GetExitCodeProcess(pi.hProcess, &exitCode);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            fs::path dp = utf8ToFsPath(destPath);
            if (exitCode == 0 && fs::exists(dp, ec) && fs::file_size(dp, ec) > 0) {
                uint64_t finalSz = fs::file_size(dp, ec);
                if (onProgress) onProgress(finalSz, expectedBytes > 0 ? expectedBytes : finalSz);
                if (outError) outError->clear();
                return true;
            }
        }
    }
    return false;
#else
    std::atomic<bool> done{false};
    std::thread progressThread([&]() {
        while (!done.load()) {
            std::error_code fEc;
            if (fs::exists(destPath, fEc)) {
                uint64_t sz = fs::file_size(destPath, fEc);
                if (!fEc && onProgress) onProgress(sz, expectedBytes);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });

    std::string cmd = "curl -fsSL --connect-timeout 8 --max-time 240 -o " +
                      shellSingleQuote(destPath) + " " + shellSingleQuote(url) + " >/dev/null 2>&1";
    int rc = std::system(cmd.c_str());
    done.store(true);
    if (progressThread.joinable()) progressThread.join();

    if (rc != 0 || !fs::exists(destPath, ec) || fs::file_size(destPath, ec) == 0) {
        if (outError) *outError = "curl download failed (code " + std::to_string(rc) + ")";
        return false;
    }
    uint64_t finalSz = fs::file_size(destPath, ec);
    if (onProgress) onProgress(finalSz, expectedBytes > 0 ? expectedBytes : finalSz);
    return true;
#endif
}

std::string resolveCurrentExecutablePath() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 4] = {};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    if (n > 0) {
        std::error_code ec;
        fs::path p(std::wstring(buf, n));
        fs::path canon = fs::weakly_canonical(p, ec);
        return fsPathToUtf8(ec ? p : canon);
    }
    return "";
#elif defined(__APPLE__)
    uint32_t sz = 0;
    _NSGetExecutablePath(nullptr, &sz);
    std::string buf(sz, '\0');
    if (_NSGetExecutablePath(buf.data(), &sz) == 0) {
        std::error_code ec;
        fs::path p(buf.c_str());
        fs::path canon = fs::weakly_canonical(p, ec);
        return (ec ? p : canon).string();
    }
    return "";
#elif defined(__linux__)
    char buf[4096] = {};
    ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        std::error_code ec;
        fs::path p(buf);
        fs::path canon = fs::weakly_canonical(p, ec);
        return (ec ? p : canon).string();
    }
    return "";
#else
    return "";
#endif
}

std::string buildWindowsUpdaterPowerShellScript(uint32_t pid,
                                               const std::string& packagePath,
                                               const std::string& assetName,
                                               const std::string& currentExePath,
                                               bool isSetupInstaller) {
    (void)assetName;
    std::string stageDir;
    std::string appDir;
    std::string oldExeName;
    size_t slPkg = packagePath.find_last_of("\\/");
    stageDir = (slPkg == std::string::npos) ? "." : packagePath.substr(0, slPkg);
    size_t slExe = currentExePath.find_last_of("\\/");
    appDir = (slExe == std::string::npos) ? "." : currentExePath.substr(0, slExe);
    oldExeName = (slExe == std::string::npos) ? currentExePath : currentExePath.substr(slExe + 1);
    if (oldExeName.empty()) oldExeName = "SnakeGame.exe";

    std::ostringstream ps;
    ps << "$ErrorActionPreference = 'Continue'\n";
    ps << "$logFile = Join-Path $env:TEMP 'snake_updater_last.log'\n";
    ps << "function Log([string]$m) { try { Add-Content -LiteralPath $logFile -Value (\"[\" + (Get-Date -Format 's') + \"] \" + $m) -Encoding UTF8 } catch {} }\n";
    ps << "if (Test-Path -LiteralPath $logFile) { Remove-Item -LiteralPath $logFile -Force -ErrorAction SilentlyContinue }\n";
    ps << "$oldPid = " << pid << "\n";
    ps << "$pkgPath = " << psSingleQuote(packagePath) << "\n";
    ps << "$stageDir = " << psSingleQuote(stageDir) << "\n";
    ps << "$appDir = " << psSingleQuote(appDir) << "\n";
    ps << "$oldExePath = " << psSingleQuote(currentExePath) << "\n";
    ps << "$oldExeName = " << psSingleQuote(oldExeName) << "\n";
    ps << "Log \"Updater start pid=$oldPid pkg=$pkgPath appDir=$appDir oldExe=$oldExePath setup=" << (isSetupInstaller ? "1" : "0") << "\"\n";
    ps << "for ($i = 0; $i -lt 120; $i++) {\n";
    ps << "  if (-not (Get-Process -Id $oldPid -ErrorAction SilentlyContinue)) { break }\n";
    ps << "  Start-Sleep -Milliseconds 150\n";
    ps << "}\n";
    ps << "Start-Sleep -Milliseconds 450\n";
    ps << "$relaunchExe = Join-Path $appDir 'SnakeGame.exe'\n";
    ps << "$installed = $false\n";
    if (isSetupInstaller) {
        ps << "$argList = @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/CLOSEAPPLICATIONS','/FORCECLOSEAPPLICATIONS',('/DIR=' + $appDir))\n";
        ps << "try {\n";
        ps << "  $p = Start-Process -FilePath $pkgPath -ArgumentList $argList -Wait -PassThru -ErrorAction Stop\n";
        ps << "  Log \"Setup exit=$($p.ExitCode)\"\n";
        ps << "  if ($p.ExitCode -eq 0) { $installed = $true }\n";
        ps << "} catch { Log \"Setup silent failed: $_\" }\n";
        ps << "if (-not $installed) {\n";
        ps << "  try {\n";
        ps << "    $argElev = @('/SILENT','/SUPPRESSMSGBOXES','/NORESTART','/CLOSEAPPLICATIONS',('/DIR=' + $appDir))\n";
        ps << "    $p2 = Start-Process -FilePath $pkgPath -ArgumentList $argElev -Verb RunAs -Wait -PassThru -ErrorAction Stop\n";
        ps << "    Log \"Setup elevated exit=$($p2.ExitCode)\"\n";
        ps << "    if ($p2.ExitCode -eq 0) { $installed = $true }\n";
        ps << "  } catch { Log \"Setup elevated failed: $_\" }\n";
        ps << "}\n";
    } else {
        ps << "$extractDir = Join-Path $stageDir 'unzipped'\n";
        ps << "if (Test-Path -LiteralPath $extractDir) { Remove-Item -LiteralPath $extractDir -Recurse -Force -ErrorAction SilentlyContinue }\n";
        ps << "try {\n";
        ps << "  Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction Stop\n";
        ps << "  [System.IO.Compression.ZipFile]::ExtractToDirectory($pkgPath, $extractDir)\n";
        ps << "} catch {\n";
        ps << "  Log \"ZipFile fallback to Expand-Archive: $_\"\n";
        ps << "  Expand-Archive -LiteralPath $pkgPath -DestinationPath $extractDir -Force\n";
        ps << "}\n";
        ps << "for ($retry = 0; $retry -lt 8; $retry++) {\n";
        ps << "  try {\n";
        ps << "    Get-ChildItem -LiteralPath $extractDir | ForEach-Object {\n";
        ps << "      Copy-Item -LiteralPath $_.FullName -Destination $appDir -Recurse -Force -ErrorAction Stop\n";
        ps << "    }\n";
        ps << "    $installed = $true\n";
        ps << "    break\n";
        ps << "  } catch {\n";
        ps << "    Log \"Copy retry $retry error: $_\"\n";
        ps << "    Start-Sleep -Milliseconds 350\n";
        ps << "  }\n";
        ps << "}\n";
        ps << "if ($installed -and (Test-Path -LiteralPath $relaunchExe)) {\n";
        ps << "  if ($oldExeName -match '^SnakeArena-.*-win64\\.exe$' -and ($oldExePath -ne $relaunchExe) -and (Test-Path -LiteralPath $oldExePath)) {\n";
        ps << "    Remove-Item -LiteralPath $oldExePath -Force -ErrorAction SilentlyContinue\n";
        ps << "    Log \"Removed old versioned standalone exe: $oldExePath\"\n";
        ps << "  } elseif ($oldExeName -ne 'SnakeGame.exe' -and ($oldExePath -ne $relaunchExe)) {\n";
        ps << "    Copy-Item -LiteralPath $relaunchExe -Destination $oldExePath -Force -ErrorAction SilentlyContinue\n";
        ps << "    $relaunchExe = $oldExePath\n";
        ps << "    Log \"Updated custom-named exe in place: $oldExePath\"\n";
        ps << "  }\n";
        ps << "}\n";
    }
    ps << "if ($installed) {\n";
    ps << "  Remove-Item -LiteralPath $stageDir -Recurse -Force -ErrorAction SilentlyContinue\n";
    ps << "}\n";
    ps << "if (Test-Path -LiteralPath $relaunchExe) {\n";
    ps << "  Log \"Relaunching $relaunchExe\"\n";
    ps << "  Start-Process -FilePath $relaunchExe -WorkingDirectory $appDir\n";
    ps << "} elseif (Test-Path -LiteralPath $oldExePath) {\n";
    ps << "  Log \"Fallback relaunch $oldExePath\"\n";
    ps << "  Start-Process -FilePath $oldExePath -WorkingDirectory $appDir\n";
    ps << "}\n";
    return ps.str();
}

std::string buildLinuxUpdaterShellScript(long pid,
                                         const std::string& packagePath,
                                         const std::string& stageDir,
                                         const std::string& currentExePath) {
    std::ostringstream sh;
    sh << "#!/bin/sh\n";
    sh << "LOG_FILE=\"/tmp/snake_updater_last.log\"\n";
    sh << "PID=" << pid << "\n";
    sh << "TRIES=0\n";
    sh << "while kill -0 \"$PID\" 2>/dev/null && [ $TRIES -lt 75 ]; do\n";
    sh << "  sleep 0.2\n";
    sh << "  TRIES=$((TRIES + 1))\n";
    sh << "done\n";
    sh << "sleep 0.3\n";
    sh << "DEB=" << shellSingleQuote(packagePath) << "\n";
    sh << "STAGE=" << shellSingleQuote(stageDir) << "\n";
    sh << "FALLBACK_EXE=" << shellSingleQuote(currentExePath) << "\n";
    sh << "chmod 755 \"$STAGE\" 2>/dev/null || true\n";
    sh << "chmod 644 \"$DEB\" 2>/dev/null || true\n";
    sh << "echo \"[snake-updater] pid=$PID deb=$DEB\" > \"$LOG_FILE\"\n";
    sh << "INSTALLED=0\n";
    sh << "if sudo -n true 2>/dev/null; then\n";
    sh << "  if sudo -n dpkg -i \"$DEB\" >>\"$LOG_FILE\" 2>&1 || sudo -n apt-get install -y \"$DEB\" >>\"$LOG_FILE\" 2>&1; then\n";
    sh << "    sudo -n apt-get install -f -y >>\"$LOG_FILE\" 2>&1 || true\n";
    sh << "    INSTALLED=1\n";
    sh << "  fi\n";
    sh << "fi\n";
    sh << "if [ \"$INSTALLED\" -eq 0 ] && command -v pkexec >/dev/null 2>&1 && { [ -n \"${DISPLAY:-}\" ] || [ -n \"${WAYLAND_DISPLAY:-}\" ]; }; then\n";
    sh << "  if pkexec env DISPLAY=\"${DISPLAY:-}\" XAUTHORITY=\"${XAUTHORITY:-}\" WAYLAND_DISPLAY=\"${WAYLAND_DISPLAY:-}\" "
          "sh -c 'dpkg -i \"$1\" || apt-get install -y \"$1\"; apt-get install -f -y' _ \"$DEB\" >>\"$LOG_FILE\" 2>&1; then\n";
    sh << "    INSTALLED=1\n";
    sh << "  fi\n";
    sh << "fi\n";
    sh << "if [ \"$INSTALLED\" -eq 0 ] && [ -n \"${DISPLAY:-}\" ]; then\n";
    sh << "  for TERM_APP in x-terminal-emulator gnome-terminal konsole xfce4-terminal xterm; do\n";
    sh << "    if command -v \"$TERM_APP\" >/dev/null 2>&1; then\n";
    sh << "      \"$TERM_APP\" -e sh -c \"sudo dpkg -i '$DEB' || sudo apt-get install -y '$DEB'; sudo apt-get install -f -y\" >>\"$LOG_FILE\" 2>&1 && INSTALLED=1\n";
    sh << "      break\n";
    sh << "    fi\n";
    sh << "  done\n";
    sh << "fi\n";
    sh << "echo \"[snake-updater] installed=$INSTALLED\" >> \"$LOG_FILE\"\n";
    sh << "if [ \"$INSTALLED\" -eq 1 ]; then rm -rf \"$STAGE\"; fi\n";
    sh << "if command -v snake-arena >/dev/null 2>&1; then\n";
    sh << "  setsid snake-arena >/dev/null 2>&1 </dev/null &\n";
    sh << "elif [ -n \"$FALLBACK_EXE\" ] && [ -x \"$FALLBACK_EXE\" ]; then\n";
    sh << "  setsid \"$FALLBACK_EXE\" >/dev/null 2>&1 </dev/null &\n";
    sh << "fi\n";
    return sh.str();
}

UpdateChecker::~UpdateChecker() {
    joinWorker();
    joinInstallWorker();
}

void UpdateChecker::joinWorker() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

void UpdateChecker::joinInstallWorker() {
    if (installWorker_.joinable()) {
        installWorker_.join();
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

void UpdateChecker::startDownloadAndInstallAsync(const UpdateCheckResult& releaseInfo,
                                                 const std::string& currentExePath,
                                                 bool downloadOnlyForTest) {
    if (installInFlight_.load()) return;
    joinInstallWorker();

    std::string effectiveExePath = currentExePath.empty() ? resolveCurrentExecutablePath() : currentExePath;
    bool preferPortableWin = false;
#ifdef _WIN32
    if (!effectiveExePath.empty()) {
        fs::path exeP = utf8ToFsPath(effectiveExePath);
        if (!exeP.has_parent_path()) {
            std::string absExe = resolveCurrentExecutablePath();
            if (!absExe.empty()) {
                effectiveExePath = absExe;
                exeP = utf8ToFsPath(absExe);
            }
        }
        std::error_code ec;
        fs::path exeDir = exeP.parent_path();
        if (!fs::exists(exeDir / L"unins000.exe", ec)) {
            preferPortableWin = true;
        }
    }
#endif

    ReleaseAsset asset = selectPlatformUpdateAsset(
        releaseInfo.assets, releaseInfo.latestVersion, preferPortableWin);

    if (asset.downloadUrl.empty()) {
        std::lock_guard<std::mutex> lk(installMtx_);
        installStatus_ = UpdateInstallStatus{};
        installStatus_.phase = UpdateInstallPhase::Failed;
        installStatus_.errorMessage = "No matching installer package found for this OS";
        return;
    }

    {
        std::lock_guard<std::mutex> lk(installMtx_);
        installStatus_ = UpdateInstallStatus{};
        installStatus_.phase = UpdateInstallPhase::Downloading;
        installStatus_.assetName = asset.name;
        installStatus_.totalBytes = asset.sizeBytes;
    }

    installInFlight_.store(true);
    installWorker_ = std::thread([this, asset, effectiveExePath, downloadOnlyForTest]() {
        std::error_code ec;
        auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        fs::path stageDir = fs::temp_directory_path(ec) / ("snake_update_" + std::to_string(stamp));
        fs::create_directories(stageDir, ec);
        fs::path pkgPath = stageDir / asset.name;
        std::string pkgPathUtf8 = fsPathToUtf8(pkgPath);

        std::string err;
        bool ok = downloadUrlToFile(
            asset.downloadUrl,
            pkgPathUtf8,
            asset.sizeBytes,
            [this](uint64_t dl, uint64_t tot) {
                std::lock_guard<std::mutex> lk(installMtx_);
                installStatus_.downloadedBytes = dl;
                if (tot > 0) {
                    installStatus_.totalBytes = tot;
                    installStatus_.progress = std::clamp(
                        static_cast<float>(dl) / static_cast<float>(tot), 0.0f, 1.0f);
                }
            },
            &err);

        if (!ok) {
            std::lock_guard<std::mutex> lk(installMtx_);
            installStatus_.phase = UpdateInstallPhase::Failed;
            installStatus_.errorMessage = err.empty() ? "Download failed" : err;
            installInFlight_.store(false);
            return;
        }

        {
            std::lock_guard<std::mutex> lk(installMtx_);
            installStatus_.phase = UpdateInstallPhase::Installing;
            installStatus_.progress = 1.0f;
            installStatus_.downloadedPath = pkgPathUtf8;
        }

        if (downloadOnlyForTest) {
            std::lock_guard<std::mutex> lk(installMtx_);
            installStatus_.phase = UpdateInstallPhase::ReadyToRestart;
            installInFlight_.store(false);
            return;
        }

        std::string installErr;
        if (!launchPlatformInstallerAndRelaunch(pkgPathUtf8, asset.name, effectiveExePath, &installErr)) {
            std::lock_guard<std::mutex> lk(installMtx_);
            installStatus_.phase = UpdateInstallPhase::Failed;
            installStatus_.errorMessage = installErr.empty() ? "Install launch failed" : installErr;
            installInFlight_.store(false);
            return;
        }

        {
            std::lock_guard<std::mutex> lk(installMtx_);
            installStatus_.phase = UpdateInstallPhase::ReadyToRestart;
        }
        installInFlight_.store(false);
    });
}

UpdateInstallStatus UpdateChecker::installSnapshot() const {
    std::lock_guard<std::mutex> lk(installMtx_);
    return installStatus_;
}

void UpdateChecker::resetInstallStatus() {
    if (installInFlight_.load()) return;
    std::lock_guard<std::mutex> lk(installMtx_);
    installStatus_ = UpdateInstallStatus{};
}

} // namespace snake
