#pragma once
//
// The lines ORC Link writes: one JSON object per line, ASCII only.
// ORC writes ASCII and reads UTF-8 or \u escapes (daw-bridge-protocol.md section 1);
// ORC Link writes everything above 0x7F as \uXXXX too, so a line is the same bytes
// whatever the host's locale.

#include <cstdint>
#include <optional>
#include <string>

namespace orclink {

// A UTF-8 string as a JSON string literal, quotes included, ASCII only.
std::string jsonString(const std::string& utf8);

// Builds one object: Line().str("ev", "hello").num("proto", 1).text()
class Line {
public:
    Line& str(const char* key, const std::string& utf8);
    Line& num(const char* key, double v);
    Line& integer(const char* key, long long v);
    Line& flag(const char* key, bool v);
    Line& raw(const char* key, const std::string& json);   // already JSON (an array, an object)
    std::string text() const { return body_ + "}"; }

private:
    void key_(const char* key);
    std::string body_ = "{";
    bool first_ = true;
};

// "RRGGBB" from 0xAARRGGBB (alpha dropped), as ORC reads colours.
std::string rgbHex(std::uint32_t argb);

} // namespace orclink
