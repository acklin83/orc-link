#pragma once
//
// The parameter pool (plan stage 2, section 7). A plug-in's parameter list is fixed
// when the DAW loads it, so ORC Link shows kPoolSize parameters of its own; slot k
// stands for the hosted plug-in's k-th parameter, its bypass left out. The IDs
// p001 ... p512 never change after the first release, or saved automation is lost.

#include <string>
#include <vector>

namespace orclink {

inline constexpr int kPoolSize = 512;   // Frank 18.12.2026

inline std::string poolId(int slot)   // 0-based slot → "p001"
{
    std::string n = std::to_string(slot + 1);
    return "p" + std::string(n.size() < 3 ? 3 - n.size() : 0, '0') + n;
}

struct PoolMap {
    std::vector<int> paramOfSlot;   // kPoolSize entries; -1 = slot unused
    std::vector<int> slotOfParam;   // one per hosted parameter; -1 = not in the pool

    // numParams: the hosted plug-in's parameters; bypassIndex: its bypass, or -1.
    static PoolMap make(int numParams, int bypassIndex, int size = kPoolSize)
    {
        PoolMap m;
        m.paramOfSlot.assign(static_cast<size_t>(size), -1);
        m.slotOfParam.assign(static_cast<size_t>(numParams > 0 ? numParams : 0), -1);
        int slot = 0;
        for (int i = 0; i < numParams && slot < size; ++i) {
            if (i == bypassIndex) continue;
            m.paramOfSlot[static_cast<size_t>(slot)] = i;
            m.slotOfParam[static_cast<size_t>(i)] = slot;
            ++slot;
        }
        return m;
    }
};

} // namespace orclink
