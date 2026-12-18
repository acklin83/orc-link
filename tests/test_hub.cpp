// The hub against a fake ORC over real TCP on 127.0.0.1: hello, the instance list
// (plan 4.2), the strip after ssel, an ORC that refuses, an ORC that goes away and
// comes back, and an ORC from before plan 4.2 (the hub keeps the list itself).
#include "Check.h"
#include "core/Hub.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <deque>
#include <mutex>
#include <vector>

using namespace orclink;
using namespace orclink::test;

namespace {

// ── a fake ORC: accepts one connection at a time, keeps every line it gets ──
class FakeOrc : private juce::Thread {
public:
    FakeOrc() : juce::Thread("fake ORC")
    {
        listener_.createListener(0, "127.0.0.1");
        port_ = listener_.getBoundPort();
        startThread();
    }
    ~FakeOrc() override
    {
        signalThreadShouldExit();
        stopThread(3000);
    }
    int port() const { return port_; }
    int accepts() const { return accepts_.load(); }
    bool connected() const { return connected_.load(); }

    void send(const std::string& line)
    {
        std::lock_guard<std::mutex> lk(mx_);
        out_.push_back(line + "\n");
    }
    void hangUp() { hangUp_.store(true); }

    std::vector<juce::var> lines(const std::string& ev = {}) const
    {
        std::lock_guard<std::mutex> lk(mx_);
        std::vector<juce::var> v;
        for (const std::string& l : got_) {
            juce::var o = juce::JSON::parse(juce::String(l));
            if (ev.empty() || o.getProperty("ev", {}).toString().toStdString() == ev) v.push_back(o);
        }
        return v;
    }
    std::vector<std::string> raw() const
    {
        std::lock_guard<std::mutex> lk(mx_);
        return got_;
    }
    void forget()
    {
        std::lock_guard<std::mutex> lk(mx_);
        got_.clear();
    }

private:
    void run() override
    {
        std::string buf;
        char tmp[4096];
        while (!threadShouldExit()) {
            if (!conn_) {
                if (listener_.waitUntilReady(true, 20) != 1) continue;
                conn_.reset(listener_.waitForNextConnection());
                if (conn_) { ++accepts_; connected_.store(true); buf.clear(); }
                continue;
            }
            std::deque<std::string> out;
            {
                std::lock_guard<std::mutex> lk(mx_);
                out.swap(out_);
            }
            for (const std::string& l : out) conn_->write(l.data(), static_cast<int>(l.size()));
            // After the lines sent before it, as ORC sends its error and then closes.
            if (hangUp_.exchange(false)) { close_(); continue; }
            const int r = conn_->waitUntilReady(true, 10);
            if (r < 0) { close_(); continue; }
            if (r == 0) continue;
            const int n = conn_->read(tmp, sizeof tmp, false);
            if (n <= 0) { close_(); continue; }
            buf.append(tmp, static_cast<size_t>(n));
            for (size_t nl; (nl = buf.find('\n')) != std::string::npos;) {
                std::lock_guard<std::mutex> lk(mx_);
                got_.push_back(buf.substr(0, nl));
                buf.erase(0, nl + 1);
            }
        }
        close_();
    }
    void close_()
    {
        if (conn_) conn_->close();
        conn_.reset();
        connected_.store(false);
        std::lock_guard<std::mutex> lk(mx_);
        out_.clear();
    }

    juce::StreamingSocket listener_;
    std::unique_ptr<juce::StreamingSocket> conn_;
    int port_ = 0;
    std::atomic<int> accepts_{0};
    std::atomic<bool> connected_{false};
    std::atomic<bool> hangUp_{false};
    mutable std::mutex mx_;
    std::deque<std::string> out_;
    std::vector<std::string> got_;
};

template <typename F>
bool waitFor(F pred, int ms = 3000)
{
    const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(ms);
    while (juce::Time::getMillisecondCounter() < end) {
        if (pred()) return true;
        juce::Thread::sleep(5);
    }
    return pred();
}

std::string s(const juce::var& o, const char* k) { return o.getProperty(k, {}).toString().toStdString(); }

Hub::Config configFor(const FakeOrc& orc)
{
    Hub::Config c;
    const int port = orc.port();
    c.port = [port] { return port; };
    c.host = "Test DAW";
    c.version = "9.9";
    c.pid = 4711;
    c.token = "hub1";
    c.retryMs = 100;
    c.refusedRetryMs = 300;
    return c;
}

const char* kHelloBack = "{\"ev\":\"hello\",\"app\":\"ORC\",\"proto\":1,\"slot\":2,\"first\":0,\"count\":8}";

// ── ORC with the instance list (plan 4.2) ──
void orcList()
{
    std::printf("-- ORC with the instance list\n");
    FakeOrc orc;
    Hub hub(configFor(orc));
    const std::string a = hub.addInstance(Part::cs);
    const std::string b = hub.addInstance(Part::cs);
    const std::string c = hub.addInstance(Part::bc);

    check(waitFor([&] { return !orc.lines("hello").empty(); }), "hello arrives");
    const auto hello = orc.lines("hello");
    if (!hello.empty()) {
        const juce::var h = hello.front();
        check(static_cast<int>(h.getProperty("proto", {})) == 1, "hello: proto 1");
        check(s(h, "host") == "Test DAW" && s(h, "daw") == "Test DAW", "hello: host and daw");
        check(static_cast<int>(h.getProperty("pid", {})) == 4711, "hello: pid");
        check(s(h, "group") == "Test DAW:4711", "hello: group = host:pid");
        check(s(h, "join") == "auto", "hello: join auto");
        const juce::var owns = h.getProperty("owns", {});
        check(owns.isArray() && owns.size() == 1 && owns[0].toString() == "strip", "hello: owns strip only");
    }
    check(orc.lines("inst").empty(), "nothing but hello before ORC answers");
    check(hub.status().state == Hub::State::Connecting, "status: connecting until the answer");

    orc.send(kHelloBack);
    check(waitFor([&] { return orc.lines("inst").size() == 3; }), "three inst lines after ORC's hello");
    check(hub.status().state == Hub::State::Connected && hub.status().slot == 2, "status: connected, slot 2");
    check(hub.status().mode == Hub::Mode::OrcList, "mode: ORC's list");
    {
        const auto inst = orc.lines("inst");
        check(inst.size() == 3 && s(inst[0], "id") == a && s(inst[0], "part") == "cs" && s(inst[2], "part") == "bc",
              "inst: ids and parts in order");
    }
    check(orc.lines("strip").empty(), "no strip before ORC selects");

    orc.send("{\"ev\":\"ssel\",\"part\":\"cs\",\"id\":\"" + b + "\"}");
    check(waitFor([&] { return orc.lines("strip").size() == 1; }), "ssel: the strip of the selected one");
    if (const auto st = orc.lines("strip"); st.size() == 1) {
        check(s(st[0], "part") == "cs" && s(st[0], "plugin") == "No plug-in", "strip: part and plug-in");
        check(static_cast<int>(st[0].getProperty("n", {})) == 2, "strip: n = its place in the part");
        check(static_cast<bool>(st[0].getProperty("bypass", {})) == false, "strip: not bypassed");
    }
    check(hub.isSelected(b) && !hub.isSelected(a), "isSelected follows ssel");

    orc.forget();
    hub.setTrack(b, "Lead Vox \xC3\xA4", 0xFFFF8000u);
    check(waitFor([&] { return orc.lines("inst").size() == 1 && orc.lines("strip").size() == 1; }),
          "track change: inst again and, being selected, the strip");
    if (const auto in = orc.lines("inst"); in.size() == 1)
        check(s(in[0], "track") == "Lead Vox \xC3\xA4" && s(in[0], "rgb") == "FF8000", "inst: track and colour");
    {
        bool ascii = true;
        for (const std::string& l : orc.raw())
            for (char ch : l) ascii = ascii && static_cast<unsigned char>(ch) < 0x80;
        check(ascii, "every byte on the wire is ASCII");
    }

    orc.forget();
    hub.setPlugin(b, "Pro-Q 3");
    check(waitFor([&] { return orc.lines("inst").size() == 1 && orc.lines("strip").size() == 1; }),
          "plug-in loaded: inst again and, being selected, the strip");
    if (const auto in = orc.lines("inst"); in.size() == 1) check(s(in[0], "plugin") == "Pro-Q 3", "inst: plug-in name");
    if (const auto st = orc.lines("strip"); st.size() == 1) check(s(st[0], "plugin") == "Pro-Q 3", "strip: plug-in name");

    orc.forget();
    hub.setBypass(b, true);
    check(waitFor([&] { return orc.lines("strip").size() == 1; }), "bypass: the strip again");
    if (const auto st = orc.lines("strip"); st.size() == 1)
        check(static_cast<bool>(st[0].getProperty("bypass", {})), "strip: bypassed");
    check(orc.lines("inst").empty(), "bypass: no inst line");
    orc.forget();
    hub.setBypass(b, true);
    hub.setPlugin(b, "Pro-Q 3");
    juce::Thread::sleep(100);
    check(orc.raw().empty(), "the same plug-in and bypass again: nothing sent");

    orc.forget();
    hub.setTrack(a, "Kick", std::nullopt);
    check(waitFor([&] { return orc.lines("inst").size() == 1; }), "track of an unselected one: inst only");
    juce::Thread::sleep(100);
    check(orc.lines("strip").empty(), "... and no strip");

    orc.forget();
    hub.setTrack(a, "Kick", std::nullopt);
    juce::Thread::sleep(100);
    check(orc.raw().empty(), "the same track again: nothing sent");

    orc.send("{\"ev\":\"ssel\",\"part\":\"cs\",\"id\":\"otherhub.4\"}");
    check(waitFor([&] { return !hub.isSelected(b); }), "ssel of another hub's instance: none of ours selected");
    juce::Thread::sleep(100);
    check(orc.lines("strip").empty(), "... and no strip from us");

    // ORC hands the part back to us, then takes it away with an empty id (Q4).
    orc.send("{\"ev\":\"ssel\",\"part\":\"cs\",\"id\":\"" + a + "\"}");
    check(waitFor([&] { return hub.isSelected(a) && orc.lines("strip").size() == 1; }), "ssel back: selected, strip sent");
    orc.send("{\"ev\":\"ssel\",\"part\":\"cs\",\"id\":\"\"}");
    check(waitFor([&] { return !hub.isSelected(a); }), "ssel with id \"\": no longer ours");
    orc.forget();

    hub.removeInstance(c);
    check(waitFor([&] { return orc.lines("inst").size() == 1; }), "remove: an inst line");
    if (const auto in = orc.lines("inst"); in.size() == 1)
        check(s(in[0], "id") == c && static_cast<bool>(in[0].getProperty("gone", {})), "... with gone true");

    // ORC goes away and comes back.
    orc.forget();
    orc.hangUp();
    check(waitFor([&] { return hub.status().state != Hub::State::Connected; }), "ORC hangs up: not connected");
    check(waitFor([&] { return orc.accepts() == 2 && !orc.lines("hello").empty(); }), "the hub comes back with hello");
    orc.send(kHelloBack);
    check(waitFor([&] { return orc.lines("inst").size() == 2; }), "... and the two instances left");
    check(hub.status().connects == 2, "two hellos answered");
}

// ── ORC refuses ──
void refused()
{
    std::printf("-- ORC refuses\n");
    FakeOrc orc;
    Hub hub(configFor(orc));
    hub.addInstance(Part::cs);
    check(waitFor([&] { return !orc.lines("hello").empty(); }), "hello arrives");
    orc.send("{\"ev\":\"error\",\"msg\":\"all three DAW slots are taken\"}");
    orc.hangUp();
    check(waitFor([&] { return hub.status().state == Hub::State::Refused; }), "status: refused");
    check(hub.status().message == "all three DAW slots are taken", "status: ORC's words");
    check(waitFor([&] { return orc.accepts() == 2; }, 2000), "tries again later");
}

// ── no ORC at all ──
void noOrc()
{
    std::printf("-- no ORC\n");
    int port = 0;
    {
        juce::StreamingSocket probe;
        probe.createListener(0, "127.0.0.1");
        port = probe.getBoundPort();
    }   // closed: nothing listens there now
    Hub::Config c;
    c.port = [port] { return port; };
    c.retryMs = 100;
    Hub hub(c);
    hub.addInstance(Part::cs);
    check(waitFor([&] { return hub.status().state == Hub::State::NotRunning; }), "status: not running");
    check(hub.status().port == port, "status: the port it tried");
}

// ── an ORC from before plan 4.2 ──
void oldOrc()
{
    std::printf("-- ORC without the instance list\n");
    FakeOrc orc;
    Hub hub(configFor(orc));
    const std::string a = hub.addInstance(Part::cs);
    const std::string b = hub.addInstance(Part::cs);
    const std::string c = hub.addInstance(Part::bc);
    check(waitFor([&] { return !orc.lines("hello").empty(); }), "hello arrives");
    orc.send(kHelloBack);
    check(waitFor([&] { return orc.lines("inst").size() == 3; }), "inst lines");
    orc.forget();
    for (int i = 0; i < 3; ++i) orc.send("{\"ev\":\"error\",\"msg\":\"unknown ev: inst\"}");
    check(waitFor([&] { return orc.lines("strip").size() == 2; }), "the hub selects the first of each part itself");
    check(waitFor([&] { return hub.status().mode == Hub::Mode::Local; }), "mode: local");
    check(hub.isSelected(a) && hub.isSelected(c) && !hub.isSelected(b), "first cs and first bc selected");
    check(hub.status().message.empty(), "the inst errors are not shown as errors");

    orc.forget();
    orc.send("{\"ev\":\"spick\",\"part\":\"cs\",\"d\":1}");
    check(waitFor([&] { return orc.lines("strip").size() == 1; }), "spick +1: a strip");
    check(hub.isSelected(b), "... of the next one");
    if (const auto st = orc.lines("strip"); st.size() == 1)
        check(static_cast<int>(st[0].getProperty("n", {})) == 2, "... number 2");

    orc.forget();
    orc.send("{\"ev\":\"spick\",\"part\":\"cs\",\"d\":1}");
    check(waitFor([&] { return orc.lines("strip").size() == 1; }) && hub.isSelected(a),
          "spick past the end: round to the first, as ORC steps");

    orc.forget();
    orc.send("{\"ev\":\"spick\",\"part\":\"bc\",\"d\":1}");
    juce::Thread::sleep(150);
    check(orc.lines("strip").empty() && hub.isSelected(c), "spick with one instance: stays, nothing sent");

    orc.send("{\"ev\":\"spick\",\"part\":\"cs\",\"d\":-1}");
    check(waitFor([&] { return hub.isSelected(b); }), "spick -1 from the first: the last");

    const std::string d = hub.addInstance(Part::cs);
    juce::Thread::sleep(100);
    check(orc.lines("inst").empty(), "local mode: no inst for a new instance");

    orc.forget();
    hub.removeInstance(b);
    check(waitFor([&] { return orc.lines("strip").size() == 1; }) && hub.isSelected(d),
          "removing the selected one selects the next");

    orc.forget();
    hub.removeInstance(c);
    check(waitFor([&] { return orc.lines("strip").size() == 1; }), "removing the last bc ...");
    if (const auto st = orc.lines("strip"); st.size() == 1)
        check(s(st[0], "part") == "bc" && static_cast<bool>(st[0].getProperty("none", {})), "... sends strip none");
}

// ── the hub goes: the connection closes, so ORC frees the slot ──
void hubGoes()
{
    std::printf("-- the last instance goes\n");
    FakeOrc orc;
    {
        Hub hub(configFor(orc));
        hub.addInstance(Part::cs);
        check(waitFor([&] { return orc.connected(); }), "connected");
    }
    check(waitFor([&] { return !orc.connected(); }), "hub destroyed: ORC sees the connection close");
}

// ── a delayed first connect (hosts scanning plug-ins) ──
void firstDelay()
{
    std::printf("-- first connect waits\n");
    FakeOrc orc;
    Hub::Config c = configFor(orc);
    c.firstConnectDelayMs = 600;
    Hub hub(c);
    hub.addInstance(Part::cs);
    juce::Thread::sleep(300);
    check(orc.accepts() == 0, "no connection within the delay");
    check(waitFor([&] { return orc.accepts() == 1; }, 2000), "connects after it");
}

} // namespace

int main()
{
    orcList();
    refused();
    noOrc();
    oldOrc();
    hubGoes();
    firstDelay();
    return finish();
}
