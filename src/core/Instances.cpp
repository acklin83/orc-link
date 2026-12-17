#include "core/Instances.h"

#include <algorithm>

namespace orclink {

const Instance& Instances::add(Part part)
{
    Instance i;
    i.id = token_ + "." + std::to_string(next_++);
    i.part = part;
    list_.push_back(std::move(i));
    return list_.back();
}

bool Instances::remove(const std::string& id)
{
    const auto it = std::find_if(list_.begin(), list_.end(), [&](const Instance& i) { return i.id == id; });
    if (it == list_.end()) return false;
    const Part p = it->part;
    list_.erase(it);
    if (sel_[index(p)] == id) sel_[index(p)].clear();
    return true;
}

Instance* Instances::find(const std::string& id)
{
    for (Instance& i : list_)
        if (i.id == id) return &i;
    return nullptr;
}

int Instances::numberOf(const std::string& id) const
{
    int n = 0;
    const auto it = std::find_if(list_.begin(), list_.end(), [&](const Instance& i) { return i.id == id; });
    if (it == list_.end()) return 0;
    for (auto k = list_.begin(); k != list_.end(); ++k) {
        if (k->part != it->part) continue;
        ++n;
        if (k == it) return n;
    }
    return 0;
}

std::string Instances::step(Part p, const std::string& from, int delta, bool round) const
{
    std::vector<const Instance*> part;
    for (const Instance& i : list_)
        if (i.part == p) part.push_back(&i);
    if (part.empty()) return {};
    int at = -1;
    for (int k = 0; k < static_cast<int>(part.size()); ++k)
        if (part[static_cast<size_t>(k)]->id == from) at = k;
    if (at < 0) return part.front()->id;
    const int n = static_cast<int>(part.size());
    const int to = round ? ((at + delta) % n + n) % n : std::clamp(at + delta, 0, n - 1);
    return part[static_cast<size_t>(to)]->id;
}

} // namespace orclink
