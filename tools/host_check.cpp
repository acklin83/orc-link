// Loads built ORC Link plug-ins through JUCE's own hosting, as a DAW would, and
// checks that audio passes bit for bit, in stereo and in mono, with no latency:
//
//   ORCLINK_PORT=9 host_check "build/.../ORC Link.vst3" "build/.../ORC Link.component"
//
// Set ORCLINK_PORT to a port nothing listens on, so the loaded plug-in does not
// reach a running ORC. Exit 0 when every plug-in passed.
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdio>

namespace {

int g_fail = 0;
void check(bool cond, const juce::String& what)
{
    std::printf("%s  %s\n", cond ? "ok  " : "FAIL", what.toRawUTF8());
    if (!cond) ++g_fail;
}

bool passes(juce::AudioPluginInstance& p, int channels, const juce::String& name)
{
    const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(set);
    layout.outputBuses.add(set);
    if (!p.setBusesLayout(layout)) { check(false, name + ": layout " + juce::String(channels) + " ch accepted"); return false; }
    p.setRateAndBufferSizeDetails(48000.0, 512);
    p.prepareToPlay(48000.0, 512);

    juce::Random r(1234);
    juce::MidiBuffer midi;
    bool same = true;
    for (int block = 0; block < 50; ++block) {
        juce::AudioBuffer<float> in(channels, 512), buf(channels, 512);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < 512; ++i) in.setSample(c, i, r.nextFloat() * 2.0f - 1.0f);
        buf.makeCopyOf(in);
        p.processBlock(buf, midi);
        for (int c = 0; c < channels; ++c)
            same = same && std::memcmp(in.getReadPointer(c), buf.getReadPointer(c), 512 * sizeof(float)) == 0;
    }
    p.releaseResources();
    check(same, name + ": " + juce::String(channels) + " ch, 50 blocks bit-identical");
    return same;
}

} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::AudioPluginFormatManager fm;
    juce::addHeadlessDefaultFormatsToManager(fm);

    if (argc < 2) { std::printf("usage: host_check <plug-in>...\n"); return 2; }
    for (int a = 1; a < argc; ++a) {
        const juce::String path = juce::String::fromUTF8(argv[a]);
        bool found = false;
        for (auto* format : fm.getFormats()) {
            if (!format->fileMightContainThisPluginType(path)) continue;
            juce::OwnedArray<juce::PluginDescription> types;
            format->findAllTypesForFile(types, path);
            for (auto* d : types) {
                found = true;
                const juce::String name = d->pluginFormatName + " " + d->name;
                juce::String err;
                auto p = fm.createPluginInstance(*d, 48000.0, 512, err);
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
            }
        }
        check(found, path + ": a plug-in found in it");
    }
    std::printf("%d FAIL\n", g_fail);
    return g_fail == 0 ? 0 : 1;
}
