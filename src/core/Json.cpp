#include "core/Json.h"

#include <cmath>
#include <cstdio>

namespace orclink {

namespace {

void appendU(std::string& o, unsigned v)
{
    char b[8];
    std::snprintf(b, sizeof b, "\\u%04X", v & 0xFFFFu);
    o += b;
}

// Decodes one UTF-8 sequence at s[i]; a broken one yields U+FFFD and one byte.
unsigned nextCodePoint(const std::string& s, std::size_t& i)
{
    const auto c = static_cast<unsigned char>(s[i]);
    auto cont = [&](std::size_t k) {
        return k < s.size() && (static_cast<unsigned char>(s[k]) & 0xC0u) == 0x80u;
    };
    if (c < 0x80) { ++i; return c; }
    if ((c & 0xE0u) == 0xC0u && cont(i + 1)) {
        const unsigned cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3Fu);
        i += 2;
        return cp >= 0x80 ? cp : 0xFFFDu;
    }
    if ((c & 0xF0u) == 0xE0u && cont(i + 1) && cont(i + 2)) {
        const unsigned cp = ((c & 0x0Fu) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 6)
                          | (static_cast<unsigned char>(s[i + 2]) & 0x3Fu);
        i += 3;
        return (cp >= 0x800 && (cp < 0xD800 || cp > 0xDFFF)) ? cp : 0xFFFDu;
    }
    if ((c & 0xF8u) == 0xF0u && cont(i + 1) && cont(i + 2) && cont(i + 3)) {
        const unsigned cp = ((c & 0x07u) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 12)
                          | ((static_cast<unsigned char>(s[i + 2]) & 0x3Fu) << 6)
                          | (static_cast<unsigned char>(s[i + 3]) & 0x3Fu);
        i += 4;
        return (cp >= 0x10000 && cp <= 0x10FFFF) ? cp : 0xFFFDu;
    }
    ++i;
    return 0xFFFDu;
}

} // namespace

std::string jsonString(const std::string& utf8)
{
    std::string o = "\"";
    for (std::size_t i = 0; i < utf8.size();) {
        const unsigned cp = nextCodePoint(utf8, i);
        switch (cp) {
            case '"':  o += "\\\""; continue;
            case '\\': o += "\\\\"; continue;
            case '\n': o += "\\n";  continue;
            case '\r': o += "\\r";  continue;
            case '\t': o += "\\t";  continue;
            default: break;
        }
        if (cp < 0x20 || cp == 0x7F) appendU(o, cp);
        else if (cp < 0x80) o += static_cast<char>(cp);
        else if (cp < 0x10000) appendU(o, cp);
        else {
            const unsigned v = cp - 0x10000;
            appendU(o, 0xD800u + (v >> 10));
            appendU(o, 0xDC00u + (v & 0x3FFu));
        }
    }
    return o + "\"";
}

void Line::key_(const char* key)
{
    if (!first_) body_ += ",";
    first_ = false;
    body_ += jsonString(key) + ":";
}

Line& Line::str(const char* key, const std::string& utf8)
{
    key_(key);
    body_ += jsonString(utf8);
    return *this;
}

Line& Line::num(const char* key, double v)
{
    key_(key);
    if (!std::isfinite(v)) v = 0.0;
    char b[32];
    std::snprintf(b, sizeof b, "%.6g", v);
    body_ += b;
    return *this;
}

Line& Line::integer(const char* key, long long v)
{
    key_(key);
    body_ += std::to_string(v);
    return *this;
}

Line& Line::flag(const char* key, bool v)
{
    key_(key);
    body_ += v ? "true" : "false";
    return *this;
}

Line& Line::raw(const char* key, const std::string& json)
{
    key_(key);
    body_ += json;
    return *this;
}

std::string rgbHex(std::uint32_t argb)
{
    char b[8];
    std::snprintf(b, sizeof b, "%06X", static_cast<unsigned>(argb & 0xFFFFFFu));
    return b;
}

} // namespace orclink
