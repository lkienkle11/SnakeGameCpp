#include "Core/Types.hpp"
#include <cstdio>
#include <cctype>

namespace snake {

std::string ColorRGBA::toHex() const {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", r, g, b);
    return std::string(buf);
}

bool ColorRGBA::fromHex(const std::string& hex, ColorRGBA& out) {
    std::string s = hex;
    if (!s.empty() && s[0] == '#') {
        s = s.substr(1);
    }
    if (s.size() != 6 && s.size() != 8) return false;
    for (char c : s) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    }
    auto parseByte = [](const std::string& sub) -> uint8_t {
        return static_cast<uint8_t>(std::stoul(sub, nullptr, 16));
    };
    out.r = parseByte(s.substr(0, 2));
    out.g = parseByte(s.substr(2, 2));
    out.b = parseByte(s.substr(4, 2));
    out.a = (s.size() == 8) ? parseByte(s.substr(6, 2)) : 255;
    return true;
}

} // namespace snake
