#include "plugin/Processor.h"
#include "plugin/Editor.h"

#include "core/OrcSettings.h"
#include "core/State.h"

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

constexpr double kFadeSeconds = 0.010;   // bypass without the plug-in's own bypass

const juce::AudioChannelSet& monoSet()
{
    static const auto s = juce::AudioChannelSet::mono();
    return s;
}
const juce::AudioChannelSet& stereoSet()
{
    static const auto s = juce::AudioChannelSet::stereo();
    return s;
}

int enabledChannels(const juce::AudioProcessor& p, bool input, int bus)
{
    if (bus >= p.getBusCount(input)) return 0;
    const auto* b = p.getBus(input, bus);
    return b != nullptr && b->isEnabled() ? b->getNumberOfChannels() : 0;
}

} // namespace

SharedHub::SharedHub() : host(hostName()), hub(hubConfig(host)) {}

// ── the plug-in list, once per binary per process ───────────────────────────

namespace {
std::shared_ptr<bool>& sharedHostAlive()
{
    static std::shared_ptr<bool> a;
    return a;
}
} // namespace

SharedHost::SharedHost()
{
    juce::addDefaultFormatsToManager(formats);
    sharedHostAlive() = std::make_shared<bool>(true);
    reload();
}

SharedHost::~SharedHost()
{
    scan_.reset();   // stops the scan
    sharedHostAlive().reset();
}

void SharedHost::reload()
{
    if (scanning()) return;   // the scan writes into the list
    const juce::File f = listFile();
    if (!f.existsAsFile() || f.getLastModificationTime() == loadedTime_) return;
    if (loadList(list, f)) loadedTime_ = f.getLastModificationTime();
}

void SharedHost::startScan(bool retrySkipped)
{
    if (scanning()) return;
    if (retrySkipped) list.clearBlacklistedFiles();
    outcome_.clear();
    std::weak_ptr<bool> alive = sharedHostAlive();
    scan_ = std::make_unique<ScanThread>(formats, list, listFile(), [this, alive] {
        juce::MessageManager::callAsync([this, alive] {
            if (alive.expired()) return;
            if (scan_ != nullptr) outcome_ = scan_->outcome();
            const juce::File f = listFile();
            if (f.existsAsFile()) loadedTime_ = f.getLastModificationTime();
        });
    });
    scan_->startThread(juce::Thread::Priority::low);
}

bool SharedHost::scanning() const
{
    return scan_ != nullptr && scan_->isThreadRunning();
}

float SharedHost::scanProgress() const { return scan_ != nullptr ? scan_->progress() : 0.0f; }
juce::String SharedHost::scanCurrent() const { return scan_ != nullptr ? scan_->current() : juce::String(); }
juce::String SharedHost::scanOutcome() const { return outcome_; }

// ── the hosted plug-in ──────────────────────────────────────────────────────

struct Processor::Hosted : juce::AudioProcessorParameter::Listener, juce::AudioProcessorListener {
    // loadedFrom: the description the plug-in was loaded with, and is saved with. Not
    // the instance's own: on Linux that names the .so inside the bundle, which JUCE's
    // VST3 format does not load again (host_check showed it, 18.12.2026).
    Hosted(Processor& o, std::unique_ptr<juce::AudioPluginInstance> inst, const juce::PluginDescription& loadedFrom)
        : owner(o), p(std::move(inst)), desc(loadedFrom)
    {
        for (auto* prm : p->getParameters()) params.push_back(prm);
        bypass = p->getBypassParameter();
        map = PoolMap::make(static_cast<int>(params.size()), bypass != nullptr ? bypass->getParameterIndex() : -1);
        for (size_t i = 0; i < params.size(); ++i)
            if (map.slotOfParam[i] >= 0) params[i]->addListener(this);
        p->addListener(this);
    }

    ~Hosted() override
    {
        p->removeListener(this);
        for (size_t i = 0; i < params.size(); ++i)
            if (map.slotOfParam[i] >= 0) params[i]->removeListener(this);
    }

    PoolParam* slot(int index) const
    {
        if (!live.load() || index < 0 || index >= static_cast<int>(map.slotOfParam.size())) return nullptr;
        const int k = map.slotOfParam[static_cast<size_t>(index)];
        return k >= 0 ? owner.pool_[static_cast<size_t>(k)] : nullptr;
    }

    // The plug-in's own window moved a parameter: the DAW sees it (and records it).
    void parameterValueChanged(int index, float v) override
    {
        if (auto* s = slot(index)) s->fromHosted(v);
    }
    void parameterGestureChanged(int index, bool starting) override
    {
        if (auto* s = slot(index)) starting ? s->beginChangeGesture() : s->endChangeGesture();
    }

    void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& d) override
    {
        if (!live.load()) return;
        if (d.latencyChanged) owner.latencyChanged_ = true;
        if (d.parameterInfoChanged) owner.infoChanged_ = true;
        owner.triggerAsyncUpdate();
    }

    Processor& owner;
    std::unique_ptr<juce::AudioPluginInstance> p;
    juce::PluginDescription desc;
    std::vector<juce::AudioProcessorParameter*> params;
    juce::AudioProcessorParameter* bypass = nullptr;   // the plug-in's own
    PoolMap map;
    std::atomic<bool> live { false };   // swapped in: its callbacks count
    int inMain = 0, inSc = 0, outMain = 0;
    int channels = 0;                   // its buffer: max(all inputs, all outputs)
    bool monoViaStereo = false;         // no mono layout: runs in stereo on a mono track
};

namespace {
struct BypassWatch : juce::AudioProcessorParameter::Listener {
    std::function<void()> changed;
    void parameterValueChanged(int, float) override { changed(); }
    void parameterGestureChanged(int, bool) override {}
};
} // namespace

Processor::Processor()
    : juce::AudioProcessor(BusesProperties()
                               .withInput("Input", juce::AudioChannelSet::stereo(), true)
                               .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                               .withInput("Sidechain", juce::AudioChannelSet::stereo(), false))
{
    for (int k = 0; k < kPoolSize; ++k) {
        auto* pp = new PoolParam(k, anyDirty_);
        pool_[static_cast<size_t>(k)] = pp;
        addParameter(pp);
    }
    bypass_ = new juce::AudioParameterBool(juce::ParameterID("bypass", 1), "Bypass", false);
    addParameter(bypass_);

    auto watch = std::make_unique<BypassWatch>();
    watch->changed = [this] {
        bypassChanged_ = true;
        triggerAsyncUpdate();
    };
    bypass_->addListener(watch.get());
    bypassWatch_ = std::move(watch);

    id_ = hub().addInstance(kPart);
}

Processor::~Processor()
{
    *alive_ = false;
    alive_.reset();
    cancelPendingUpdate();
    bypass_->removeListener(bypassWatch_.get());
    {
        const juce::ScopedLock sl(stateLock_);
        const juce::SpinLock::ScopedLockType l(procLock_);
        hosted_.reset();
    }
    hub().removeInstance(id_);
}

// ── layout ──────────────────────────────────────────────────────────────────

bool Processor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.outputBuses.size() != 1 || layouts.inputBuses.isEmpty() || layouts.inputBuses.size() > 2) return false;
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out || (out != monoSet() && out != stereoSet())) return false;
    if (layouts.inputBuses.size() == 2) {
        const auto sc = layouts.getChannelSet(true, 1);
        if (!sc.isDisabled() && sc != monoSet() && sc != stereoSet()) return false;
    }
    return true;
}

bool Processor::configure_(Hosted& h)
{
    auto& p = *h.p;
    p.releaseResources();
    const int ourMain = getMainBusNumInputChannels() == 1 ? 1 : 2;
    const int ourSc = enabledChannels(*this, true, 1);

    // The plug-in's main buses to ours; its sidechain (second input) to ours, or off.
    auto tryLayout = [&](const juce::AudioChannelSet& main, bool touchExtras) {
        BusesLayout l = p.getBusesLayout();
        if (l.inputBuses.isEmpty() || l.outputBuses.isEmpty()) return false;
        l.inputBuses.getReference(0) = main;
        l.outputBuses.getReference(0) = main;
        if (touchExtras) {
            for (int i = 2; i < l.inputBuses.size(); ++i) l.inputBuses.getReference(i) = juce::AudioChannelSet::disabled();
            for (int i = 1; i < l.outputBuses.size(); ++i) l.outputBuses.getReference(i) = juce::AudioChannelSet::disabled();
        }
        if (l.inputBuses.size() < 2) return p.setBusesLayout(l);
        const juce::AudioChannelSet want =
            ourSc == 1 ? monoSet() : ourSc == 2 ? stereoSet() : juce::AudioChannelSet::disabled();
        l.inputBuses.getReference(1) = want;
        if (p.setBusesLayout(l)) return true;
        if (!want.isDisabled()) {
            l.inputBuses.getReference(1) = want == monoSet() ? stereoSet() : monoSet();
            if (p.setBusesLayout(l)) return true;
        }
        // Its sidechain cannot be what ours is: leave it as the plug-in has it.
        l.inputBuses.getReference(1) = p.getBusesLayout().inputBuses[1];
        return p.setBusesLayout(l);
    };

    const juce::AudioChannelSet& main = ourMain == 1 ? monoSet() : stereoSet();
    bool ok = tryLayout(main, true) || tryLayout(main, false);
    h.monoViaStereo = false;
    if (!ok && ourMain == 1) {
        ok = tryLayout(stereoSet(), true) || tryLayout(stereoSet(), false);
        h.monoViaStereo = ok;
    }
    if (!ok) return false;

    h.inMain = enabledChannels(p, true, 0);
    h.outMain = enabledChannels(p, false, 0);
    h.inSc = enabledChannels(p, true, 1);
    h.channels = juce::jmax(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    if (h.outMain == 0) return false;
    p.setRateAndBufferSizeDetails(rate_, block_);
    p.setNonRealtime(isNonRealtime());
    p.prepareToPlay(rate_, block_);
    return true;
}

// Under procLock_: the buffers for the current plug-in, block size and latency.
static void sizeBuffers(juce::AudioBuffer<float>& work, juce::AudioBuffer<float>& dry, juce::AudioBuffer<float>& ring,
                        int& ringPos, const juce::AudioPluginInstance* p, int block, int latency)
{
    const int ch = p != nullptr ? juce::jmax(2, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()) : 2;
    work.setSize(ch, block, false, true, true);
    dry.setSize(2, block, false, true, true);
    ring.setSize(2, juce::nextPowerOfTwo(latency + 1), false, true, true);
    ring.clear();
    ringPos = 0;
}

void Processor::prepareToPlay(double sampleRate, int maxBlock)
{
    rate_ = sampleRate;
    block_ = juce::jmax(1, maxBlock);
    const juce::SpinLock::ScopedLockType l(procLock_);
    if (hosted_ != nullptr && !configure_(*hosted_)) {
        // The new layout does not suit the plug-in: it stays, but is passed by.
        hosted_->live = false;
    }
    sizeBuffers(work_, dry_, ring_, ringPos_, hosted_ != nullptr ? hosted_->p.get() : nullptr, block_, latency_);
    mix_ = bypass_->get() ? 0.0f : 1.0f;
}

void Processor::releaseResources()
{
    const juce::SpinLock::ScopedLockType l(procLock_);
    if (hosted_ != nullptr) hosted_->p->releaseResources();
}

void Processor::reset()
{
    // AU hosts may call this from the audio thread: never wait for a switch.
    const juce::SpinLock::ScopedTryLockType l(procLock_);
    if (!l.isLocked()) return;
    if (hosted_ != nullptr) hosted_->p->reset();
    ring_.clear();
}

// ── audio ───────────────────────────────────────────────────────────────────

void Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nMain = juce::jmin(getMainBusNumOutputChannels(), buffer.getNumChannels());
    const int scFirst = getMainBusNumInputChannels();
    const int scCh = juce::jmin(enabledChannels(*this, true, 1), buffer.getNumChannels() - scFirst);

    const juce::SpinLock::ScopedTryLockType tl(procLock_);
    if (!tl.isLocked()) return;   // a plug-in is being switched: this block passes unchanged
    Hosted* h = hosted_ != nullptr && hosted_->live.load() ? hosted_.get() : nullptr;
    if (h == nullptr && latency_ == 0) return;   // empty: unchanged

    if (h != nullptr && anyDirty_.exchange(false))
        for (int k = 0; k < kPoolSize; ++k) {
            float v = 0.0f;
            if (!pool_[static_cast<size_t>(k)]->takeDirty(v)) continue;
            const int i = h->map.paramOfSlot[static_cast<size_t>(k)];
            if (i >= 0) h->params[static_cast<size_t>(i)]->setValue(v);
        }

    // Bypass is always ORC Link's own: a fade to the input, delayed by the latency.
    // A plug-in's own bypass may drop its latency (JUCE's default does), and the track
    // would jump. The plug-in keeps running, so it has no stale audio when it is back.
    const bool byp = bypass_->get();
    if (h != nullptr) {
        h->p->setPlayHead(getPlayHead());
        // The DAW sets offline rendering on the audio thread, every block (JUCE's VST3
        // wrapper process()): passed on here, under the lock already held.
        if (h->p->isNonRealtime() != isNonRealtime()) h->p->setNonRealtime(isNonRealtime());
    }

    const float target = byp ? 0.0f : 1.0f;
    const float step = static_cast<float>(1.0 / (kFadeSeconds * rate_));
    const int mask = ring_.getNumSamples() - 1;

    for (int start = 0; start < n; start += block_) {
        const int len = juce::jmin(block_, n - start);

        // The dry path: the input, delayed by the reported latency.
        for (int c = 0; c < nMain && c < 2; ++c) {
            const float* in = buffer.getReadPointer(c, start);
            float* d = dry_.getWritePointer(c);
            if (latency_ == 0) {
                juce::FloatVectorOperations::copy(d, in, len);
                continue;
            }
            float* r = ring_.getWritePointer(c);
            for (int i = 0; i < len; ++i) {
                r[(ringPos_ + i) & mask] = in[i];
                d[i] = r[(ringPos_ + i - latency_) & mask];
            }
        }
        if (latency_ > 0) ringPos_ = (ringPos_ + len) & mask;

        if (h == nullptr) {   // missing plug-in: dry, in time
            for (int c = 0; c < nMain && c < 2; ++c) buffer.copyFrom(c, start, dry_, c, 0, len);
            continue;
        }

        {
            for (int c = 0; c < work_.getNumChannels(); ++c) work_.clear(c, 0, len);
            for (int c = 0; c < h->inMain; ++c) {
                const int src = h->monoViaStereo ? 0 : c;
                if (src < nMain) work_.copyFrom(c, 0, buffer, src, start, len);
            }
            for (int c = 0; c < h->inSc && scCh > 0; ++c)
                work_.copyFrom(h->inMain + c, 0, buffer, scFirst + juce::jmin(c, scCh - 1), start, len);
            juce::AudioBuffer<float> view(work_.getArrayOfWritePointers(), juce::jmin(h->channels, work_.getNumChannels()), len);
            midi_.clear();
            h->p->processBlock(view, midi_);
        }

        float m = mix_;
        for (int c = 0; c < nMain; ++c) {
            float* o = buffer.getWritePointer(c, start);
            const float* wet = work_.getReadPointer(juce::jmin(h->monoViaStereo ? 0 : c, h->outMain - 1));
            const float* d = dry_.getReadPointer(juce::jmin(c, 1));
            m = mix_;
            for (int i = 0; i < len; ++i) {
                m = m < target ? juce::jmin(target, m + step) : juce::jmax(target, m - step);
                // Exactly the plug-in's or the dry signal outside a fade.
                o[i] = m <= 0.0f ? d[i] : m >= 1.0f ? wet[i] : d[i] + m * (wet[i] - d[i]);
            }
        }
        mix_ = m;
    }
}

// ── loading ─────────────────────────────────────────────────────────────────

bool Processor::load(const juce::PluginDescription& d, juce::String& error)
{
    auto inst = sharedHost_->formats.createPluginInstance(d, rate_, block_, error);
    if (inst == nullptr) {
        if (error.isEmpty()) error = d.name + " could not be loaded.";
        return false;
    }
    auto h = std::make_unique<Hosted>(*this, std::move(inst), d);
    if (!configure_(*h)) {
        error = d.name + " runs neither in mono nor in stereo.";
        return false;
    }
    missing_.reset();
    swapIn_(std::move(h));
    return true;
}

void Processor::unload()
{
    missing_.reset();
    swapIn_(nullptr);
}

bool Processor::restore_(const juce::XmlElement& hostedXml, juce::String& error)
{
    juce::PluginDescription d;
    const auto* descXml = state::descriptionOf(hostedXml);
    std::unique_ptr<juce::AudioPluginInstance> inst;
    juce::PluginDescription used = d;
    if (descXml != nullptr && d.loadFromXml(*descXml)) {
        used = d;
        inst = sharedHost_->formats.createPluginInstance(d, rate_, block_, error);
        if (inst == nullptr) {
            // Installed somewhere else since: the same plug-in by its ID in the list.
            sharedHost_->reload();
            for (const auto& t : sharedHost_->list.getTypes()) {
                if (t.pluginFormatName != d.pluginFormatName || t.uniqueId != d.uniqueId || t.name != d.name
                    || t.fileOrIdentifier == d.fileOrIdentifier)
                    continue;
                inst = sharedHost_->formats.createPluginInstance(t, rate_, block_, error);
                if (inst != nullptr) {
                    used = t;
                    break;
                }
            }
        }
    }
    std::unique_ptr<Hosted> h;
    if (inst != nullptr) {
        h = std::make_unique<Hosted>(*this, std::move(inst), used);
        if (!configure_(*h)) h.reset();
    }
    if (h == nullptr) {
        missing_ = std::make_unique<juce::XmlElement>(hostedXml);
        swapIn_(nullptr);
        return false;
    }
    const juce::MemoryBlock blob = state::pluginStateOf(hostedXml);
    if (blob.getSize() > 0) h->p->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    missing_.reset();
    swapIn_(std::move(h));
    return true;
}

bool Processor::retryMissing()
{
    if (missing_ == nullptr) return false;
    const juce::XmlElement copy(*missing_);
    juce::String error;
    return restore_(copy, error);
}

void Processor::swapIn_(std::unique_ptr<Hosted> h)
{
    auto* editor = dynamic_cast<Editor*>(getActiveEditor());
    if (editor != nullptr) editor->hostedWillChange();

    const int latency = h != nullptr ? h->p->getLatencySamples() : missing_ != nullptr ? state::latencyOf(*missing_) : 0;
    std::unique_ptr<Hosted> old;
    {
        const juce::ScopedLock sl(stateLock_);
        const juce::SpinLock::ScopedLockType l(procLock_);
        old = std::move(hosted_);
        hosted_ = std::move(h);
        latency_ = latency;
        sizeBuffers(work_, dry_, ring_, ringPos_, hosted_ != nullptr ? hosted_->p.get() : nullptr, block_, latency_);
        mix_ = bypass_->get() ? 0.0f : 1.0f;
        if (hosted_ != nullptr) hosted_->live = true;
    }
    old.reset();   // its window went first (hostedWillChange)

    tail_ = hosted_ != nullptr ? hosted_->p->getTailLengthSeconds() : 0.0;
    bindPool_();
    setLatencySamples(latency);
    tellHub_();
    if (editor != nullptr) editor->hostedChanged();
}

void Processor::setLatency_(int samples)
{
    {
        const juce::SpinLock::ScopedLockType l(procLock_);
        latency_ = juce::jmax(0, samples);
        sizeBuffers(work_, dry_, ring_, ringPos_, hosted_ != nullptr ? hosted_->p.get() : nullptr, block_, latency_);
    }
    setLatencySamples(latency_);
}

void Processor::bindPool_()
{
    for (int k = 0; k < kPoolSize; ++k) {
        juce::AudioProcessorParameter* p = nullptr;
        if (hosted_ != nullptr)
            if (const int i = hosted_->map.paramOfSlot[static_cast<size_t>(k)]; i >= 0)
                p = hosted_->params[static_cast<size_t>(i)];
        pool_[static_cast<size_t>(k)]->bind(p);
    }
    updateHostDisplay(ChangeDetails().withParameterInfoChanged(true));
}

void Processor::tellHub_()
{
    std::string name;
    if (hosted_ != nullptr) name = hosted_->p->getName().toStdString();
    else if (missing_ != nullptr) name = (state::nameOf(*missing_) + " (missing)").toStdString();
    hub().setPlugin(id_, name);
    hub().setBypass(id_, bypass_->get());
}

void Processor::handleAsyncUpdate()
{
    if (latencyChanged_.exchange(false) && hosted_ != nullptr) {
        setLatency_(hosted_->p->getLatencySamples());
        tail_ = hosted_->p->getTailLengthSeconds();
    }
    if (infoChanged_.exchange(false)) bindPool_();
    if (bypassChanged_.exchange(false)) hub().setBypass(id_, bypass_->get());
}

juce::AudioPluginInstance* Processor::hosted() const
{
    return hosted_ != nullptr ? hosted_->p.get() : nullptr;
}

juce::String Processor::hostedName() const
{
    return hosted_ != nullptr ? hosted_->p->getName() : juce::String();
}

juce::String Processor::missingText() const
{
    if (missing_ == nullptr) return {};
    const juce::String maker = state::makerOf(*missing_);
    return state::nameOf(*missing_) + (maker.isEmpty() ? juce::String() : " by " + maker) + " is not installed.";
}

// ── window, state, track ────────────────────────────────────────────────────

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor(*this);
}

std::unique_ptr<juce::XmlElement> Processor::hostedXml_() const
{
    if (hosted_ != nullptr) {
        juce::MemoryBlock blob;
        hosted_->p->getStateInformation(blob);
        const auto desc = hosted_->desc.createXml();
        return state::hosted(*desc, blob, hosted_->desc.name, hosted_->desc.manufacturerName, latency_);
    }
    if (missing_ != nullptr) return std::make_unique<juce::XmlElement>(*missing_);
    return nullptr;
}

void Processor::getStateInformation(juce::MemoryBlock& dest)
{
    const juce::ScopedLock sl(stateLock_);
    const auto hx = hostedXml_();
    const auto x = state::make(bypass_->get(), hx.get());
    copyXmlToBinary(*x, dest);
}

void Processor::setStateInformation(const void* data, int size)
{
    auto parsed = state::parse(getXmlFromBinary(data, size).get());
    if (parsed.version == 0) return;
    *bypass_ = parsed.bypass;
    std::shared_ptr<juce::XmlElement> hx(parsed.hosted.release());
    auto apply = [this, hx] {
        juce::String error;
        if (hx != nullptr) restore_(*hx, error);
        else unload();
    };
    if (juce::MessageManager::existsAndIsCurrentThread()) {
        apply();
        return;
    }
    // Plug-ins are loaded on the message thread.
    std::weak_ptr<bool> alive = alive_;
    juce::MessageManager::callAsync([alive, apply] {
        if (const auto a = alive.lock(); a && *a) apply();
    });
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
