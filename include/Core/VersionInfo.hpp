#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace snake {

#ifndef SNAKE_APP_VERSION
#define SNAKE_APP_VERSION "2.0.0"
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

struct UpdateCheckResult {
    bool checked = false;
    bool checking = false;
    bool updateAvailable = false;
    bool fetchError = false;
    std::string latestVersion;
    std::string releaseName;
    std::string releaseNotes;
    std::string releaseUrl;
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

private:
    void joinWorker();

    mutable std::mutex mtx_;
    UpdateCheckResult result_;
    std::thread worker_;
    std::atomic<bool> inFlight_{false};
};

} // namespace snake
