// A hub with instances, as ORC Link runs it inside a DAW, for checking against a
// real ORC or daw_check (daw-bridge-protocol.md section 9):
//
//   hub_probe --port 49911 --secs 6 --cs 2 --bc 1
//
// Prints each change of the hub's status. Exit 0 when ORC answered the hello,
// 1 when it never did.
#include "core/Hub.h"
#include "core/OrcSettings.h"

#include <juce_core/juce_core.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace orclink;

int main(int argc, char** argv)
{
    int port = 0, secs = 6, cs = 2, bc = 1;
    for (int i = 1; i + 1 < argc; i += 2) {
        const int v = std::atoi(argv[i + 1]);
        if (!std::strcmp(argv[i], "--port")) port = v;
        else if (!std::strcmp(argv[i], "--secs")) secs = v;
        else if (!std::strcmp(argv[i], "--cs")) cs = v;
        else if (!std::strcmp(argv[i], "--bc")) bc = v;
    }
    Hub::Config c;
    c.port = [port] { return port > 0 ? port : orcPort(); };
    c.host = "hub_probe";
    c.version = ORCLINK_VERSION;
    c.pid = static_cast<long long>(juce::Time::currentTimeMillis() % 100000);
    c.retryMs = 500;
    Hub hub(c);
    const char* names[] = { "Kick", "Snare", "Vox \xC3\xA4", "Bass", "Gtr" };
    for (int i = 0; i < cs; ++i) hub.setTrack(hub.addInstance(Part::cs), names[i % 5], 0xFF000000u | (0x204060u * static_cast<unsigned>(i + 1)));
    for (int i = 0; i < bc; ++i) hub.setTrack(hub.addInstance(Part::bc), "Bus " + std::to_string(i + 1), std::nullopt);

    std::string last;
    long long connects = 0;
    const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(secs * 1000);
    while (juce::Time::getMillisecondCounter() < end) {
        const Hub::Status s = hub.status();
        const char* state = s.state == Hub::State::Connected ? "connected"
                          : s.state == Hub::State::NotRunning ? "not running"
                          : s.state == Hub::State::Refused ? "refused" : "connecting";
        std::string line = std::string(state) + " port " + std::to_string(s.port) + " slot " + std::to_string(s.slot)
                         + (s.mode == Hub::Mode::Local ? " (local list)" : "")
                         + (s.message.empty() ? "" : " msg: " + s.message);
        for (const Instance& i : hub.instances())
            if (hub.isSelected(i.id)) line += " | " + std::string(partName(i.part)) + " selected " + i.track;
        if (line != last) { std::printf("hub_probe: %s\n", line.c_str()); last = line; }
        connects = s.connects;
        juce::Thread::sleep(50);
    }
    return connects > 0 ? 0 : 1;
}
