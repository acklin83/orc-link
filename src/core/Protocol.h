#pragma once
//
// ORC's DAW bridge protocol, the part ORC Link speaks: hello, the channel strip by
// name (strip, sp, sk, gr; sturn, spress, spick) from daw-bridge-protocol.md
// sections 2, 4 and 5, and the instance list of plan section 4.2 (inst, ssel).
// Lines out are built here; lines in are parsed into Incoming.

#include <cstdint>
#include <optional>
#include <string>

namespace orclink {

inline constexpr int kProto = 1;
inline constexpr int kDefaultPort = 49910;

enum class Part { cs, bc };
const char* partName(Part p);
std::optional<Part> partFrom(const std::string& s);

struct Hello {
    std::string host;     // the DAW, as the plug-in format names it ("Studio Pro")
    std::string ver;      // ORC Link's version
    long long pid = 0;    // the process the hub runs in
    std::string group;    // all hubs of one DAW share it (plan 4.1)
};
std::string helloLine(const Hello& h);

struct InstanceInfo {
    Part part = Part::cs;
    std::string id;                      // unique per ORC connection: "<hub>.<n>"
    std::string track;                   // empty when the host does not say
    std::string plugin;                  // the hosted plug-in's name, empty when none
    std::optional<std::uint32_t> argb;   // the track's colour
    std::optional<int> order;            // the track's place, when the host says
};
std::string instLine(const InstanceInfo& i);
std::string instGoneLine(Part part, const std::string& id);

struct StripInfo {
    Part part = Part::cs;
    std::string track;
    std::string plugin;
    std::optional<std::uint32_t> argb;
    int number = 0;       // on the UC1's segment display; 0 = none
    bool bypass = false;
};
std::string stripLine(const StripInfo& s);
std::string stripNoneLine(Part part);
std::string pingLine();

// A line from ORC.
struct Incoming {
    enum class Kind { Invalid, Hello, Ssel, Spick, Sturn, Spress, Error, Pong, Other };
    Kind kind = Kind::Invalid;
    std::string ev;
    int slot = 0;                    // hello: 1-3
    std::optional<Part> part;        // ssel, spick, sturn, spress
    std::string id;                  // ssel: the instance, "" = none
    int delta = 0;                   // spick: d; sturn: n
    std::string role;                // sturn, spress
    bool fine = false;               // sturn
    bool down = false;               // spress
    std::string msg;                 // error
};
Incoming parseLine(const std::string& line);

} // namespace orclink
