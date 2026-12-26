#include "Core/Utf8Utils.hpp"
#include "Core/I18n.hpp"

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

int unicodeDecimalDigit(char32_t cp) {
    // Contiguous 0..9 Unicode Nd (decimal digit) blocks
    static constexpr char32_t kZeroBases[] = {
        0x0030, // ASCII 0-9
        0x0660, // Arabic-Indic
        0x06F0, // Extended Arabic-Indic / Persian
        0x07C0, // NKo
        0x0966, // Devanagari
        0x09E6, // Bengali
        0x0A66, // Gurmukhi
        0x0AE6, // Gujarati
        0x0B66, // Oriya
        0x0BE6, // Tamil
        0x0C66, // Telugu
        0x0CE6, // Kannada
        0x0D66, // Malayalam
        0x0DE6, // Sinhala Lith
        0x0E50, // Thai
        0x0ED0, // Lao
        0x0F20, // Tibetan
        0x1040, // Myanmar
        0x1090, // Myanmar Shan
        0x17E0, // Khmer
        0x1810, // Mongolian
        0x1946, // Limbu
        0x19D0, // New Tai Lue
        0x1A80, // Tai Tham Hora
        0x1A90, // Tai Tham Tham
        0x1B50, // Balinese
        0x1BB0, // Sundanese
        0x1C40, // Lepcha
        0x1C50, // Ol Chiki
        0xA620, // Vai
        0xA8D0, // Saurashtra
        0xA900, // Kayah Li
        0xA9D0, // Javanese
        0xA9F0, // Myanmar Tai Laing
        0xAA50, // Cham
        0xABF0, // Meetei Mayek
        0xFF10, // Fullwidth (Japanese/Chinese IME)
        0x104A0, // Osmanya
        0x11066, // Brahmi
        0x110F0, // Sora Sompeng
        0x11136, // Chakma
        0x111D0, // Sharada
        0x112F0, // Khudawadi
        0x11450, // Newa
        0x114D0, // Tirhuta
        0x11650, // Modi
        0x116C0, // Takri
        0x11730, // Ahom
        0x118E0, // Warang Citi
        0x11C50, // Bhaiksuki
        0x11D50, // Masaram Gondi
        0x11DA0, // Gunjala Gondi
        0x16A60, // Mro
        0x16B50, // Pahawh Hmong
        0x1D7CE, // Mathematical Bold
        0x1D7D8, // Mathematical Double-Struck
        0x1D7E2, // Mathematical Sans-Serif
        0x1D7EC, // Mathematical Sans-Serif Bold
        0x1D7F6, // Mathematical Monospace
        0x1E950, // Adlam
    };
    for (char32_t base : kZeroBases) {
        if (cp >= base && cp <= base + 9) {
            return static_cast<int>(cp - base);
        }
    }
    return -1;
}

std::string normalizeDigitsToAscii(const std::string& utf8) {
    std::vector<char32_t> cps;
    if (!decodeUtf8(utf8, cps)) return "";
    std::string out;
    out.reserve(cps.size());
    for (char32_t cp : cps) {
        int d = unicodeDecimalDigit(cp);
        if (d >= 0) {
            out.push_back(static_cast<char>('0' + d));
        }
    }
    return out;
}

bool parseUnicodeInt(const std::string& utf8, int& outValue) {
    std::vector<char32_t> cps;
    if (!decodeUtf8(utf8, cps) || cps.empty()) return false;
    long long val = 0;
    for (char32_t cp : cps) {
        int d = unicodeDecimalDigit(cp);
        if (d < 0) return false;
        val = val * 10 + d;
        if (val > 1000000000LL) return false;
    }
    outValue = static_cast<int>(val);
    return true;
}

NameValidationResult validateIngameName(const std::string& name) {
    NameValidationResult res;
    if (name.empty()) {
        res.errorMessage = tr("err.name.empty");
        return res;
    }
    std::vector<char32_t> cps;
    if (!decodeUtf8(name, cps)) {
        res.errorMessage = tr("err.name.utf8");
        return res;
    }
    if (cps.empty()) {
        res.errorMessage = tr("err.name.empty");
        return res;
    }
    if (isUnicodeSpace(cps.front()) || isUnicodeSpace(cps.back())) {
        res.errorMessage = tr("err.name.trim");
        return res;
    }
    size_t nonSpace = 0;
    for (char32_t cp : cps) {
        if (cp < 0x20 || cp == 0x7F) {
            res.errorMessage = tr("err.name.ctrl");
            return res;
        }
        if (!isUnicodeSpace(cp)) {
            ++nonSpace;
        }
    }
    res.nonSpaceCount = nonSpace;
    if (nonSpace == 0) {
        res.errorMessage = tr("err.name.spaces");
        return res;
    }
    if (nonSpace < 3) {
        res.errorMessage = tr("err.name.minlen");
        return res;
    }
    if (cps.size() > 28) {
        res.errorMessage = tr("err.name.maxlen");
        return res;
    }
    res.valid = true;
    return res;
}

} // namespace snake
