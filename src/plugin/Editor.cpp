#include "plugin/Editor.h"

namespace orclink {

namespace {
const juce::Colour kBack(0xff1c1d20);
const juce::Colour kText(0xffe6e6e6);
const juce::Colour kDim(0xff8a8c92);
const juce::Colour kOn(0xff4cc26b);
const juce::Colour kWarn(0xffe0a040);
} // namespace

Editor::Editor(Processor& p) : juce::AudioProcessorEditor(p), proc_(p)
{
    setSize(440, 230);
    startTimerHz(4);
}

Editor::~Editor()
{
    stopTimer();
}

void Editor::timerCallback()
{
    repaint();
}

std::string Editor::orcLine(const Hub::Status& s) const
{
    switch (s.state) {
        case Hub::State::Connected:
            return "ORC: connected, DAW slot " + std::to_string(s.slot);
        case Hub::State::Connecting:
            return "ORC: connecting (port " + std::to_string(s.port) + ")";
        case Hub::State::NotRunning:
            return "ORC: not running (port " + std::to_string(s.port) + ")";
        case Hub::State::Refused:
            return "ORC: " + (s.message.empty() ? std::string("refused the connection") : s.message);
    }
    return {};
}

void Editor::paint(juce::Graphics& g)
{
    const Hub::Status st = proc_.hub().status();
    std::string track;
    std::optional<std::uint32_t> argb;
    for (const Instance& i : proc_.hub().instances())
        if (i.id == proc_.id()) { track = i.track; argb = i.argb; }
    const bool selected = proc_.hub().isSelected(proc_.id());

    g.fillAll(kBack);
    auto r = getLocalBounds().reduced(18, 14);

    g.setColour(kText);
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.drawText(JucePlugin_Name, r.removeFromTop(28), juce::Justification::centredLeft);
    g.setColour(kDim);
    g.setFont(juce::FontOptions(13.0f));
    g.drawText(kPart == Part::bc ? "Bus compressor on the UC1" : "Channel strip on the UC1",
               r.removeFromTop(18), juce::Justification::centredLeft);
    r.removeFromTop(12);

    auto row = [&](const std::string& text, juce::Colour c) {
        g.setColour(c);
        g.drawText(juce::String::fromUTF8(text.c_str()), r.removeFromTop(22), juce::Justification::centredLeft);
    };
    g.setFont(juce::FontOptions(15.0f));
    row(orcLine(st), st.state == Hub::State::Connected ? kOn : kWarn);
    if (st.state == Hub::State::Connected && st.mode == Hub::Mode::Local)
        row("This ORC has no instance list yet: ORC Link keeps it", kDim);
    row("Host: " + proc_.host(), kText);

    auto trackRow = r.removeFromTop(22);
    if (argb) {
        g.setColour(juce::Colour(*argb).withAlpha(1.0f));
        g.fillRoundedRectangle(trackRow.removeFromLeft(14).toFloat().reduced(0, 4), 2.0f);
        trackRow.removeFromLeft(8);
    }
    g.setColour(kText);
    g.drawText("Track: " + (track.empty() ? juce::String("(the host does not say)") : juce::String::fromUTF8(track.c_str())),
               trackRow, juce::Justification::centredLeft);

    row(selected ? "The UC1 works this instance" : "The UC1 works another instance", selected ? kOn : kDim);
    row("No plug-in loaded", kDim);
}

} // namespace orclink
