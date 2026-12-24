#include "Core/Utf8Utils.hpp"

namespace snake {

static bool isUnicodeSpace(char32_t cp) {
    if (cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' || cp == '\v' || cp == '\f') return true;
    if (cp == 0x00A0 || cp == 0x1680 || cp == 0x202F || cp == 0x205F || cp == 0x3000) return true;
    if (cp >= 0x2000 && cp <= 0x200A) return true;
    if (cp == 0x2028 || cp == 0x2029) return true;
    return false;
}

bool decodeUtf8(const std::string& utf8, std::vector<char32_t>& outCodepoints) {
    outCodepoints.clear();
    size_t i = 0;
    const size_t n = utf8.size();
    while (i < n) {
        uint8_t b0 = static_cast<uint8_t>(utf8[i]);
        if (b0 < 0x80) {
            outCodepoints.push_back(static_cast<char32_t>(b0));
            ++i;
        } else if ((b0 & 0xE0) == 0xC0) {
            if (i + 1 >= n) return false;
            uint8_t b1 = static_cast<uint8_t>(utf8[i + 1]);
            if ((b1 & 0xC0) != 0x80) return false;
            char32_t cp = ((b0 & 0x1F) << 6) | (b1 & 0x3F);
            if (cp < 0x80) return false;
            outCodepoints.push_back(cp);
            i += 2;
        } else if ((b0 & 0xF0) == 0xE0) {
            if (i + 2 >= n) return false;
            uint8_t b1 = static_cast<uint8_t>(utf8[i + 1]);
            uint8_t b2 = static_cast<uint8_t>(utf8[i + 2]);
            if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) return false;
            char32_t cp = ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
            if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
            outCodepoints.push_back(cp);
            i += 3;
        } else if ((b0 & 0xF8) == 0xF0) {
            if (i + 3 >= n) return false;
            uint8_t b1 = static_cast<uint8_t>(utf8[i + 1]);
            uint8_t b2 = static_cast<uint8_t>(utf8[i + 2]);
            uint8_t b3 = static_cast<uint8_t>(utf8[i + 3]);
            if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || (b3 & 0xC0) != 0x80) return false;
            char32_t cp = ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
            if (cp < 0x10000 || cp > 0x10FFFF) return false;
            outCodepoints.push_back(cp);
            i += 4;
        } else {
            return false;
        }
    }
    return true;
}

std::string encodeUtf8Codepoint(char32_t cp) {
    std::string out;
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    return out;
}

void popBackUtf8(std::string& utf8) {
    if (utf8.empty()) return;
    size_t i = utf8.size() - 1;
    while (i > 0 && (static_cast<uint8_t>(utf8[i]) & 0xC0) == 0x80) {
        --i;
    }
    utf8.erase(i);
}

size_t utf8Length(const std::string& utf8) {
    std::vector<char32_t> cps;
    if (!decodeUtf8(utf8, cps)) return utf8.size();
    return cps.size();
}

NameValidationResult validateIngameName(const std::string& name) {
    NameValidationResult res;
    if (name.empty()) {
        res.errorMessage = "Tên ingame không được để trống";
        return res;
    }
    std::vector<char32_t> cps;
    if (!decodeUtf8(name, cps)) {
        res.errorMessage = "Tên chứa mã UTF-8 không hợp lệ";
        return res;
    }
    if (cps.empty()) {
        res.errorMessage = "Tên ingame không được để trống";
        return res;
    }
    if (isUnicodeSpace(cps.front()) || isUnicodeSpace(cps.back())) {
        res.errorMessage = "Tên không được chứa khoảng trắng ở đầu hoặc cuối";
        return res;
    }
    size_t nonSpace = 0;
    for (char32_t cp : cps) {
        if (cp < 0x20 || cp == 0x7F) {
            res.errorMessage = "Tên không được chứa ký tự điều khiển";
            return res;
        }
        if (!isUnicodeSpace(cp)) {
            ++nonSpace;
        }
    }
    res.nonSpaceCount = nonSpace;
    if (nonSpace == 0) {
        res.errorMessage = "Tên không được chỉ chứa khoảng trắng";
        return res;
    }
    if (nonSpace < 3) {
        res.errorMessage = "Tên phải có ít nhất 3 ký tự (không tính khoảng trắng)";
        return res;
    }
    if (cps.size() > 28) {
        res.errorMessage = "Tên tối đa 28 ký tự";
        return res;
    }
    res.valid = true;
    return res;
}

} // namespace snake
