#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace snake {

struct LocaleInfo {
    std::string code;
    std::string displayName;
};

class I18n {
public:
    static I18n& instance();

    // Scans assetsDir/locales/*.json for extensible language discovery
    void init(const std::string& assetsDir);

    bool setLanguage(const std::string& code);
    const std::string& currentLanguage() const { return currentLang_; }
    const std::vector<LocaleInfo>& availableLanguages() const { return languages_; }

    // Translates a key; returns fallback or key itself if missing
    std::string tr(const std::string& key) const;

    // Translates and replaces {0}, {1}, ... placeholders
    std::string trFmt(const std::string& key, const std::vector<std::string>& args) const;

private:
    I18n();
    void loadBuiltins();

    std::string assetsDir_;
    std::string currentLang_ = "vi";
    std::vector<LocaleInfo> languages_;
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> tables_;
};

inline std::string tr(const std::string& key) {
    return I18n::instance().tr(key);
}

inline std::string trFmt(const std::string& key, const std::vector<std::string>& args) {
    return I18n::instance().trFmt(key, args);
}

} // namespace snake
