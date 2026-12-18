#include "plugin/Editor.h"

namespace orclink {

namespace {
const juce::Colour kBack(0xff1c1d20);
const juce::Colour kBar(0xff26282c);
const juce::Colour kText(0xffe6e6e6);
const juce::Colour kDim(0xff8a8c92);
const juce::Colour kOn(0xff4cc26b);
const juce::Colour kWarn(0xffe0a040);

constexpr int kBarHeight = 40;
constexpr int kMinWidth = 520;
constexpr int kEmptyHeight = 300;
constexpr int kChooserHeight = 420;
} // namespace

// ── the plug-in chooser ─────────────────────────────────────────────────────

class Chooser : public juce::Component, private juce::ListBoxModel, private juce::Timer {
public:
    Chooser(Processor& p, std::function<void()> close) : proc_(p), close_(std::move(close))
    {
        search_.setTextToShowWhenEmpty("Search", kDim);
        search_.onTextChange = [this] { refresh(); };
        search_.onReturnKey = [this] { loadSelected(); };
        addAndMakeVisible(search_);

        list_.setModel(this);
        list_.setRowHeight(22);
        list_.setColour(juce::ListBox::backgroundColourId, kBack);
        addAndMakeVisible(list_);

        load_.setButtonText("Load");
        load_.onClick = [this] { loadSelected(); };
        rescan_.setButtonText("Rescan");
        rescan_.onClick = [this] { proc_.sharedHost().startScan(false); };
        retrySkipped_.setButtonText("Try skipped again");
        retrySkipped_.onClick = [this] { proc_.sharedHost().startScan(true); };
        remove_.setButtonText("Remove plug-in");
        remove_.onClick = [this] {
            proc_.unload();
            close_();
        };
        close_button_.setButtonText("Close");
        close_button_.onClick = [this] { close_(); };
        for (auto* b : { &load_, &rescan_, &retrySkipped_, &remove_, &close_button_ }) addAndMakeVisible(b);

        auto& host = proc_.sharedHost();
        host.reload();
        if (!listFile().existsAsFile()) host.startScan(false);   // the first time on this computer
        refresh();
        startTimerHz(4);
    }

    ~Chooser() override { list_.setModel(nullptr); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(kBack);
        g.setColour(error_.isNotEmpty() ? kWarn : kDim);
        g.setFont(juce::FontOptions(13.0f));
        g.drawFittedText(statusText(), statusArea_, juce::Justification::centredLeft, 2);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(12, 10);
        search_.setBounds(r.removeFromTop(26));
        r.removeFromTop(8);
        auto buttons = r.removeFromBottom(26);
        close_button_.setBounds(buttons.removeFromRight(70));
        buttons.removeFromRight(6);
        load_.setBounds(buttons.removeFromRight(70));
        rescan_.setBounds(buttons.removeFromLeft(80));
        buttons.removeFromLeft(6);
        retrySkipped_.setBounds(buttons.removeFromLeft(130));
        buttons.removeFromLeft(6);
        remove_.setBounds(buttons.removeFromLeft(120));
        r.removeFromBottom(6);
        statusArea_ = r.removeFromBottom(34);
        list_.setBounds(r);
    }

private:
    juce::String statusText() const
    {
        if (error_.isNotEmpty()) return error_;
        const auto& host = proc_.sharedHost();
        if (host.scanning()) {
            const juce::String now = host.scanCurrent();
            return "Scanning plug-ins (" + juce::String(juce::roundToInt(host.scanProgress() * 100.0f)) + " %)"
                   + (now.isEmpty() ? juce::String() : ": " + now);
        }
        if (host.scanOutcome().isNotEmpty()) return host.scanOutcome();
        const int skipped = host.list.getBlacklistedFiles().size();
        return juce::String(shown_.size()) + " plug-ins"
               + (skipped > 0 ? ", " + juce::String(skipped) + " skipped (crashed or did not answer while scanned)"
                              : juce::String());
    }

    void refresh()
    {
        const juce::StringArray words = juce::StringArray::fromTokens(search_.getText().toLowerCase(), true);
        shown_.clear();
        for (const auto& d : proc_.sharedHost().list.getTypes()) {
            if (!listable(d)) continue;
            const juce::String hay = (d.name + " " + d.manufacturerName + " " + d.pluginFormatName).toLowerCase();
            bool all = true;
            for (const auto& w : words) all = all && hay.contains(w);
            if (all) shown_.add(d);
        }
        std::sort(shown_.begin(), shown_.end(), [](const auto& a, const auto& b) {
            const int m = a.manufacturerName.compareIgnoreCase(b.manufacturerName);
            if (m != 0) return m < 0;
            const int n = a.name.compareIgnoreCase(b.name);
            return n != 0 ? n < 0 : a.pluginFormatName < b.pluginFormatName;
        });
        list_.updateContent();
        if (list_.getSelectedRow() < 0 && !shown_.isEmpty()) list_.selectRow(0);
        repaint();
    }

    void loadSelected()
    {
        const int row = list_.getSelectedRow();
        if (row < 0 || row >= shown_.size()) return;
        juce::String error;
        if (proc_.load(shown_.getReference(row), error)) {
            close_();   // deletes this
            return;
        }
        error_ = error;
        repaint();
    }

    int getNumRows() override { return shown_.size(); }

    void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= shown_.size()) return;
        const auto& d = shown_.getReference(row);
        if (selected) g.fillAll(kBar.brighter(0.25f));
        g.setFont(juce::FontOptions(14.0f));
        g.setColour(kText);
        g.drawText(d.name, 8, 0, w - 200, h, juce::Justification::centredLeft);
        g.setColour(kDim);
        g.drawText(d.manufacturerName + "  " + (d.pluginFormatName == "AudioUnit" ? "AU" : d.pluginFormatName), w - 200, 0,
                   192, h, juce::Justification::centredRight);
    }

    void listBoxItemDoubleClicked(int, const juce::MouseEvent&) override { loadSelected(); }
    void returnKeyPressed(int) override { loadSelected(); }
    void selectedRowsChanged(int) override
    {
        error_.clear();
        repaint();
    }

    void timerCallback() override
    {
        const bool now = proc_.sharedHost().scanning();
        if (now || now != wasScanning_) refresh();   // while it scans, and once when it is done
        wasScanning_ = now;
        rescan_.setEnabled(!now);
        retrySkipped_.setEnabled(!now && !proc_.sharedHost().list.getBlacklistedFiles().isEmpty());
        remove_.setEnabled(proc_.hosted() != nullptr || proc_.isMissing());
    }

    Processor& proc_;
    std::function<void()> close_;
    juce::TextEditor search_;
    juce::ListBox list_;
    juce::TextButton load_, rescan_, retrySkipped_, remove_, close_button_;
    juce::Array<juce::PluginDescription> shown_;
    juce::Rectangle<int> statusArea_;
    juce::String error_;
    bool wasScanning_ = false;
};

// ── the window ──────────────────────────────────────────────────────────────

Editor::Editor(Processor& p) : juce::AudioProcessorEditor(p), proc_(p)
{
    pluginButton_.onClick = [this] { showChooser(chooser_ == nullptr); };
    addAndMakeVisible(pluginButton_);
    retryButton_.setButtonText("Try again");
    retryButton_.onClick = [this] {
        if (!proc_.retryMissing()) repaint();
    };
    addChildComponent(retryButton_);
    hostedChanged();
    startTimerHz(4);
}

Editor::~Editor()
{
    stopTimer();
    chooser_.reset();
    hostedWillChange();
}

void Editor::hostedWillChange()
{
    if (hostedEditor_ != nullptr) {
        hostedEditor_->removeComponentListener(this);
        hostedEditor_.reset();
    }
}

void Editor::hostedChanged()
{
    hostedWillChange();
    if (auto* h = proc_.hosted()) {
        juce::AudioProcessorEditor* e = h->createEditorAndMakeActive();
        if (e == nullptr) e = new juce::GenericAudioProcessorEditor(*h);
        hostedEditor_.reset(e);
        addChildComponent(*hostedEditor_);
        hostedEditor_->setVisible(chooser_ == nullptr);
        hostedEditor_->addComponentListener(this);
    }
    const juce::String name = proc_.hostedName();
    pluginButton_.setButtonText((name.isNotEmpty() ? name : juce::String("Choose a plug-in")) + juce::String::fromUTF8(" \xE2\x96\xBE"));
    retryButton_.setVisible(proc_.isMissing());
    fitSize_();
    repaint();
}

void Editor::showChooser(bool show)
{
    if (show) {
        // Closed later, not from inside the chooser's own button (MSVC needs the
        // SafePointer made out here, not as an init-capture in the nested lambda).
        const juce::Component::SafePointer<Editor> safe(this);
        chooser_ = std::make_unique<Chooser>(proc_, [safe] {
            juce::MessageManager::callAsync([safe] {
                if (safe != nullptr) safe->showChooser(false);
            });
        });
        addAndMakeVisible(*chooser_);
    } else {
        chooser_.reset();
    }
    if (hostedEditor_ != nullptr) hostedEditor_->setVisible(chooser_ == nullptr);
    fitSize_();
}

void Editor::fitSize_()
{
    int w = kMinWidth, h = kBarHeight + kEmptyHeight;
    if (hostedEditor_ != nullptr) {
        w = juce::jmax(kMinWidth, hostedEditor_->getWidth());
        h = kBarHeight + hostedEditor_->getHeight();
        setResizable(hostedEditor_->isResizable(), false);
    } else {
        setResizable(false, false);
    }
    if (chooser_ != nullptr) h = juce::jmax(h, kBarHeight + kChooserHeight);
    const juce::ScopedValueSetter<bool> guard(sizing_, true);
    if (getWidth() != w || getHeight() != h) setSize(w, h);
    else resized();
}

void Editor::componentMovedOrResized(juce::Component& c, bool, bool wasResized)
{
    // The hosted plug-in's window changed its size: follow it.
    if (wasResized && !sizing_ && &c == hostedEditor_.get()) fitSize_();
}

void Editor::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop(kBarHeight);
    pluginButton_.setBounds(bar.removeFromRight(260).reduced(8, 7));
    if (chooser_ != nullptr) chooser_->setBounds(r);
    if (hostedEditor_ != nullptr) {
        if (!sizing_ && hostedEditor_->isResizable()) {
            // The user resized ORC Link's window: the plug-in's follows.
            const juce::ScopedValueSetter<bool> guard(sizing_, true);
            hostedEditor_->setSize(r.getWidth(), r.getHeight());
        }
        hostedEditor_->setTopLeftPosition(r.getX() + juce::jmax(0, (r.getWidth() - hostedEditor_->getWidth()) / 2),
                                          r.getY());
    }
    retryButton_.setBounds(18, getHeight() - 44, 110, 26);
}

void Editor::timerCallback()
{
    repaint(0, 0, getWidth(), kBarHeight);
    if (hostedEditor_ == nullptr && chooser_ == nullptr) repaint();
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
    const bool selected = proc_.hub().isSelected(proc_.id());
    g.fillAll(kBack);

    // The bar: name, ORC, whether the UC1 works this instance.
    auto bar = getLocalBounds().removeFromTop(kBarHeight);
    g.setColour(kBar);
    g.fillRect(bar);
    bar.removeFromRight(260);
    bar.reduce(12, 0);
    g.setColour(kText);
    g.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    g.drawText(JucePlugin_Name, bar.removeFromLeft(110), juce::Justification::centredLeft);
    g.setFont(juce::FontOptions(12.0f));
    g.setColour(st.state == Hub::State::Connected ? (selected ? kOn : kDim) : kWarn);
    g.drawFittedText(juce::String::fromUTF8(orcLine(st).c_str())
                         + (st.state == Hub::State::Connected ? (selected ? "\nThe UC1 works this instance" : "\nThe UC1 works another instance")
                                                              : ""),
                     bar, juce::Justification::centredLeft, 2);

    if (hostedEditor_ != nullptr || chooser_ != nullptr) return;

    // Without a plug-in: what stage 1 showed, and what to do.
    std::string track;
    std::optional<std::uint32_t> argb;
    for (const Instance& i : proc_.hub().instances())
        if (i.id == proc_.id()) { track = i.track; argb = i.argb; }

    auto r = getLocalBounds().withTrimmedTop(kBarHeight).reduced(18, 14);
    g.setColour(kDim);
    g.setFont(juce::FontOptions(13.0f));
    g.drawText(kPart == Part::bc ? "Bus compressor on the UC1" : "Channel strip on the UC1", r.removeFromTop(18),
               juce::Justification::centredLeft);
    r.removeFromTop(10);
    auto row = [&](const juce::String& text, juce::Colour c) {
        g.setColour(c);
        g.drawText(text, r.removeFromTop(22), juce::Justification::centredLeft);
    };
    g.setFont(juce::FontOptions(15.0f));
    if (st.state == Hub::State::Connected && st.mode == Hub::Mode::Local)
        row("Older ORC: CHANNEL picks among this DAW's ORC Links", kDim);
    row("Host: " + juce::String::fromUTF8(proc_.host().c_str()), kText);
    auto trackRow = r.removeFromTop(22);
    if (argb) {
        g.setColour(juce::Colour(*argb).withAlpha(1.0f));
        g.fillRoundedRectangle(trackRow.removeFromLeft(14).toFloat().reduced(0, 4), 2.0f);
        trackRow.removeFromLeft(8);
    }
    g.setColour(kText);
    g.drawText("Track: " + (track.empty() ? juce::String("(the host does not say)") : juce::String::fromUTF8(track.c_str())),
               trackRow, juce::Justification::centredLeft);
    r.removeFromTop(16);
    if (proc_.isMissing()) {
        g.setColour(kWarn);
        g.drawFittedText(proc_.missingText() + "\nThe audio passes through unprocessed. Saving the project keeps the plug-in "
                                               "and its settings.",
                         r.removeFromTop(60), juce::Justification::topLeft, 3);
    } else {
        row("No plug-in loaded.", kDim);
    }
}

} // namespace orclink
