#include "core/Protocol.h"
#include "core/Json.h"

#include <juce_core/juce_core.h>

namespace orclink {

const char* partName(Part p) { return p == Part::bc ? "bc" : "cs"; }

std::optional<Part> partFrom(const std::string& s)
{
    if (s == "cs") return Part::cs;
    if (s == "bc") return Part::bc;
    return std::nullopt;
}

std::string helloLine(const Hello& h)
{
    // `daw` is what an ORC without plan 4.1 shows over the strips; `owns` only the
    // channel strip by name: names, faders, transport stay with the DAW's Mackie Control.
    return Line()
        .str("ev", "hello")
        .integer("proto", kProto)
        .str("daw", h.host.empty() ? std::string("DAW") : h.host)
        .str("ver", h.ver)
        .raw("owns", "[\"strip\"]")
        .str("host", h.host)
        .integer("pid", h.pid)
        .str("group", h.group)
        .str("join", "auto")
        .str("client", "orc-link")
        .text();
}

std::string instLine(const InstanceInfo& i)
{
    Line l;
    l.str("ev", "inst").str("part", partName(i.part)).str("id", i.id).str("track", i.track).str("plugin", i.plugin);
    if (i.argb) l.str("rgb", rgbHex(*i.argb));
    if (i.order) l.integer("order", *i.order);
    return l.text();
}

std::string instGoneLine(Part part, const std::string& id)
{
    return Line().str("ev", "inst").str("part", partName(part)).str("id", id).flag("gone", true).text();
}

std::string stripLine(const StripInfo& s)
{
    return Line()
        .str("ev", "strip")
        .str("part", partName(s.part))
        .str("track", s.track)
        .str("plugin", s.plugin)
        .str("rgb", s.argb ? rgbHex(*s.argb) : std::string())
        .integer("n", s.number)
        .flag("bypass", s.bypass)
        .text();
}

std::string stripNoneLine(Part part)
{
    return Line().str("ev", "strip").str("part", partName(part)).flag("none", true).text();
}

std::string pingLine() { return Line().str("ev", "ping").text(); }

namespace {

std::string str(const juce::var& o, const char* key)
{
    const juce::var v = o.getProperty(key, {});
    return v.isString() ? v.toString().toStdString() : std::string();
}

int integer(const juce::var& o, const char* key)
{
    const juce::var v = o.getProperty(key, {});
    return (v.isInt() || v.isInt64() || v.isDouble()) ? static_cast<int>(v) : 0;
}

bool flag(const juce::var& o, const char* key)
{
    const juce::var v = o.getProperty(key, {});
    return v.isBool() ? static_cast<bool>(v) : (v.isInt() || v.isInt64()) ? static_cast<int>(v) != 0 : false;
}

} // namespace

Incoming parseLine(const std::string& line)
{
    Incoming in;
    juce::var root;
    if (juce::JSON::parse(juce::String::fromUTF8(line.data(), static_cast<int>(line.size())), root).failed()
        || !root.isObject() || root.isArray())
        return in;
    in.ev = str(root, "ev");
    in.part = partFrom(str(root, "part"));
    using K = Incoming::Kind;
    if (in.ev == "hello") {
        in.kind = K::Hello;
        in.slot = integer(root, "slot");
    } else if (in.ev == "ssel") {
        in.kind = K::Ssel;
        in.id = str(root, "id");
    } else if (in.ev == "spick") {
        in.kind = K::Spick;
        in.delta = integer(root, "d");
    } else if (in.ev == "sturn") {
        in.kind = K::Sturn;
        in.role = str(root, "role");
        in.delta = integer(root, "n");
        in.fine = flag(root, "fine");
    } else if (in.ev == "spress") {
        in.kind = K::Spress;
        in.role = str(root, "role");
        in.down = flag(root, "down");
    } else if (in.ev == "error") {
        in.kind = K::Error;
        in.msg = str(root, "msg");
    } else if (in.ev == "pong") {
        in.kind = K::Pong;
    } else {
        in.kind = K::Other;
    }
    return in;
}

} // namespace orclink
