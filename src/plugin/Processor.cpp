#include "plugin/Processor.h"
#include "plugin/Editor.h"

#include "core/OrcSettings.h"

#if defined(_WIN32)
#include <process.h>
#define orclink_getpid _getpid
#else
#include <unistd.h>
#define orclink_getpid getpid
#endif

namespace orclink {

namespace {

Hub::Config hubConfig(const std::string& host)
{
    Hub::Config c;
    c.port = [] { return orcPort(); };
    c.host = host;
    c.version = ORCLINK_VERSION;
    c.pid = static_cast<long long>(orclink_getpid());
    // A host scanning plug-ins makes an instance and drops it again at once: wait a
    // moment before the first connect, so a scan does not show up in ORC.
    c.firstConnectDelayMs = 1000;
    return c;
}

std::string hostName()
{
    const std::string h = juce::PluginHostType().getHostDescription();
    return h.empty() || h == "Unknown" ? std::string("DAW") : h;
}

} // namespace

SharedHub::SharedHub() : host(hostName()), hub(hubConfig(host)) {}

Processor::Processor()
    : juce::AudioProcessor(BusesProperties()
                               .withInput("Input", juce::AudioChannelSet::stereo(), true)
                               .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    id_ = hub().addInstance(kPart);
}

Processor::~Processor()
{
    hub().removeInstance(id_);
}

bool Processor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    return in == out && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // In place: the input is the output. Only channels without an input are cleared.
    const int ins = getTotalNumInputChannels();
    for (int c = ins; c < getTotalNumOutputChannels(); ++c) buffer.clear(c, 0, buffer.getNumSamples());
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor(*this);
}

void Processor::getStateInformation(juce::MemoryBlock& dest)
{
    // Stage 1 has nothing to keep but the format, so a later version can read it.
    juce::XmlElement x("ORCLINK");
    x.setAttribute("v", 1);
    copyXmlToBinary(x, dest);
}

void Processor::setStateInformation(const void* data, int size)
{
    // Nothing to restore in stage 1; the hosted plug-in's state comes in stage 2.
    juce::ignoreUnused(getXmlFromBinary(data, size));
}

void Processor::updateTrackProperties(const TrackProperties& properties)
{
    hub().setTrack(id_, properties.name.value_or(juce::String()).toStdString(), properties.colourARGB);
}

} // namespace orclink

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new orclink::Processor();
}
