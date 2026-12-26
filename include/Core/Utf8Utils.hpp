#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace snake {

struct NameValidationResult {
    bool valid = false;
    std::string errorMessage;
    size_t nonSpaceCount = 0;
};

// Decode UTF-8 string into Unicode codepoints (returns false if invalid UTF-8)
bool decodeUtf8(const std::string& utf8, std::vector<char32_t>& outCodepoints);

// Encode Unicode codepoint to UTF-8
std::string encodeUtf8Codepoint(char32_t cp);

// Remove the last UTF-8 codepoint from a string (for Backspace in text input)
void popBackUtf8(std::string& utf8);

// Count UTF-8 codepoints
size_t utf8Length(const std::string& utf8);

// Returns 0..9 if cp is an ASCII or international Unicode decimal digit (Nd), or -1 otherwise
int unicodeDecimalDigit(char32_t cp);

// Converts any Unicode decimal digits in a UTF-8 string into ASCII '0'..'9' (drops non-digits)
std::string normalizeDigitsToAscii(const std::string& utf8);

// Parses an integer from ASCII or international Unicode digits; returns false if empty or non-digits exist
bool parseUnicodeInt(const std::string& utf8, int& outValue);

// Validate ingame player name:
// - Not empty / NULL / only whitespace
// - No leading or trailing whitespace (ASCII or Unicode space)
// - At least 3 non-space characters (Unicode codepoints)
// - Reasonable max length (e.g. <= 32 codepoints)
NameValidationResult validateIngameName(const std::string& name);

// Case-sensitive exact comparison for UTF-8 names
inline bool areNamesEqualCaseSensitive(const std::string& a, const std::string& b) {
    return a == b;
}

} // namespace snake
