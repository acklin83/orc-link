#pragma once
//
// ORC Link's state in the DAW project (plan stage 2, section 5):
//
//   <ORCLINK v="2" bypass="0">
//     <HOSTED name="Pro-Q 3" maker="FabFilter" latency="0">
//       <PLUGIN .../>            the hosted plug-in's description (JUCE PluginDescription)
//       <STATE>base64</STATE>    its own state
//     </HOSTED>
//   </ORCLINK>
//
// A HOSTED element whose plug-in is missing on this computer is written back as it
// came, so the project keeps it for the computer that has the plug-in. Stage 1
// wrote v="1" with nothing inside: it reads as an empty ORC Link.

#include <juce_core/juce_core.h>

#include <memory>

namespace orclink::state {

inline constexpr int kVersion = 2;

struct Parsed {
    int version = 0;                          // 0: not ORC Link's state
    bool bypass = false;
    std::unique_ptr<juce::XmlElement> hosted; // a copy of HOSTED, or none
};

Parsed parse(const juce::XmlElement* root);

// The whole state; hosted may be null (empty ORC Link).
std::unique_ptr<juce::XmlElement> make(bool bypass, const juce::XmlElement* hosted);

std::unique_ptr<juce::XmlElement> hosted(const juce::XmlElement& pluginDescription,
                                         const juce::MemoryBlock& pluginState,
                                         const juce::String& name, const juce::String& maker, int latency);

// Parts of a HOSTED element.
const juce::XmlElement* descriptionOf(const juce::XmlElement& hosted);
juce::MemoryBlock pluginStateOf(const juce::XmlElement& hosted);
juce::String nameOf(const juce::XmlElement& hosted);
juce::String makerOf(const juce::XmlElement& hosted);
int latencyOf(const juce::XmlElement& hosted);

} // namespace orclink::state
