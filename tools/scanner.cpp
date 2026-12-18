// orclink-scanner: looks into one plug-in file (or AU component) and writes what it
// finds as XML. ORC Link runs it once per plug-in (src/host/PluginList.cpp), so a
// plug-in that crashes or hangs while being scanned takes only this program down.
//
//   orclink-scanner --format VST3 --id "/Library/Audio/Plug-Ins/VST3/X.vst3" --out /tmp/x.xml
//
// Exit 0 with <PLUGINS> in --out (possibly empty); anything else means the plug-in
// failed.
#include <juce_audio_processors/juce_audio_processors.h>

int main(int argc, char** argv)
{
    juce::String format, id, out;
    for (int a = 1; a + 1 < argc; a += 2) {
        const juce::String key = juce::String::fromUTF8(argv[a]);
        const juce::String value = juce::String::fromUTF8(argv[a + 1]);
        if (key == "--format") format = value;
        else if (key == "--id") id = value;
        else if (key == "--out") out = value;
    }
    if (format.isEmpty() || id.isEmpty() || out.isEmpty()) {
        std::fprintf(stderr, "usage: orclink-scanner --format <VST3|AudioUnit> --id <file or id> --out <file>\n");
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI init;
    juce::AudioPluginFormatManager fm;
    juce::addHeadlessDefaultFormatsToManager(fm);

    for (auto* f : fm.getFormats()) {
        if (f->getName() != format) continue;
        juce::OwnedArray<juce::PluginDescription> found;
        f->findAllTypesForFile(found, id);
        juce::XmlElement xml("PLUGINS");
        for (auto* d : found) xml.addChildElement(d->createXml().release());
        return xml.writeTo(juce::File(out)) ? 0 : 3;
    }
    std::fprintf(stderr, "orclink-scanner: no format %s\n", format.toRawUTF8());
    return 4;
}
