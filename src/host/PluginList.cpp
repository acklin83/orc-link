#include "host/PluginList.h"

#include "core/OrcSettings.h"

namespace orclink {

juce::File listFolder()
{
    const std::string orc = orcFolder();
    if (orc.empty()) return {};
    return juce::File(juce::String::fromUTF8(orc.c_str())).getChildFile("ORC Link");
}

juce::File listFile()
{
    const juce::File f = listFolder();
    return f == juce::File() ? juce::File() : f.getChildFile("plugins.xml");
}

juce::File scannerExecutable()
{
    if (const juce::String env = juce::SystemStats::getEnvironmentVariable("ORCLINK_SCANNER", {}); env.isNotEmpty())
        return juce::File(env);
    return scannerNextTo(juce::File::getSpecialLocation(juce::File::currentExecutableFile));
}

juce::File scannerNextTo(const juce::File& pluginBinary)
{
#if JUCE_WINDOWS
    const juce::String name = "orclink-scanner.exe";
#else
    const juce::String name = "orclink-scanner";
#endif
    // The plug-in's binary: <bundle>/Contents/MacOS/<name> (macOS),
    // <bundle>/Contents/x86_64-win/<name>.vst3, <bundle>/Contents/x86_64-linux/<name>.so.
    for (juce::File f = pluginBinary; f != f.getParentDirectory(); f = f.getParentDirectory())
        if (f.getFileName() == "Contents")
#if JUCE_MAC
            return f.getChildFile("Helpers").getChildFile(name);   // where macOS wants helper programs signed
#else
            return f.getChildFile("Resources").getChildFile(name);
#endif
    return {};
}

bool listable(const juce::PluginDescription& d)
{
    if (d.isInstrument) return false;
    if (d.manufacturerName == "Stoersender" && d.name.startsWith("ORC Link")) return false;
    return true;
}

bool loadList(juce::KnownPluginList& list, const juce::File& file)
{
    if (!file.existsAsFile()) return false;
    const auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr) return false;
    list.recreateFromXml(*xml);
    return true;
}

bool saveList(const juce::KnownPluginList& list, const juce::File& file)
{
    const auto xml = list.createXml();
    if (xml == nullptr || !file.getParentDirectory().createDirectory()) return false;
    const juce::File tmp = file.getSiblingFile(file.getFileName() + ".tmp");
    return xml->writeTo(tmp) && tmp.moveFileTo(file);
}

// ── the scanner program, once per plug-in ───────────────────────────────────

OutOfProcessScanner::OutOfProcessScanner(juce::File executable, int timeoutMs)
    : exe_(std::move(executable)), timeoutMs_(timeoutMs)
{
}

bool OutOfProcessScanner::findPluginTypesFor(juce::AudioPluginFormat& format,
                                             juce::OwnedArray<juce::PluginDescription>& result,
                                             const juce::String& fileOrIdentifier)
{
    if (!exe_.existsAsFile()) {
        missing_ = true;
        return true;   // nothing found, but the plug-in is not to blame
    }
    const juce::File out = juce::File::createTempFile(".xml");
    juce::ChildProcess cp;
    // The plug-in's own printing goes nowhere (no stdout/stderr wanted).
    if (!cp.start(juce::StringArray { exe_.getFullPathName(), "--format", format.getName(), "--id", fileOrIdentifier,
                                      "--out", out.getFullPathName() },
                  0)) {
        missing_ = true;
        return true;
    }
    for (int waited = 0; !cp.waitForProcessToFinish(100); waited += 100) {
        if (shouldExit() || juce::Thread::currentThreadShouldExit()) { cp.kill(); out.deleteFile(); return true; }   // stopped: not the plug-in's fault
        if (waited >= timeoutMs_) { cp.kill(); out.deleteFile(); return false; }   // hangs: skip list
    }
    // The answer counts only with its file: JUCE reports exit code 0 for a scanner
    // killed by a signal (juce_SharedCode_posix.h getExitCode), and the scanner
    // writes the file last.
    const auto xml = cp.getExitCode() == 0 ? juce::XmlDocument::parse(out) : nullptr;
    const bool ok = xml != nullptr && xml->hasTagName("PLUGINS");
    if (ok)
        for (const auto* e : xml->getChildIterator()) {
            auto d = std::make_unique<juce::PluginDescription>();
            if (!d->loadFromXml(*e)) continue;
            // A VST3 without moduleinfo.json comes back named by the library inside its
            // bundle (Windows: Contents/x86_64-win/X.vst3, Linux: the .so), JUCE's slow
            // path in juce_VST3PluginFormatHeadless.cpp findAllTypesForFile. The list
            // keeps the bundle that was asked about, as JUCE's fast path does: it loads
            // on every system, and a rescan finds the entry up to date.
            if (format.getName() == "VST3" && d->fileOrIdentifier != fileOrIdentifier) {
                d->fileOrIdentifier = fileOrIdentifier;
                d->lastFileModTime = juce::File(fileOrIdentifier).getLastModificationTime();
            }
            result.add(d.release());
        }
    out.deleteFile();
    return ok;   // crashed or failed: skip list
}

// ── one scan ────────────────────────────────────────────────────────────────

ScanThread::ScanThread(juce::AudioPluginFormatManager& fm, juce::KnownPluginList& list, juce::File file,
                       std::function<void()> finished, juce::FileSearchPath paths)
    : juce::Thread("ORC Link scan"), fm_(fm), list_(list), file_(std::move(file)), finished_(std::move(finished)),
      paths_(std::move(paths))
{
}

ScanThread::~ScanThread()
{
    stopThread(70000);   // a scanner run is killed after at most 100 ms once asked to stop
}

juce::String ScanThread::current() const
{
    const juce::ScopedLock l(textLock_);
    return current_;
}

juce::String ScanThread::outcome() const
{
    const juce::ScopedLock l(textLock_);
    return outcome_;
}

void ScanThread::run()
{
    auto say = [this](juce::String& field, const juce::String& text) {
        const juce::ScopedLock l(textLock_);
        field = text;
    };
    // Two DAWs must not scan into the same file at once.
    juce::InterProcessLock lock("ORCLinkPluginScan");
    if (!lock.enter(0)) {
        say(outcome_, "Another DAW is scanning plug-ins. Try again when it is done.");
        if (finished_) finished_();
        return;
    }
    loadList(list_, file_);   // what other DAWs found since

    auto scanner = std::make_unique<OutOfProcessScanner>(scannerExecutable());
    auto* sc = scanner.get();
    list_.setCustomScanner(std::move(scanner));

    const auto formats = fm_.getFormats();
    for (int f = 0; f < formats.size() && !threadShouldExit(); ++f) {
        auto* format = formats[f];
        juce::PluginDirectoryScanner dir(list_, *format,
                                         paths_.getNumPaths() > 0 ? paths_ : format->getDefaultLocationsToSearch(), true,
                                         juce::File(), false);
        for (;;) {
            if (threadShouldExit()) break;
            say(current_, format->getNameOfPluginFromIdentifier(dir.getNextPluginFileThatWillBeScanned()));
            juce::String name;
            if (!dir.scanNextFile(true, name)) break;
            progress_ = (static_cast<float>(f) + dir.getProgress()) / static_cast<float>(formats.size());
        }
    }
    say(current_, {});
    progress_ = 1.0f;
    if (sc->missingProgram())
        say(outcome_, "The scanner program is missing next to ORC Link. Reinstall ORC Link.");
    else if (!saveList(list_, file_))
        say(outcome_, "The plug-in list could not be saved to " + file_.getFullPathName());
    lock.exit();
    if (finished_) finished_();
}

} // namespace orclink
