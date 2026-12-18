// The scan in its own process: orclink-scanner lists a plug-in, a crashing plug-in
// takes down only the scanner and lands on the skip list, the list file round-trips.
//
//   test_scan <orclink-scanner> <TestFx.vst3> <CrashFx.vst3>
#include "Check.h"
#include "host/PluginList.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdlib>

using namespace orclink;
using namespace orclink::test;

namespace {
juce::AudioPluginFormat* vst3(juce::AudioPluginFormatManager& fm)
{
    for (auto* f : fm.getFormats())
        if (f->getName() == "VST3") return f;
    return nullptr;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 4) {
        std::printf("usage: test_scan <orclink-scanner> <TestFx.vst3> <CrashFx.vst3>\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File exe(juce::String::fromUTF8(argv[1]));
    const juce::File testfx(juce::String::fromUTF8(argv[2]));
    const juce::File crashfx(juce::String::fromUTF8(argv[3]));
    juce::AudioPluginFormatManager fm;
    juce::addDefaultFormatsToManager(fm);
    auto* format = vst3(fm);
    check(format != nullptr, "VST3 hosting is built in");
    if (format == nullptr) return finish();

    {
        OutOfProcessScanner sc(exe);
        juce::OwnedArray<juce::PluginDescription> found;
        check(sc.findPluginTypesFor(*format, found, testfx.getFullPathName()), "TestFx: the scanner returns fine");
        check(found.size() == 1 && found[0]->name == "ORC Link TestFx", "TestFx: one plug-in, by name");
        if (found.size() == 1) {
            check(found[0]->pluginFormatName == "VST3" && found[0]->fileOrIdentifier == testfx.getFullPathName(),
                  "TestFx: format and file, the bundle (" + found[0]->fileOrIdentifier.toStdString() + ")");
            check(listable(*found[0]), "TestFx: listable");
        }
        found.clear();
        check(!sc.findPluginTypesFor(*format, found, crashfx.getFullPathName()) && found.isEmpty(),
              "CrashFx: the scanner crashed, this program did not");
        check(!sc.missingProgram(), "the scanner program was there");
    }
    {
        OutOfProcessScanner sc(exe.getSiblingFile("no-such-scanner"));
        juce::OwnedArray<juce::PluginDescription> found;
        check(sc.findPluginTypesFor(*format, found, testfx.getFullPathName()) && found.isEmpty() && sc.missingProgram(),
              "no scanner program: nothing found, nothing skipped, and it says so");
    }
    {
        // Where ORC Link looks for the scanner: inside its own bundle.
        const juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("ORC Link.vst3");
#if JUCE_MAC
        const juce::File bin = root.getChildFile("Contents/MacOS/ORC Link");
        const juce::File want = root.getChildFile("Contents/Helpers/orclink-scanner");
#elif JUCE_WINDOWS
        const juce::File bin = root.getChildFile("Contents/x86_64-win/ORC Link.vst3");
        const juce::File want = root.getChildFile("Contents/Resources/orclink-scanner.exe");
#else
        const juce::File bin = root.getChildFile("Contents/x86_64-linux/ORC Link.so");
        const juce::File want = root.getChildFile("Contents/Resources/orclink-scanner");
#endif
        check(scannerNextTo(bin) == want, "the scanner's place in the bundle: " + scannerNextTo(bin).getFullPathName().toStdString());
        check(scannerNextTo(juce::File("/usr/lib/loose.so")) == juce::File(), "no bundle: no scanner");
    }
    {
        juce::PluginDescription d;
        d.name = "ORC Link Bus";
        d.manufacturerName = "Stoersender";
        check(!listable(d), "ORC Link does not list itself");
        d.name = "Synth";
        d.manufacturerName = "Someone";
        d.isInstrument = true;
        check(!listable(d), "instruments are not listed");
    }

    // A whole scan of a folder with both, into a list file.
    const juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                               .getChildFile("orclink-scan-" + juce::String(juce::Time::currentTimeMillis()));
    dir.getChildFile("plugins").createDirectory();
    check(testfx.copyDirectoryTo(dir.getChildFile("plugins").getChildFile(testfx.getFileName()))
              && crashfx.copyDirectoryTo(dir.getChildFile("plugins").getChildFile(crashfx.getFileName())),
          "copies of both in a folder");
    const juce::File file = dir.getChildFile("plugins.xml");
    {
        // The scan finds its scanner through ORCLINK_SCANNER, as it is not inside a bundle here.
#if JUCE_WINDOWS
        _putenv_s("ORCLINK_SCANNER", exe.getFullPathName().toRawUTF8());
#else
        setenv("ORCLINK_SCANNER", exe.getFullPathName().toRawUTF8(), 1);
#endif
        juce::AudioPluginFormatManager only;
        only.addFormat(std::make_unique<juce::VST3PluginFormat>());
        juce::KnownPluginList list;
        juce::FileSearchPath where(dir.getChildFile("plugins").getFullPathName());
        ScanThread scan(only, list, file, nullptr, where);
        scan.startThread();
        for (int i = 0; i < 600 && scan.isThreadRunning(); ++i) juce::Thread::sleep(100);
        check(!scan.isThreadRunning(), "the scan finishes");
        check(scan.outcome().isEmpty(), "the scan has nothing to complain about: " + scan.outcome().toStdString());
        check(list.getNumTypes() == 1 && list.getTypes()[0].name == "ORC Link TestFx", "the list: TestFx");
        check(list.getBlacklistedFiles().size() == 1 && list.getBlacklistedFiles()[0].contains("CrashFx"),
              "the skip list: CrashFx");
        check(file.existsAsFile(), "the list file is written");
    }
    {
        juce::KnownPluginList again;
        check(loadList(again, file) && again.getNumTypes() == 1 && again.getBlacklistedFiles().size() == 1,
              "the list file reads back, skip list included");
        juce::KnownPluginList none;
        check(!loadList(none, dir.getChildFile("nothing.xml")), "no list file: false");
    }
    dir.deleteRecursively();
    return finish();
}
