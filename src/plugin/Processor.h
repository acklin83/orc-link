#pragma once
//
// One ORC Link instance. It hosts one plug-in (or none), passes the audio through it
// and reports itself to ORC through the hub of its binary (stage 1). Stage 2
// (PLAN-STAGE2.md): load a plug-in, embed its window, report its latency, save and
// load it with the project, keep a missing one, bypass, every parameter automatable
// through the pool, sidechain.
//
// Threads: loading, unloading and the window are the message thread's; the audio
// thread takes the hosted plug-in under a try-lock and passes the block through
// unchanged in the moment of a switch.

#include "core/Hub.h"
#include "core/Pool.h"
#include "host/PluginList.h"
#include "plugin/PoolParam.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <memory>

namespace orclink {

#if ORCLINK_PART_BC
inline constexpr Part kPart = Part::bc;
#else
inline constexpr Part kPart = Part::cs;
#endif

// The hub of this binary in this process, made by the first instance and gone with
// the last (juce::SharedResourcePointer).
struct SharedHub {
    SharedHub();
    std::string host;
    Hub hub;
};

// The plug-in list and the formats, shared the same way. Message thread, except the
// scan, which runs on its own thread.
struct SharedHost {
    SharedHost();
    ~SharedHost();
    juce::AudioPluginFormatManager formats;
    juce::KnownPluginList list;

    void reload();                         // from the file, if it changed
    void startScan(bool retrySkipped);     // nothing when one runs
    bool scanning() const;
    float scanProgress() const;
    juce::String scanCurrent() const;
    juce::String scanOutcome() const;      // the last scan's message for the user

private:
    std::unique_ptr<ScanThread> scan_;
    juce::Time loadedTime_;
    juce::String outcome_;
};

class Processor : public juce::AudioProcessor, private juce::AsyncUpdater {
public:
    Processor();
    ~Processor() override;

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return tail_.load(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void prepareToPlay(double sampleRate, int maxBlock) override;
    void releaseResources() override;
    void reset() override;
    void setNonRealtime(bool isNonRealtime) noexcept override;
    using juce::AudioProcessor::processBlock;   // the double version stays JUCE's
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass_; }

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    void updateTrackProperties(const TrackProperties& properties) override;

    // ── stage 1 ───────────────────────────────────────────────────────────
    Hub& hub() { return shared_->hub; }
    const std::string& host() const { return shared_->host; }
    const std::string& id() const { return id_; }

    // ── the hosted plug-in (message thread) ───────────────────────────────
    SharedHost& sharedHost() { return *sharedHost_; }
    bool load(const juce::PluginDescription& d, juce::String& error);
    void unload();
    juce::AudioPluginInstance* hosted() const;          // null when none
    juce::String hostedName() const;                    // "" when none
    bool isMissing() const { return missing_ != nullptr; }
    juce::String missingText() const;                   // "<name> by <maker> is not installed."
    bool retryMissing();                                // true when it loaded now
    bool isBypassed() const { return bypass_->get(); }

    struct Hosted;

private:
    friend struct Hosted;

    void handleAsyncUpdate() override;
    void swapIn_(std::unique_ptr<Hosted> h);    // h may be null: empty
    bool configure_(Hosted& h);                 // layout, rate, block, buffers
    bool restore_(const juce::XmlElement& hostedXml, juce::String& error);
    void setLatency_(int samples);              // ORC Link's own, and the dry path's delay
    void bindPool_();
    void tellHub_();
    std::unique_ptr<juce::XmlElement> hostedXml_() const;

    juce::SharedResourcePointer<SharedHub> shared_;
    juce::SharedResourcePointer<SharedHost> sharedHost_;
    std::string id_;

    std::array<PoolParam*, kPoolSize> pool_ {};
    std::atomic<bool> anyDirty_ { false };
    juce::AudioParameterBool* bypass_ = nullptr;
    std::unique_ptr<juce::AudioProcessorParameter::Listener> bypassWatch_;   // tells the hub

    std::unique_ptr<Hosted> hosted_;            // swapped under procLock_
    juce::SpinLock procLock_;
    mutable juce::CriticalSection stateLock_;   // getStateInformation against a swap
    std::unique_ptr<juce::XmlElement> missing_; // HOSTED of a plug-in not on this computer
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);

    // Audio (resized only under procLock_, outside processBlock).
    double rate_ = 48000.0;
    int block_ = 512;
    juce::AudioBuffer<float> work_;     // the hosted plug-in's buffer
    juce::AudioBuffer<float> dry_;      // the input, delayed by the latency
    juce::AudioBuffer<float> ring_;     // the delay line
    int ringPos_ = 0, latency_ = 0;
    float mix_ = 1.0f;                  // 1 = through the plug-in, 0 = dry (bypass)
    juce::MidiBuffer midi_;

    std::atomic<double> tail_ { 0.0 };
    std::atomic<bool> latencyChanged_ { false }, infoChanged_ { false }, bypassChanged_ { true };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Processor)
};

} // namespace orclink
