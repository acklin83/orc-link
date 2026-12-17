#include "core/OrcSettings.h"
#include "core/Protocol.h"

#include <juce_core/juce_core.h>

#include <cstdlib>

namespace orclink {

std::string orcFolder()
{
#if defined(_WIN32)
    const juce::String base = juce::SystemStats::getEnvironmentVariable("APPDATA", {});
    return base.isEmpty() ? std::string() : (base + "\\ORC").toStdString();
#elif defined(__APPLE__)
    const char* home = std::getenv("HOME");
    return home && *home ? std::string(home) + "/Library/Application Support/ORC" : std::string();
#else
    const char* x = std::getenv("XDG_CONFIG_HOME");
    if (x && *x == '/') return std::string(x) + "/ORC";
    const char* home = std::getenv("HOME");
    return home && *home ? std::string(home) + "/.config/ORC" : std::string();
#endif
}

int readOrcPort(const std::string& folder)
{
    if (folder.empty()) return kDefaultPort;
    const juce::File f = juce::File(juce::String::fromUTF8(folder.c_str())).getChildFile("rme.json");
    if (!f.existsAsFile()) return kDefaultPort;
    juce::var root;
    if (juce::JSON::parse(f.loadFileAsString(), root).failed() || !root.isObject()) return kDefaultPort;
    const juce::var daw = root.getProperty("daw", {});
    if (!daw.isObject()) return kDefaultPort;
    const juce::var p = daw.getProperty("port", {});
    if (!(p.isInt() || p.isInt64() || p.isDouble())) return kDefaultPort;
    const int port = static_cast<int>(p);
    return (port >= 1 && port <= 65535) ? port : kDefaultPort;
}

int orcPort()
{
    const juce::String env = juce::SystemStats::getEnvironmentVariable("ORCLINK_PORT", {});
    if (env.isNotEmpty() && env.containsOnly("0123456789")) {
        const int p = env.getIntValue();
        if (p >= 1 && p <= 65535) return p;
    }
    return readOrcPort(orcFolder());
}

} // namespace orclink
