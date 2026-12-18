#pragma once
//
// ⇨ THE HUB: one TCP connection to ORC for all ORC Link instances of one plug-in
// binary in one process (plan section 2). One connection per instance would use up
// ORC's three slots after three instances.
//
// A thread of its own connects, says hello, reports the instances (inst), and
// answers ORC's selection (ssel) with the selected instance's strip. It reconnects
// on its own: ORC not running, ORC quitting, the bridge switched off, REAPER with
// Rea-Sixty taking the surfaces. Nothing here is called from the audio thread.
//
// Two ways to have the selection, chosen per connection:
//   OrcList  (plan 4.2) ORC holds the instance list of the whole DAW and sends ssel.
//   Local    an ORC that answers `inst` with "unknown ev" (built before plan 4.2):
//            the hub selects its first instance per part itself and walks its own
//            list on spick (the CHANNEL encoder, the second encoder).

#include "core/Instances.h"
#include "core/Protocol.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <deque>
#include <functional>
#include <mutex>
#include <string>

namespace orclink {

class Hub : private juce::Thread {
public:
    struct Config {
        std::function<int()> port;     // asked before every connect attempt
        std::string host;              // the DAW's name
        std::string version = "0";
        long long pid = 0;
        std::string token;             // instance ids' prefix; random when empty
        int retryMs = 2000;            // ORC not there
        int refusedRetryMs = 5000;     // ORC said no (bridge off, slots taken)
        int connectTimeoutMs = 400;
        int firstConnectDelayMs = 0;   // a host scanning plug-ins drops the instance at once
    };

    enum class State { Connecting, NotRunning, Connected, Refused };
    enum class Mode { OrcList, Local };
    struct Status {
        State state = State::Connecting;
        Mode mode = Mode::OrcList;
        int port = 0;
        int slot = 0;            // 1-3 while connected
        std::string message;     // ORC's last error text
        long long connects = 0;  // successful hellos so far
    };

    explicit Hub(Config cfg);
    ~Hub() override;

    // The instances (message thread). add returns the new instance's id.
    std::string addInstance(Part part);
    void removeInstance(const std::string& id);
    void setTrack(const std::string& id, const std::string& name, std::optional<std::uint32_t> argb);
    void setPlugin(const std::string& id, const std::string& name);   // "" = none loaded
    void setBypass(const std::string& id, bool bypass);

    Status status() const;
    bool isSelected(const std::string& id) const;
    std::vector<Instance> instances() const;

    // ORC's group for this DAW process (plan 4.1).
    static std::string groupFor(const std::string& host, long long pid);

private:
    void run() override;
    bool connect_();
    void drop_(const char* why);
    void handle_(const std::string& line);
    bool writeAll_(const std::string& data);

    // Under mx_: lines for the connection, if it is up.
    void send_(std::string line);
    void sendStrip_(Part p);
    void sendAll_();
    void localSelect_(Part p);

    Config cfg_;
    mutable std::mutex mx_;
    Instances inst_;
    Status st_;
    bool ready_ = false;            // hello answered
    std::deque<std::string> out_;
    std::string refused_;           // ORC's error before it closed
    std::unique_ptr<juce::StreamingSocket> sock_;
    std::string inbuf_;
    juce::uint32 nextTry_ = 0;
};

} // namespace orclink
