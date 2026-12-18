// Loads built ORC Link plug-ins through JUCE's own hosting, as a DAW would.
//
// Empty, ORC Link passes audio bit for bit, in stereo and in mono, with no latency.
// With --testfx and --plain it also hosts the test plug-ins (tests/testfx) inside
// ORC Link and checks: the hosted plug-in's latency, its parameters in ORC Link's
// pool, automation through the pool, bypass (the plug-in's own, and ORC Link's fade
// for one without), the project state, a missing plug-in, the sidechain, a
// stereo-only plug-in on a mono track.
//
//   ORCLINK_PORT=9 host_check --testfx <TestFx.vst3> --plain <TestFxPlain.vst3>
//       "build/.../ORC Link.vst3" "build/.../ORC Link.component" [--au]
//
// Set ORCLINK_PORT to a port nothing listens on, so the loaded plug-in does not
// reach a running ORC. Exit 0 when every check passed.
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdio>
#include <functional>

#if JUCE_MAC
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace {

int g_fail = 0;
void check(bool cond, const juce::String& what)
{
    std::printf("%s  %s\n", cond ? "ok  " : "FAIL", what.toRawUTF8());
    if (!cond) ++g_fail;
}

constexpr int kBlock = 512;
constexpr double kRate = 48000.0;
constexpr int kDelay = 64;   // TestFx's latency

bool setLayout(juce::AudioPluginInstance& p, int channels, int sidechain)
{
    const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    auto layout = p.getBusesLayout();
    layout.inputBuses.getReference(0) = set;
    layout.outputBuses.getReference(0) = set;
    if (layout.inputBuses.size() > 1)
        layout.inputBuses.getReference(1) = sidechain == 0   ? juce::AudioChannelSet::disabled()
                                            : sidechain == 1 ? juce::AudioChannelSet::mono()
                                                             : juce::AudioChannelSet::stereo();
    else if (sidechain > 0)
        return false;
    if (p.setBusesLayout(layout)) return true;
    // An AU's sidechain input cannot be switched off through JUCE's AU host (and
    // Logic always has one): leave it on, play() feeds it silence.
    if (sidechain == 0 && layout.inputBuses.size() > 1) {
        layout.inputBuses.getReference(1) = p.getBusesLayout().inputBuses[1];
        return p.setBusesLayout(layout);
    }
    return false;
}

// A run of blocks: random input (and sidechain), the output kept whole.
struct Run {
    std::vector<std::vector<float>> in, sc, out;
};

Run play(juce::AudioPluginInstance& p, int channels, int sidechain, int blocks, std::uint32_t seed,
         const std::function<void(int)>& beforeBlock = {})
{
    Run r;
    r.in.assign(static_cast<size_t>(channels), {});
    r.sc.assign(static_cast<size_t>(sidechain), {});
    r.out.assign(static_cast<size_t>(channels), {});
    juce::Random rnd(static_cast<juce::int64>(seed));
    juce::MidiBuffer midi;
    const int total = juce::jmax(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    for (int b = 0; b < blocks; ++b) {
        if (beforeBlock) beforeBlock(b);
        juce::AudioBuffer<float> buf(total, kBlock);
        buf.clear();
        for (int c = 0; c < channels + sidechain; ++c)
            for (int i = 0; i < kBlock; ++i) buf.setSample(c, i, rnd.nextFloat() * 2.0f - 1.0f);
        for (int c = 0; c < channels; ++c) r.in[static_cast<size_t>(c)].insert(r.in[static_cast<size_t>(c)].end(), buf.getReadPointer(c), buf.getReadPointer(c) + kBlock);
        for (int c = 0; c < sidechain; ++c) r.sc[static_cast<size_t>(c)].insert(r.sc[static_cast<size_t>(c)].end(), buf.getReadPointer(channels + c), buf.getReadPointer(channels + c) + kBlock);
        p.processBlock(buf, midi);
        for (int c = 0; c < channels; ++c) r.out[static_cast<size_t>(c)].insert(r.out[static_cast<size_t>(c)].end(), buf.getReadPointer(c), buf.getReadPointer(c) + kBlock);
    }
    return r;
}

// Does out[i] == f(i) hold for every channel from sample `from` to `to`?
bool matches(const Run& r, int from, int to, const std::function<float(int c, int i)>& want, float tolerance = 1.0e-6f)
{
    for (size_t c = 0; c < r.out.size(); ++c)
        for (int i = from; i < to; ++i)
            if (std::abs(r.out[c][static_cast<size_t>(i)] - want(static_cast<int>(c), i)) > tolerance) {
                std::printf("        ch %d sample %d: got %.7f, want %.7f\n", static_cast<int>(c), i,
                            r.out[c][static_cast<size_t>(i)], want(static_cast<int>(c), i));
                return false;
            }
    return true;
}

float delayed(const std::vector<float>& x, int i) { return i >= kDelay ? x[static_cast<size_t>(i - kDelay)] : 0.0f; }

bool prepare(juce::AudioPluginInstance& p, int channels, int sidechain)
{
    if (!setLayout(p, channels, sidechain)) return false;
    p.setRateAndBufferSizeDetails(kRate, kBlock);
    p.prepareToPlay(kRate, kBlock);
    return true;
}

bool passes(juce::AudioPluginInstance& p, int channels, const juce::String& name)
{
    if (!prepare(p, channels, 0)) { check(false, name + ": layout " + juce::String(channels) + " ch accepted"); return false; }
    const Run r = play(p, channels, 0, 50, 1234);
    p.releaseResources();
    const bool same = matches(r, 0, 50 * kBlock, [&](int c, int i) { return r.in[static_cast<size_t>(c)][static_cast<size_t>(i)]; }, 0.0f);
    check(same, name + ": " + juce::String(channels) + " ch, 50 blocks bit-identical");
    return same;
}

// ORC Link's state naming the plug-in `desc` (the format of src/core/State.h).
juce::MemoryBlock stateFor(const juce::PluginDescription& desc, bool bypass, const juce::String& file = {},
                           const juce::String& uid = {})
{
    juce::XmlElement x("ORCLINK");
    x.setAttribute("v", 2);
    x.setAttribute("bypass", bypass ? 1 : 0);
    auto* h = x.createNewChildElement("HOSTED");
    h->setAttribute("name", desc.name);
    h->setAttribute("maker", desc.manufacturerName);
    h->setAttribute("latency", kDelay);
    auto d = desc.createXml();
    if (file.isNotEmpty()) d->setAttribute("file", file);
    if (uid.isNotEmpty()) d->setAttribute("uniqueId", uid);
    h->addChildElement(d.release());
    h->createNewChildElement("STATE");
    juce::MemoryBlock m;
    juce::AudioProcessor::copyXmlToBinary(x, m);
    return m;
}

// A plug-in's own state travels inside the host's wrapper: VST3
// <VST3PluginState><IComponent>base64</IComponent>, AU a binary property list with
// the key "jucePluginState" (JUCE's host and client code, juce_VST3PluginFormatImpl.h
// appendStateFrom, juce_audio_plugin_client_AU_1.mm SaveState). These two put ORC
// Link's own state in and take it out again, as a DAW's project file would carry it.
// JUCE's AU host learns of latency, parameter names and bypass through AU property
// listeners on the main run loop, which a DAW runs all the time: let it run a moment.
void settle()
{
#if JUCE_MAC
    for (int i = 0; i < 10; ++i) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
#endif
}

// Bypass as the DAW sees it. JUCE's AU host keeps the AU's bypass in a cache it does
// not refresh (juce_AudioUnitPluginFormatImpl.h AUBypassParameter): for an AU, go to
// kAudioUnitProperty_BypassEffect itself, as Logic does.
#if JUCE_MAC
bool isAU(juce::AudioPluginInstance& p) { return p.getAudioUnitClient() != nullptr; }
#endif

bool bypassOf(juce::AudioPluginInstance& p)
{
#if JUCE_MAC
    if (isAU(p)) {
        UInt32 v = 0, size = sizeof(v);
        AudioUnitGetProperty(p.getAudioUnitClient()->getAudioUnitHandle(), kAudioUnitProperty_BypassEffect,
                             kAudioUnitScope_Global, 0, &v, &size);
        return v != 0;
    }
#endif
    return p.getBypassParameter()->getValue() >= 0.5f;
}

void setBypass(juce::AudioPluginInstance& p, bool on)
{
#if JUCE_MAC
    if (isAU(p)) {
        UInt32 v = on ? 1 : 0;
        AudioUnitSetProperty(p.getAudioUnitClient()->getAudioUnitHandle(), kAudioUnitProperty_BypassEffect,
                             kAudioUnitScope_Global, 0, &v, sizeof(v));
        return;
    }
#endif
    p.getBypassParameter()->setValue(on ? 1.0f : 0.0f);
}

juce::MemoryBlock wrapState(juce::AudioPluginInstance& p, const juce::MemoryBlock& ours)
{
    juce::MemoryBlock cur;
    p.getStateInformation(cur);
    if (p.getPluginDescription().pluginFormatName == "VST3") {
        auto x = juce::AudioProcessor::getXmlFromBinary(cur.getData(), static_cast<int>(cur.getSize()));
        if (x == nullptr) return {};
        x->deleteAllChildElementsWithTagName("IComponent");
        x->createNewChildElement("IComponent")->addTextElement(ours.toBase64Encoding());
        juce::MemoryBlock m;
        juce::AudioProcessor::copyXmlToBinary(*x, m);
        return m;
    }
#if JUCE_MAC
    CFDataRef in = CFDataCreate(nullptr, static_cast<const UInt8*>(cur.getData()), static_cast<CFIndex>(cur.getSize()));
    CFPropertyListRef pl = CFPropertyListCreateWithData(nullptr, in, kCFPropertyListMutableContainersAndLeaves, nullptr, nullptr);
    CFRelease(in);
    if (pl == nullptr || CFGetTypeID(pl) != CFDictionaryGetTypeID()) return {};
    CFDataRef data = CFDataCreate(nullptr, static_cast<const UInt8*>(ours.getData()), static_cast<CFIndex>(ours.getSize()));
    CFDictionarySetValue(static_cast<CFMutableDictionaryRef>(const_cast<void*>(pl)), CFSTR("jucePluginState"), data);
    CFRelease(data);
    CFDataRef out = CFPropertyListCreateData(nullptr, pl, kCFPropertyListBinaryFormat_v1_0, 0, nullptr);
    CFRelease(pl);
    juce::MemoryBlock m(CFDataGetBytePtr(out), static_cast<size_t>(CFDataGetLength(out)));
    CFRelease(out);
    return m;
#else
    return {};
#endif
}

juce::MemoryBlock unwrapState(juce::AudioPluginInstance& p)
{
    juce::MemoryBlock cur;
    p.getStateInformation(cur);
    if (p.getPluginDescription().pluginFormatName == "VST3") {
        auto x = juce::AudioProcessor::getXmlFromBinary(cur.getData(), static_cast<int>(cur.getSize()));
        juce::MemoryBlock m;
        if (x != nullptr)
            if (auto* c = x->getChildByName("IComponent")) m.fromBase64Encoding(c->getAllSubText());
        return m;
    }
#if JUCE_MAC
    CFDataRef in = CFDataCreate(nullptr, static_cast<const UInt8*>(cur.getData()), static_cast<CFIndex>(cur.getSize()));
    CFPropertyListRef pl = CFPropertyListCreateWithData(nullptr, in, kCFPropertyListImmutable, nullptr, nullptr);
    CFRelease(in);
    juce::MemoryBlock m;
    if (pl != nullptr && CFGetTypeID(pl) == CFDictionaryGetTypeID())
        if (auto d = static_cast<CFDataRef>(CFDictionaryGetValue(static_cast<CFDictionaryRef>(pl), CFSTR("jucePluginState"))))
            m = juce::MemoryBlock(CFDataGetBytePtr(d), static_cast<size_t>(CFDataGetLength(d)));
    if (pl != nullptr) CFRelease(pl);
    return m;
#else
    return {};
#endif
}

juce::PluginDescription describe(juce::AudioPluginFormatManager& fm, const juce::String& path)
{
    for (auto* f : fm.getFormats()) {
        if (!f->fileMightContainThisPluginType(path)) continue;
        juce::OwnedArray<juce::PluginDescription> types;
        f->findAllTypesForFile(types, path);
        if (!types.isEmpty()) return *types[0];
    }
    return {};
}

void hostedChecks(juce::AudioPluginFormatManager& fm, const juce::PluginDescription& orc, const juce::String& name,
                  const juce::PluginDescription& testfx, const juce::PluginDescription& plain)
{
    auto make = [&] {
        juce::String err;
        auto p = fm.createPluginInstance(orc, kRate, kBlock, err);
        if (p == nullptr) check(false, name + ": loads again (" + err + ")");
        return p;
    };
    // ORC Link's own state, as a DAW's project would hand it over.
    auto setState = [](juce::AudioPluginInstance& p, const juce::MemoryBlock& ours) {
        const juce::MemoryBlock m = wrapState(p, ours);
        check(!m.isEmpty(), "  (state wrapped for " + p.getPluginDescription().pluginFormatName + ")");
        p.setStateInformation(m.getData(), static_cast<int>(m.getSize()));
        settle();
    };

    // ── TestFx: latency, the pool, automation, its own bypass ─────────────
    auto a = make();
    if (a == nullptr) return;
    setState(*a, stateFor(testfx, false));
    check(prepare(*a, 2, 0), name + " + TestFx: stereo accepted");
    check(a->getLatencySamples() == kDelay, name + " + TestFx: latency 64 reported");
    const auto& params = a->getParameters();
    check(params.size() == 513, name + ": 512 pool parameters and bypass (" + juce::String(params.size()) + ")");
    if (params.size() < 513) return;
    check(params[0]->getName(64) == "Gain" && params[1]->getName(64) == "Spare",
          name + " + TestFx: pool names Gain, Spare (" + params[0]->getName(64) + ", " + params[1]->getName(64) + ")");
    check(params[2]->getName(64) == juce::String::fromUTF8("\xE2\x80\x93"), name + " + TestFx: an unused slot is named \"–\"");
    check(a->getBypassParameter() != nullptr && a->getBypassParameter()->getName(64) == "Bypass",
          name + ": a bypass parameter for the DAW");
    {
        const Run r = play(*a, 2, 0, 40, 7, [&](int b) {
            if (b == 10) params[0]->setValue(1.0f);                          // gain 1 → x2
            if (b == 25) setBypass(*a, true);                                  // ORC Link's bypass
        });
        const auto& in = r.in;
        check(matches(r, 0, 10 * kBlock, [&](int c, int i) { return 0.5f * delayed(in[static_cast<size_t>(c)], i); }),
              name + " + TestFx: audio through it, gain 0.5, delayed 64");
        check(matches(r, 12 * kBlock, 25 * kBlock, [&](int c, int i) { return 2.0f * delayed(in[static_cast<size_t>(c)], i); }),
              name + " + TestFx: automation of pool slot 1 reaches its Gain");
        check(matches(r, 27 * kBlock, 40 * kBlock, [&](int c, int i) { return delayed(in[static_cast<size_t>(c)], i); }),
              name + " + TestFx: bypassed after the fade: dry, still delayed 64");
        check(std::abs(params[0]->getValue() - 1.0f) < 1.0e-6f, name + ": the pool keeps the value set");
    }

    // ── the project state ─────────────────────────────────────────────────
    const juce::MemoryBlock saved = unwrapState(*a);
    a->releaseResources();
    a.reset();
    if (auto b = make()) {
        setState(*b, saved);
        prepare(*b, 2, 0);
        check(b->getLatencySamples() == kDelay, name + " state: reopened, latency 64");
        check(bypassOf(*b), name + " state: bypass kept");
        check(std::abs(b->getParameters()[0]->getValue() - 1.0f) < 1.0e-6f, name + " state: TestFx's Gain kept (pool shows it)");
        const Run r = play(*b, 2, 0, 20, 8, [&](int blk) { if (blk == 8) setBypass(*b, false); });
        check(matches(r, 0, 8 * kBlock, [&](int c, int i) { return delayed(r.in[static_cast<size_t>(c)], i); }),
              name + " state: bypassed audio as saved");
        check(matches(r, 10 * kBlock, 20 * kBlock, [&](int c, int i) { return 2.0f * delayed(r.in[static_cast<size_t>(c)], i); }),
              name + " state: TestFx's own state restored (gain x2)");
        b->releaseResources();
    }

    // ── a missing plug-in ─────────────────────────────────────────────────
    if (auto c = make()) {
        juce::PluginDescription gone = testfx;
        gone.name = "Gone FX";
        const auto st = stateFor(gone, false, "/nowhere/Gone FX.vst3", "1badc0de");
        setState(*c, st);
        prepare(*c, 2, 0);
        check(c->getLatencySamples() == kDelay, name + " missing: the last latency stays reported");
        const Run r = play(*c, 2, 0, 6, 9);
        check(matches(r, 0, 6 * kBlock, [&](int ch, int i) { return delayed(r.in[static_cast<size_t>(ch)], i); }, 0.0f),
              name + " missing: audio passes, in time");
        const juce::MemoryBlock back = unwrapState(*c);
        const auto x1 = juce::AudioProcessor::getXmlFromBinary(st.getData(), static_cast<int>(st.getSize()));
        const auto x2 = juce::AudioProcessor::getXmlFromBinary(back.getData(), static_cast<int>(back.getSize()));
        check(x1 && x2 && x2->getChildByName("HOSTED") && x2->getChildByName("HOSTED")->isEquivalentTo(x1->getChildByName("HOSTED"), false),
              name + " missing: saving keeps the plug-in and its state unchanged");
        c->releaseResources();
    }

    // ── sidechain ─────────────────────────────────────────────────────────
    if (auto d = make()) {
        setState(*d, stateFor(testfx, false));
        const bool ok = prepare(*d, 2, 2);
        check(ok, name + ": sidechain input accepted (stereo)");
        if (ok) {
            const Run r = play(*d, 2, 2, 8, 10);
            check(matches(r, 0, 8 * kBlock, [&](int c, int i) {
                      return 0.5f * delayed(r.in[static_cast<size_t>(c)], i) + 0.25f * delayed(r.sc[static_cast<size_t>(c)], i);
                  }),
                  name + " + TestFx: the sidechain reaches TestFx's sidechain");
        }
        d->releaseResources();
    }

    // ── a stereo-only plug-in without its own bypass, on a mono track ──────
    if (auto e = make()) {
        setState(*e, stateFor(plain, false));
        check(prepare(*e, 1, 0), name + ": mono accepted");
        check(e->getLatencySamples() == kDelay, name + " + Plain: latency 64");
        const Run r = play(*e, 1, 0, 12, 11, [&](int b) { if (b == 5) setBypass(*e, true); });
        check(matches(r, 0, 5 * kBlock, [&](int, int i) { return 0.5f * delayed(r.in[0], i); }),
              name + " + Plain: mono through a stereo-only plug-in");
        check(matches(r, 7 * kBlock, 12 * kBlock, [&](int, int i) { return delayed(r.in[0], i); }, 0.0f),
              name + " + Plain: ORC Link's bypass after the fade: dry, delayed 64");
        e->releaseResources();

        // Back to empty: a v2 state without a plug-in.
        juce::XmlElement empty("ORCLINK");
        empty.setAttribute("v", 2);
        juce::MemoryBlock m;
        juce::AudioProcessor::copyXmlToBinary(empty, m);
        setState(*e, m);
        setBypass(*e, false);
        prepare(*e, 2, 0);
        check(e->getLatencySamples() == 0, name + ": emptied, latency 0");
        passes(*e, 2, name + " emptied");
    }
}

} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::AudioPluginFormatManager fm;
    juce::addHeadlessDefaultFormatsToManager(fm);

    juce::String testfxPath, plainPath;
    juce::StringArray items;
    bool au = false;
    for (int a = 1; a < argc; ++a) {
        const juce::String arg = juce::String::fromUTF8(argv[a]);
        if (arg == "--testfx" && a + 1 < argc) testfxPath = juce::String::fromUTF8(argv[++a]);
        else if (arg == "--plain" && a + 1 < argc) plainPath = juce::String::fromUTF8(argv[++a]);
        else if (arg == "--au") au = true;
        else items.add(arg);
    }
    if (items.isEmpty() && !au) {
        std::printf("usage: host_check [--testfx <TestFx.vst3> --plain <TestFxPlain.vst3>] <plug-in>... [--au]\n");
        return 2;
    }
    // AUs are found by the system, not by path: --au means every installed AU of
    // maker code Strs with subtype OrcL or OrcB (scripts/install-mac.sh first).
    if (au) {
        bool any = false;
        for (auto* format : fm.getFormats()) {
            if (format->getName() != "AudioUnit") continue;
            for (const auto& id : format->searchPathsForPlugins({}, false, false))
                if (id.contains(",Strs") && (id.contains("OrcL,") || id.contains("OrcB,"))) { items.add(id); any = true; }
        }
        check(any, "--au: installed ORC Link AUs found");
    }
    juce::PluginDescription testfx, plain;
    if (testfxPath.isNotEmpty()) {
        testfx = describe(fm, testfxPath);
        plain = describe(fm, plainPath);
        check(testfx.name == "ORC Link TestFx" && plain.name == "ORC Link TestFx Plain", "the test plug-ins are there");
    }

    for (const juce::String& path : items) {
        bool found = false;
        for (auto* format : fm.getFormats()) {
            if (!format->fileMightContainThisPluginType(path)) continue;
            juce::OwnedArray<juce::PluginDescription> types;
            format->findAllTypesForFile(types, path);
            for (auto* d : types) {
                found = true;
                const juce::String name = d->pluginFormatName + " " + d->name;
                juce::String err;
                auto p = fm.createPluginInstance(*d, kRate, kBlock, err);
                check(p != nullptr, name + ": loads" + (err.isEmpty() ? "" : " (" + err + ")"));
                if (!p) continue;
                check(d->manufacturerName.isNotEmpty(), name + ": maker " + d->manufacturerName);
                passes(*p, 2, name);
                passes(*p, 1, name);
                check(p->getLatencySamples() == 0, name + ": latency 0");
                juce::MemoryBlock state;
                p->getStateInformation(state);
                p->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
                check(state.getSize() > 0, name + ": state saved and loaded");
                p.reset();
                if (testfx.name.isNotEmpty() && plain.name.isNotEmpty()) hostedChecks(fm, *d, name, testfx, plain);
            }
        }
        check(found, path + ": a plug-in found in it");
    }
    std::printf("%d FAIL\n", g_fail);
    return g_fail == 0 ? 0 : 1;
}
