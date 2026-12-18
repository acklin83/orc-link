// A plug-in for ORC Link's checks only, never shipped: it crashes the moment a host
// loads its binary. test_scan checks that scanning it takes down only the scanner
// program and puts it on the skip list.
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdlib>

namespace {
struct CrashOnLoad {
    CrashOnLoad()
    {
#if defined(_WIN32)
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);   // no dialog that waits for a click
#endif
        std::abort();
    }
};
const CrashOnLoad crash;
} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return nullptr;
}
