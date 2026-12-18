#pragma once
//
// The window of an ORC Link instance: a bar at the top (ORC's state, the plug-in
// menu) and the hosted plug-in's own window below it. Without a plug-in it shows
// what stage 1 showed: ORC, host, track, whether the UC1 works this instance.

#include "plugin/Processor.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace orclink {

class Chooser;

class Editor : public juce::AudioProcessorEditor, private juce::Timer, private juce::ComponentListener {
public:
    explicit Editor(Processor& p);
    ~Editor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    // Processor, around a switch of the hosted plug-in.
    void hostedWillChange();
    void hostedChanged();

private:
    void timerCallback() override;
    void componentMovedOrResized(juce::Component& c, bool wasMoved, bool wasResized) override;
    void showChooser(bool show);
    void fitSize_();
    std::string orcLine(const Hub::Status& s) const;

    Processor& proc_;
    juce::TextButton pluginButton_, retryButton_;
    std::unique_ptr<juce::AudioProcessorEditor> hostedEditor_;
    std::unique_ptr<Chooser> chooser_;
    bool sizing_ = false;
};

} // namespace orclink
