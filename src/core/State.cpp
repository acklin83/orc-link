#include "core/State.h"

namespace orclink::state {

Parsed parse(const juce::XmlElement* root)
{
    Parsed p;
    if (root == nullptr || !root->hasTagName("ORCLINK")) return p;
    p.version = root->getIntAttribute("v", 0);
    p.bypass = root->getBoolAttribute("bypass", false);
    if (const auto* h = root->getChildByName("HOSTED"); h != nullptr && descriptionOf(*h) != nullptr)
        p.hosted = std::make_unique<juce::XmlElement>(*h);
    return p;
}

std::unique_ptr<juce::XmlElement> make(bool bypass, const juce::XmlElement* hosted)
{
    auto x = std::make_unique<juce::XmlElement>("ORCLINK");
    x->setAttribute("v", kVersion);
    x->setAttribute("bypass", bypass ? 1 : 0);
    if (hosted != nullptr) x->addChildElement(new juce::XmlElement(*hosted));
    return x;
}

std::unique_ptr<juce::XmlElement> hosted(const juce::XmlElement& pluginDescription,
                                         const juce::MemoryBlock& pluginState,
                                         const juce::String& name, const juce::String& maker, int latency)
{
    auto h = std::make_unique<juce::XmlElement>("HOSTED");
    h->setAttribute("name", name);
    h->setAttribute("maker", maker);
    h->setAttribute("latency", latency);
    h->addChildElement(new juce::XmlElement(pluginDescription));
    h->createNewChildElement("STATE")->addTextElement(pluginState.toBase64Encoding());
    return h;
}

const juce::XmlElement* descriptionOf(const juce::XmlElement& hosted)
{
    return hosted.getChildByName("PLUGIN");
}

juce::MemoryBlock pluginStateOf(const juce::XmlElement& hosted)
{
    juce::MemoryBlock m;
    if (const auto* s = hosted.getChildByName("STATE")) m.fromBase64Encoding(s->getAllSubText());
    return m;
}

juce::String nameOf(const juce::XmlElement& hosted) { return hosted.getStringAttribute("name"); }
juce::String makerOf(const juce::XmlElement& hosted) { return hosted.getStringAttribute("maker"); }
int latencyOf(const juce::XmlElement& hosted) { return juce::jmax(0, hosted.getIntAttribute("latency", 0)); }

} // namespace orclink::state
