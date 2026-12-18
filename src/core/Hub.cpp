#include "core/Hub.h"

namespace orclink {

namespace {

std::string randomToken()
{
    // A UUID's first 8 hex digits: two hubs in one process (ORC Link and ORC Link Bus)
    // start in the same millisecond, so nothing seeded from the time.
    return juce::Uuid().toString().substring(0, 8).toStdString();
}

constexpr const char* kNoPlugin = "No plug-in";

} // namespace

std::string Hub::groupFor(const std::string& host, long long pid)
{
    return (host.empty() ? std::string("DAW") : host) + ":" + std::to_string(pid);
}

Hub::Hub(Config cfg)
    : juce::Thread("ORC Link hub"),
      cfg_(std::move(cfg)),
      inst_(cfg_.token.empty() ? randomToken() : cfg_.token)
{
    nextTry_ = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(cfg_.firstConnectDelayMs);
    startThread();
}

Hub::~Hub()
{
    signalThreadShouldExit();
    stopThread(3000);
}

// ── the instances (message thread) ──────────────────────────────────────────

std::string Hub::addInstance(Part part)
{
    std::lock_guard<std::mutex> lk(mx_);
    const Instance& i = inst_.add(part);
    const std::string id = i.id;
    if (ready_) {
        if (st_.mode == Mode::OrcList) send_(instLine({ part, id, i.track, i.plugin, i.argb, std::nullopt }));
        else if (inst_.selected(part).empty()) localSelect_(part);
    }
    return id;
}

void Hub::removeInstance(const std::string& id)
{
    std::lock_guard<std::mutex> lk(mx_);
    const Instance* i = inst_.find(id);
    if (!i) return;
    const Part p = i->part;
    const bool wasSelected = inst_.selected(p) == id;
    // The neighbour, for the local list: the next one, or the one before at the end.
    std::string next = inst_.step(p, id, 1);
    if (next == id) next = inst_.step(p, id, -1);
    if (next == id) next.clear();
    inst_.remove(id);
    if (!ready_) return;
    if (st_.mode == Mode::OrcList) {
        send_(instGoneLine(p, id));
    } else if (wasSelected) {
        inst_.select(p, next);
        if (next.empty()) send_(stripNoneLine(p));
        else sendStrip_(p);
    }
}

void Hub::setTrack(const std::string& id, const std::string& name, std::optional<std::uint32_t> argb)
{
    std::lock_guard<std::mutex> lk(mx_);
    Instance* i = inst_.find(id);
    if (!i || (i->track == name && i->argb == argb)) return;
    i->track = name;
    i->argb = argb;
    if (!ready_) return;
    if (st_.mode == Mode::OrcList) send_(instLine({ i->part, i->id, i->track, i->plugin, i->argb, std::nullopt }));
    if (inst_.selected(i->part) == id) sendStrip_(i->part);
}

void Hub::setPlugin(const std::string& id, const std::string& name)
{
    std::lock_guard<std::mutex> lk(mx_);
    Instance* i = inst_.find(id);
    if (!i || i->plugin == name) return;
    i->plugin = name;
    if (!ready_) return;
    if (st_.mode == Mode::OrcList) send_(instLine({ i->part, i->id, i->track, i->plugin, i->argb, std::nullopt }));
    if (inst_.selected(i->part) == id) sendStrip_(i->part);
}

void Hub::setBypass(const std::string& id, bool bypass)
{
    std::lock_guard<std::mutex> lk(mx_);
    Instance* i = inst_.find(id);
    if (!i || i->bypass == bypass) return;
    i->bypass = bypass;
    if (ready_ && inst_.selected(i->part) == id) sendStrip_(i->part);
}

Hub::Status Hub::status() const
{
    std::lock_guard<std::mutex> lk(mx_);
    return st_;
}

bool Hub::isSelected(const std::string& id) const
{
    std::lock_guard<std::mutex> lk(mx_);
    for (const Instance& i : inst_.all())
        if (i.id == id) return ready_ && inst_.selected(i.part) == id;
    return false;
}

std::vector<Instance> Hub::instances() const
{
    std::lock_guard<std::mutex> lk(mx_);
    return inst_.all();
}

// ── lines out (under mx_) ───────────────────────────────────────────────────

void Hub::send_(std::string line)
{
    if (!ready_) return;
    // A stuck ORC must not grow the host without end: the oldest go.
    if (out_.size() >= 4096) out_.pop_front();
    out_.push_back(std::move(line) + "\n");
}

void Hub::sendStrip_(Part p)
{
    const std::string& id = inst_.selected(p);
    Instance* i = inst_.find(id);
    if (!i) return;
    StripInfo s;
    s.part = p;
    s.track = i->track;
    s.plugin = i->plugin.empty() ? kNoPlugin : i->plugin;
    s.argb = i->argb;
    s.number = inst_.numberOf(id);
    s.bypass = i->bypass;
    send_(stripLine(s));
}

void Hub::sendAll_()
{
    for (const Instance& i : inst_.all())
        send_(instLine({ i.part, i.id, i.track, i.plugin, i.argb, std::nullopt }));
}

void Hub::localSelect_(Part p)
{
    inst_.select(p, inst_.first(p));
    if (!inst_.selected(p).empty()) sendStrip_(p);
}

// ── the thread ──────────────────────────────────────────────────────────────

void Hub::run()
{
    char buf[4096];
    while (!threadShouldExit()) {
        if (!sock_) {
            if (juce::Time::getMillisecondCounter() < nextTry_) { wait(50); continue; }
            if (!connect_()) continue;
        }

        // Lines waiting to go out.
        std::deque<std::string> lines;
        {
            std::lock_guard<std::mutex> lk(mx_);
            lines.swap(out_);
        }
        bool ok = true;
        for (const std::string& l : lines)
            if (!(ok = writeAll_(l))) break;
        if (!ok) { drop_("write failed"); continue; }

        const int r = sock_->waitUntilReady(true, 20);
        if (r < 0) { drop_("socket error"); continue; }
        if (r == 0) continue;
        const int n = sock_->read(buf, static_cast<int>(sizeof buf), false);
        if (n <= 0) { drop_("closed"); continue; }
        inbuf_.append(buf, static_cast<size_t>(n));
        for (size_t nl; (nl = inbuf_.find('\n')) != std::string::npos;) {
            std::string line = inbuf_.substr(0, nl);
            inbuf_.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) handle_(line);
        }
        if (inbuf_.size() > 1u << 20) drop_("line too long");
    }
    if (sock_) sock_->close();
    sock_.reset();
}

bool Hub::connect_()
{
    const int port = cfg_.port ? cfg_.port() : kDefaultPort;
    {
        std::lock_guard<std::mutex> lk(mx_);
        st_.port = port;
    }
    auto s = std::make_unique<juce::StreamingSocket>();
    if (!s->connect("127.0.0.1", port, cfg_.connectTimeoutMs)) {
        std::lock_guard<std::mutex> lk(mx_);
        st_.state = State::NotRunning;
        st_.slot = 0;
        nextTry_ = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(cfg_.retryMs);
        return false;
    }
    sock_ = std::move(s);
    inbuf_.clear();
    {
        std::lock_guard<std::mutex> lk(mx_);
        refused_.clear();
        ready_ = false;
        out_.clear();
        st_.state = State::Connecting;
        st_.mode = Mode::OrcList;   // each connection starts so: ORC may have been updated
    }
    const std::string hello = helloLine({ cfg_.host, cfg_.version, cfg_.pid, groupFor(cfg_.host, cfg_.pid) });
    if (!writeAll_(hello + "\n")) { drop_("write failed"); return false; }
    return true;
}

void Hub::drop_(const char* /*why*/)
{
    if (sock_) sock_->close();
    sock_.reset();
    inbuf_.clear();
    std::lock_guard<std::mutex> lk(mx_);
    ready_ = false;
    out_.clear();
    inst_.select(Part::cs, {});
    inst_.select(Part::bc, {});
    st_.slot = 0;
    const bool refused = !refused_.empty();
    st_.state = refused ? State::Refused : State::NotRunning;
    if (refused) st_.message = refused_;
    nextTry_ = juce::Time::getMillisecondCounter()
             + static_cast<juce::uint32>(refused ? cfg_.refusedRetryMs : cfg_.retryMs);
}

bool Hub::writeAll_(const std::string& data)
{
    const char* p = data.data();
    int left = static_cast<int>(data.size());
    while (left > 0) {
        if (sock_->waitUntilReady(false, 1000) != 1) return false;
        const int n = sock_->write(p, left);
        if (n <= 0) return false;
        p += n;
        left -= n;
    }
    return true;
}

void Hub::handle_(const std::string& line)
{
    const Incoming in = parseLine(line);
    using K = Incoming::Kind;
    std::lock_guard<std::mutex> lk(mx_);
    switch (in.kind) {
        case K::Hello:
            ready_ = true;
            st_.state = State::Connected;
            st_.slot = in.slot;
            st_.message.clear();
            ++st_.connects;
            sendAll_();
            return;
        case K::Error:
            if (!ready_) { refused_ = in.msg; return; }   // ORC closes after it
            if (in.msg.rfind("unknown ev: inst", 0) == 0) {
                // One per inst line sent; the first one decides.
                if (st_.mode == Mode::Local) return;
                // An ORC before plan 4.2: the hub keeps the list itself.
                st_.mode = Mode::Local;
                localSelect_(Part::cs);
                localSelect_(Part::bc);
                return;
            }
            st_.message = in.msg;
            return;
        case K::Ssel: {
            if (!in.part) return;
            const Instance* i = inst_.find(in.id);
            if (i && i->part == *in.part) {
                inst_.select(*in.part, in.id);
                sendStrip_(*in.part);
            } else {
                // Another hub's instance, or none: ORC shows that one (plan 4.2).
                inst_.select(*in.part, {});
            }
            return;
        }
        case K::Spick: {
            if (!in.part || st_.mode != Mode::Local) return;
            // Round, as ORC steps its own list (DawBridge.cpp stripPick).
            const std::string to = inst_.step(*in.part, inst_.selected(*in.part), in.delta > 0 ? 1 : -1, true);
            if (to.empty() || to == inst_.selected(*in.part)) return;
            inst_.select(*in.part, to);
            sendStrip_(*in.part);
            return;
        }
        case K::Sturn:
        case K::Spress:
            // The hosted plug-in's parameters: stage 4.
            return;
        case K::Pong:
        case K::Other:
        case K::Invalid:
            return;
    }
}

} // namespace orclink
