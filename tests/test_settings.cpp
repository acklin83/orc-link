// ORC's port from rme.json, as ORC itself reads it (RmeManager.cpp configFromJson).
#include "Check.h"
#include "core/OrcSettings.h"
#include "core/Protocol.h"

#include <juce_core/juce_core.h>

using namespace orclink;
using namespace orclink::test;

namespace {
int portWith(const juce::File& dir, const juce::String& json)
{
    dir.getChildFile("rme.json").replaceWithText(json);
    return readOrcPort(dir.getFullPathName().toStdString());
}
} // namespace

int main()
{
    const juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                               .getChildFile("orclink-test-" + juce::String(juce::Time::currentTimeMillis()));
    dir.createDirectory();

    check(readOrcPort(dir.getFullPathName().toStdString()) == kDefaultPort, "no rme.json: 49910");
    check(readOrcPort("") == kDefaultPort, "no ORC folder: 49910");

    // The shape ORC writes (RmeManager.cpp:209), trimmed.
    check(portWith(dir, "{ \"version\": 1,\n  \"daw\": { \"enabled\": true, \"port\": 50000, \"slots\": [ { \"on\": true, "
                        "\"dialect\": \"mcu\", \"profile\": \"Logic\" } ] },\n  \"surfaces\": { \"uc1\": true } }") == 50000,
          "daw.port 50000");
    check(portWith(dir, "{ \"daw\": { \"enabled\": false, \"port\": 49910 } }") == 49910, "bridge off: the port still read");
    check(portWith(dir, "{ \"daw\": { \"enabled\": true, \"port\": 0 } }") == kDefaultPort, "port 0: 49910");
    check(portWith(dir, "{ \"daw\": { \"enabled\": true, \"port\": 70000 } }") == kDefaultPort, "port 70000: 49910");
    check(portWith(dir, "{ \"daw\": { \"enabled\": true, \"port\": \"x\" } }") == kDefaultPort, "port not a number: 49910");
    check(portWith(dir, "{ \"surfaces\": {} }") == kDefaultPort, "no daw block: 49910");
    check(portWith(dir, "{ broken") == kDefaultPort, "broken JSON: 49910");

    // The override for tests.
    {
        const std::string folder = orcFolder();
        check(!folder.empty() && folder.find("ORC") != std::string::npos, "ORC's folder named: " + folder);
#if defined(_WIN32)
        _putenv_s("ORCLINK_PORT", "49911");
#else
        setenv("ORCLINK_PORT", "49911", 1);
#endif
        check(orcPort() == 49911, "ORCLINK_PORT wins");
#if defined(_WIN32)
        _putenv_s("ORCLINK_PORT", "nope");
#else
        setenv("ORCLINK_PORT", "nope", 1);
#endif
        check(orcPort() == readOrcPort(folder), "ORCLINK_PORT not a port: ORC's file");
    }

    dir.deleteRecursively();
    return finish();
}
