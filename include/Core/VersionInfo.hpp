#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace snake {

#ifndef SNAKE_APP_VERSION
#define SNAKE_APP_VERSION "2.4.0"
#endif

constexpr const char* kAppVersion = SNAKE_APP_VERSION;
constexpr const char* kAppAuthor = "Lê Kiên";
constexpr const char* kGithubProfileUrl = "https://github.com/lkienkle11";
constexpr const char* kGithubRepoUrl = "https://github.com/lkienkle11/SnakeGameCpp";
constexpr const char* kGithubReleasesUrl = "https://github.com/lkienkle11/SnakeGameCpp/releases/latest";
constexpr const char* kGithubLatestApiUrl = "https://api.github.com/repos/lkienkle11/SnakeGameCpp/releases/latest";

struct Semver {
    int major = 0;
    int minor = 0;
    int patch = 0;
    bool valid = false;
};

Semver parseSemver(const std::string& raw);
// Returns -1 if a < b, 0 if equal, +1 if a > b
int compareSemver(const Semver& a, const Semver& b);

struct VersionEntry {
    std::string version;
    std::string date;
    std::string title;
    std::vector<std::string> notes;
};

// Loads localized version entries from `<assetsDir>/versions.json`, falling back to built-in history.
std::vector<VersionEntry> loadVersionHistory(const std::string& assetsDir, const std::string& lang);

struct ReleaseAsset {
    std::string name;
    std::string downloadUrl;
    uint64_t sizeBytes = 0;
};

struct UpdateCheckResult {
    bool checked = false;
    bool checking = false;
    bool updateAvailable = false;
    bool fetchError = false;
    std::string latestVersion;
    std::string releaseName;
    std::string releaseNotes;
    std::string releaseUrl;
    std::vector<ReleaseAsset> assets;
};

enum class UpdateInstallPhase : uint8_t {
    Idle = 0,
    Downloading = 1,
    Installing = 2,
    ReadyToRestart = 3,
    Failed = 4
};

struct UpdateInstallStatus {
    UpdateInstallPhase phase = UpdateInstallPhase::Idle;
    float progress = 0.0f; // 0.0 .. 1.0
    uint64_t downloadedBytes = 0;
    uint64_t totalBytes = 0;
    std::string assetName;
    std::string downloadedPath;
    std::string errorMessage;
};

// Parses a GitHub `/releases/latest` JSON payload against `currentVersion`.
UpdateCheckResult parseGitHubReleaseJson(const std::string& jsonStr,
                                         const std::string& currentVersion = kAppVersion);

// Parses a redirected `/releases/tag/vX.Y.Z` URL when GitHub API JSON is rate-limited.
UpdateCheckResult parseReleaseRedirectUrl(const std::string& redirectUrl,
                                          const std::string& currentVersion = kAppVersion);

// Parses `git ls-remote --tags --refs` output to find highest semver tag against `currentVersion`.
UpdateCheckResult parseGitLsRemoteTags(const std::string& lsRemoteOut,
                                       const std::string& currentVersion = kAppVersion);

// Synthesizes standard release asset URLs when fallback paths do not return JSON assets.
std::vector<ReleaseAsset> synthesizeReleaseAssets(const std::string& tag);

// Picks the best matching installer/package asset for the current OS.
ReleaseAsset selectPlatformUpdateAsset(const std::vector<ReleaseAsset>& assets,
                                       const std::string& latestVersion,
                                       bool preferWindowsPortable = false);

// Strips Markdown headings/bold/code markers for crisp plain-text modal display.
std::string cleanReleaseNotesForUi(const std::string& raw);

// Downloads a release asset URL to `destPath`, invoking optional progress callback.
bool downloadUrlToFile(const std::string& url,
                       const std::string& destPath,
                       uint64_t expectedBytes = 0,
                       const std::function<void(uint64_t, uint64_t)>& onProgress = nullptr,
                       std::string* outError = nullptr);

// Resolves canonical UTF-8 path of the currently running executable on Windows, macOS, and Linux.
std::string resolveCurrentExecutablePath();

// Generates the detached PowerShell script used on Windows to wait for exit, install/replace/clean old version, and relaunch.
std::string buildWindowsUpdaterPowerShellScript(uint32_t pid,
                                               const std::string& packagePath,
                                               const std::string& assetName,
                                               const std::string& currentExePath,
                                               bool isSetupInstaller);

// Generates the detached POSIX shell script used on Linux to install .deb safely and relaunch.
std::string buildLinuxUpdaterShellScript(long pid,
                                         const std::string& packagePath,
                                         const std::string& stageDir,
                                         const std::string& currentExePath);

class UpdateChecker {
public:
    UpdateChecker() = default;
    ~UpdateChecker();

    UpdateChecker(const UpdateChecker&) = delete;
    UpdateChecker& operator=(const UpdateChecker&) = delete;

    // Starts a non-blocking background thread check. Safe to call multiple times.
    void startCheckAsync(const std::string& overrideUrl = "",
                         const std::string& currentVersion = kAppVersion);

    UpdateCheckResult snapshot() const;

    // Downloads and stages/launches the platform update package without opening a browser.
    // When `downloadOnlyForTest` is true, stops after verifying download instead of replacing the process.
    void startDownloadAndInstallAsync(const UpdateCheckResult& releaseInfo,
                                      const std::string& currentExePath = "",
                                      bool downloadOnlyForTest = false);

    UpdateInstallStatus installSnapshot() const;
    void resetInstallStatus();

private:
    void joinWorker();
    void joinInstallWorker();

    mutable std::mutex mtx_;
    UpdateCheckResult result_;
    std::thread worker_;
    std::atomic<bool> inFlight_{false};

    mutable std::mutex installMtx_;
    UpdateInstallStatus installStatus_;
    std::thread installWorker_;
    std::atomic<bool> installInFlight_{false};
};

} // namespace snake
