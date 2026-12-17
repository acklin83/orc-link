#pragma once
//
// One ORC Link instance. Stage 1: audio passes through unchanged; the instance is
// reported to ORC through the hub of its binary, with its track's name and colour
// where the host gives them.

#include "core/Hub.h"

#include <juce_audio_processors/juce_audio_processors.h>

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

class Processor : public juce::AudioProcessor {
public:
    Processor();
    ~Processor() override;

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    using juce::AudioProcessor::processBlock;   // the double version stays JUCE's
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    void updateTrackProperties(const TrackProperties& properties) override;

    Hub& hub() { return shared_->hub; }
    const std::string& host() const { return shared_->host; }
    const std::string& id() const { return id_; }

private:
    juce::SharedResourcePointer<SharedHub> shared_;
    std::string id_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Processor)
};

} // namespace orclink
