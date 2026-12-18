// A plug-in for ORC Link's checks only, never shipped: ORC Link hosts it in
// host_check and the scanner lists it in test_scan.
//
//   out = (in * 2 * Gain + 0.25 * sidechain), delayed by 64 samples; latency 64
//   bypassed (own bypass parameter): out = in, delayed by 64 samples
//
// Built twice: TESTFX_FULL=1 (own bypass, mono and stereo, sidechain input) and
// TESTFX_FULL=0 ("plain": no bypass parameter, stereo only, no sidechain).
#include <juce_audio_processors/juce_audio_processors.h>

namespace {

constexpr int kDelay = 64;

class TestFx : public juce::AudioProcessor {
public:
    TestFx() : juce::AudioProcessor(buses())
    {
        addParameter(gain_ = new juce::AudioParameterFloat(juce::ParameterID("gain", 1), "Gain", 0.0f, 1.0f, 0.25f));
        addParameter(spare_ = new juce::AudioParameterFloat(juce::ParameterID("spare", 1), "Spare", 0.0f, 1.0f, 0.5f));
#if TESTFX_FULL
        addParameter(bypass_ = new juce::AudioParameterBool(juce::ParameterID("bypass", 1), "Bypass", false));
#endif
        setLatencySamples(kDelay);
    }

    static BusesProperties buses()
    {
        auto b = BusesProperties()
                     .withInput("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true);
#if TESTFX_FULL
        b = b.withInput("Sidechain", juce::AudioChannelSet::stereo(), false);
#endif
        return b;
    }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }

    bool isBusesLayoutSupported(const BusesLayout& l) const override
    {
        const auto main = l.getMainOutputChannelSet();
        if (l.getMainInputChannelSet() != main) return false;
#if TESTFX_FULL
        if (main != juce::AudioChannelSet::stereo() && main != juce::AudioChannelSet::mono()) return false;
        if (l.inputBuses.size() > 1) {
            const auto sc = l.getChannelSet(true, 1);
            return sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo();
        }
        return true;
#else
        return main == juce::AudioChannelSet::stereo();
#endif
    }

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass_; }

    void prepareToPlay(double, int) override
    {
        hist_.setSize(2, kDelay);
        hist_.clear();
        pos_ = 0;
    }
    void releaseResources() override {}

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        const int n = buffer.getNumSamples();
        const int main = getMainBusNumOutputChannels();
        const int scFirst = getMainBusNumInputChannels();
        int sc = 0;
        if (getBusCount(true) > 1 && getBus(true, 1)->isEnabled()) sc = getBus(true, 1)->getNumberOfChannels();
        const bool byp = bypass_ != nullptr && bypass_->get();
        const float g = 2.0f * gain_->get();
        int p = pos_;
        for (int c = 0; c < main; ++c) {
            float* io = buffer.getWritePointer(c);
            const float* s = sc > 0 ? buffer.getReadPointer(scFirst + juce::jmin(c, sc - 1)) : nullptr;
            float* h = hist_.getWritePointer(c);
            p = pos_;
            for (int i = 0; i < n; ++i) {
                const float x = byp ? io[i] : io[i] * g + (s != nullptr ? 0.25f * s[i] : 0.0f);
                io[i] = h[p];
                h[p] = x;
                p = (p + 1) % kDelay;
            }
        }
        pos_ = p;
    }

    void getStateInformation(juce::MemoryBlock& dest) override
    {
        juce::XmlElement x("TESTFX");
        x.setAttribute("gain", gain_->get());
        x.setAttribute("spare", spare_->get());
        copyXmlToBinary(x, dest);
    }
    void setStateInformation(const void* data, int size) override
    {
        if (const auto x = getXmlFromBinary(data, size)) {
            *gain_ = static_cast<float>(x->getDoubleAttribute("gain", 0.25));
            *spare_ = static_cast<float>(x->getDoubleAttribute("spare", 0.5));
        }
    }

private:
    juce::AudioParameterFloat* gain_ = nullptr;
    juce::AudioParameterFloat* spare_ = nullptr;
    juce::AudioParameterBool* bypass_ = nullptr;
    juce::AudioBuffer<float> hist_;
    int pos_ = 0;
};

} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TestFx();
}
