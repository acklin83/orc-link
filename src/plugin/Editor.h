#pragma once
//
// The window of an ORC Link instance. Stage 1: where it stands with ORC, its track,
// and whether the UC1 works it. The plug-in browser and the hosted plug-in's own
// window come in stage 2.

#include "plugin/Processor.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace orclink {

class Editor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit Editor(Processor& p);
    ~Editor() override;

    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;
    std::string orcLine(const Hub::Status& s) const;

    Processor& proc_;
};

} // namespace orclink
