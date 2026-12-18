// ORC Link's project state (v2) and the parameter pool's slots.
#include "Check.h"
#include "core/Pool.h"
#include "core/State.h"

#include <juce_core/juce_core.h>

using namespace orclink;
using namespace orclink::test;

int main()
{
    // ── state ──────────────────────────────────────────────────────────────
    check(state::parse(nullptr).version == 0, "no XML: not ours");
    {
        juce::XmlElement other("SOMETHING");
        check(state::parse(&other).version == 0, "another tag: not ours");
    }
    {
        // What stage 1 wrote (Processor.cpp, 17.12.2026).
        juce::XmlElement v1("ORCLINK");
        v1.setAttribute("v", 1);
        const auto p = state::parse(&v1);
        check(p.version == 1 && !p.bypass && p.hosted == nullptr, "stage-1 state: an empty ORC Link");
    }
    {
        const auto x = state::make(true, nullptr);
        const auto p = state::parse(x.get());
        check(p.version == 2 && p.bypass && p.hosted == nullptr, "empty with bypass on: round trip");
    }

    juce::XmlElement desc("PLUGIN");
    desc.setAttribute("name", "Pro-Q 3");
    desc.setAttribute("format", "VST3");
    desc.setAttribute("file", "/Library/Audio/Plug-Ins/VST3/FabFilter Pro-Q 3.vst3");
    desc.setAttribute("uniqueId", "1a2b3c4d");
    juce::MemoryBlock blob;
    for (int i = 0; i < 1000; ++i) blob.append(&i, 1);   // every byte value, more than once

    const auto h = state::hosted(desc, blob, juce::String::fromUTF8("Pro-Q 3 \xC3\xA4"), "FabFilter", 64);
    const auto whole = state::make(false, h.get());
    const juce::String text = whole->toString();
    const auto back = juce::parseXML(text);
    const auto p = state::parse(back.get());
    check(p.version == 2 && !p.bypass && p.hosted != nullptr, "hosted: round trip through text");
    if (p.hosted) {
        check(state::descriptionOf(*p.hosted) != nullptr
                  && state::descriptionOf(*p.hosted)->isEquivalentTo(&desc, false),
              "hosted: description unchanged");
        check(state::pluginStateOf(*p.hosted) == blob, "hosted: the plug-in's state byte for byte");
        same(state::nameOf(*p.hosted).toStdString(), "Pro-Q 3 \xC3\xA4", "hosted: name");
        same(state::makerOf(*p.hosted).toStdString(), "FabFilter", "hosted: maker");
        check(state::latencyOf(*p.hosted) == 64, "hosted: latency");

        // A missing plug-in: HOSTED goes back out as it came in.
        const auto again = state::make(false, p.hosted.get());
        check(again->getChildByName("HOSTED")->isEquivalentTo(h.get(), false), "missing: HOSTED kept unchanged");
        same(again->toString().toStdString(), text.toStdString(), "missing: the whole state byte for byte");
    }
    {
        juce::XmlElement noDesc("ORCLINK");
        noDesc.setAttribute("v", 2);
        noDesc.createNewChildElement("HOSTED");
        check(state::parse(&noDesc).hosted == nullptr, "HOSTED without a description: ignored");
    }

    // ── pool ───────────────────────────────────────────────────────────────
    same(poolId(0), "p001", "pool id of slot 0");
    same(poolId(41), "p042", "pool id of slot 41");
    same(poolId(511), "p512", "pool id of the last slot");
    {
        const PoolMap m = PoolMap::make(5, 2, 8);
        check(m.paramOfSlot.size() == 8 && m.slotOfParam.size() == 5, "pool: sizes");
        check(m.paramOfSlot[0] == 0 && m.paramOfSlot[1] == 1 && m.paramOfSlot[2] == 3 && m.paramOfSlot[3] == 4
                  && m.paramOfSlot[4] == -1,
              "pool: the bypass left out, the rest in order");
        check(m.slotOfParam[2] == -1 && m.slotOfParam[3] == 2, "pool: bypass has no slot");
    }
    {
        const PoolMap m = PoolMap::make(600, -1);
        check(m.paramOfSlot[511] == 511 && m.slotOfParam[511] == 511 && m.slotOfParam[512] == -1,
              "pool: 600 parameters, the first 512 in it");
    }
    {
        const PoolMap m = PoolMap::make(0, -1);
        check(m.paramOfSlot.size() == kPoolSize && m.paramOfSlot[0] == -1 && m.slotOfParam.empty(),
              "pool: no plug-in, every slot unused");
    }
    return finish();
}
