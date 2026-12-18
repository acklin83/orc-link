#pragma once
//
// The ORC Link instances of one hub (one plug-in binary in one process), in the
// order they were created, and which one the UC1 works per part. Plain data: the
// hub holds the lock.
//
// JUCE passes no track index to a plug-in (TrackProperties has name and colour
// only), so the order is the order of insertion until the instance order of plan
// stage 5.

#include "core/Protocol.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace orclink {

struct Instance {
    std::string id;
    Part part = Part::cs;
    std::string track;
    std::optional<std::uint32_t> argb;
    std::string plugin;   // the hosted plug-in's name; empty when none is loaded
    bool bypass = false;  // ORC Link's bypass parameter
};

class Instances {
public:
    explicit Instances(std::string token) : token_(std::move(token)) {}

    // A new instance; its id is "<token>.<n>", never reused within this hub.
    const Instance& add(Part part);
    bool remove(const std::string& id);
    Instance* find(const std::string& id);
    const std::vector<Instance>& all() const { return list_; }

    // 1-based place among the instances of its part; 0 when not here.
    int numberOf(const std::string& id) const;

    // The selected instance of a part; "" = none (or one of another hub).
    const std::string& selected(Part p) const { return sel_[index(p)]; }
    void select(Part p, const std::string& id) { sel_[index(p)] = id; }

    // The instance `delta` places on from `from` within a part, clamped at the ends
    // (or round, as ORC steps its own list); the first of the part when `from` is not
    // one of it, "" when the part is empty.
    std::string step(Part p, const std::string& from, int delta, bool round = false) const;
    std::string first(Part p) const { return step(p, {}, 0); }

private:
    static int index(Part p) { return p == Part::bc ? 1 : 0; }
    std::string token_;
    long long next_ = 1;
    std::vector<Instance> list_;
    std::string sel_[2];
};

} // namespace orclink
