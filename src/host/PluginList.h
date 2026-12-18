#pragma once
//
// The list of plug-ins ORC Link can host (plan stage 2, section 2): one per user, in
// <ORC folder>/ORC Link/plugins.xml, shared by every DAW, both ORC Link plug-ins and
// every instance. Plug-ins are scanned by a separate program, orclink-scanner, so a
// plug-in that crashes or hangs while being scanned takes only the scanner down.
// One that does goes on JUCE's blacklist (the skip list).

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace orclink {

// <ORC folder>/ORC Link
juce::File listFolder();
juce::File listFile();

// orclink-scanner: $ORCLINK_SCANNER, else in this plug-in's bundle: Contents/Helpers
// on macOS, Contents/Resources on Windows and Linux.
juce::File scannerExecutable();
// The same, from a given plug-in binary (testable): the bundle's Contents folder above it.
juce::File scannerNextTo(const juce::File& pluginBinary);

// Effects only, and never ORC Link itself.
bool listable(const juce::PluginDescription& d);

// Reads the list file into list; false when there is none.
bool loadList(juce::KnownPluginList& list, const juce::File& file);
// Writes it (to a temporary file, then moved over: a reader never sees half a file).
bool saveList(const juce::KnownPluginList& list, const juce::File& file);

// Runs orclink-scanner once per plug-in file or AU component.
class OutOfProcessScanner : public juce::KnownPluginList::CustomScanner {
public:
    explicit OutOfProcessScanner(juce::File executable, int timeoutMs = 60000);
    bool findPluginTypesFor(juce::AudioPluginFormat& format, juce::OwnedArray<juce::PluginDescription>& result,
                            const juce::String& fileOrIdentifier) override;

    // The scanner program could not be started (not installed next to the plug-in).
    bool missingProgram() const { return missing_.load(); }

private:
    juce::File exe_;
    int timeoutMs_;
    std::atomic<bool> missing_ { false };
};

// One scan of every format's default places, on a thread of its own.
class ScanThread : public juce::Thread {
public:
    // paths: where to look; empty = every format's default places.
    ScanThread(juce::AudioPluginFormatManager& fm, juce::KnownPluginList& list, juce::File file,
               std::function<void()> finished, juce::FileSearchPath paths = {});
    ~ScanThread() override;

    float progress() const { return progress_.load(); }
    juce::String current() const;    // the plug-in being scanned
    juce::String outcome() const;    // when done: what to tell the user, "" when fine

private:
    void run() override;

    juce::AudioPluginFormatManager& fm_;
    juce::KnownPluginList& list_;
    juce::File file_;
    std::function<void()> finished_;
    juce::FileSearchPath paths_;
    std::atomic<float> progress_ { 0.0f };
    mutable juce::CriticalSection textLock_;
    juce::String current_, outcome_;
};

} // namespace orclink
