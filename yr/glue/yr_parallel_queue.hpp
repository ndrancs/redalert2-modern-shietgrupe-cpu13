// SPDX-License-Identifier: GPL-3.0-or-later
// Parallel AI production queues (Phobos Ext/House + Ext/Building/Hooks.Production):
// the factory building each house is producing from, one slot per category, so a
// second factory of the same kind can be recognised instead of silently reusing
// the first. The queue behaviour itself is the engine's; this is the bookkeeping
// the Phobos hooks keep. Pure C++ (no game headers), host-tested by
// tests/yr_parallel_queue_test.cpp.
#pragma once

namespace yr_ext {

// The factory categories, in Phobos's order: Building, Vehicle, Navy, Infantry,
// Aircraft.
enum FactoryCategory {
    FactoryCategory_Building = 0,
    FactoryCategory_Vehicle = 1,
    FactoryCategory_Navy = 2,
    FactoryCategory_Infantry = 3,
    FactoryCategory_Aircraft = 4,
    FactoryCategory_Count = 5,
};

struct ParallelSlots {
    void *factory[FactoryCategory_Count] = {};
};

// Claims the category's slot: true when it was empty and is now this factory,
// false when another factory already holds it (the caller then decides, from
// the rules, whether to skip).
inline bool claim(ParallelSlots &slots, int category, void *factory)
{
    if (category < 0 || category >= FactoryCategory_Count || !factory) return false;
    if (slots.factory[category] == factory) return true;
    if (slots.factory[category]) return false;
    slots.factory[category] = factory;
    return true;
}

// Clears the category's slot only when it is this factory (Phobos's
// `if (pHouseExt->Factory_XType == pFactory) ... = nullptr`).
inline bool clear(ParallelSlots &slots, int category, void *factory)
{
    if (category < 0 || category >= FactoryCategory_Count || !factory) return false;
    if (slots.factory[category] != factory) return false;
    slots.factory[category] = nullptr;
    return true;
}

// A factory can be destroyed before the product-exit hook clears its slot.
// Remove its pointer from every category so allocator reuse cannot make a
// later building appear to own the old factory's queue.
inline bool clear_factory(ParallelSlots &slots, void *factory)
{
    if (!factory) return false;
    bool removed = false;
    for (int i = 0; i < FactoryCategory_Count; ++i) {
        if (slots.factory[i] == factory) {
            slots.factory[i] = nullptr;
            removed = true;
        }
    }
    return removed;
}

inline bool empty(ParallelSlots const &slots)
{
    for (int i = 0; i < FactoryCategory_Count; ++i)
        if (slots.factory[i]) return false;
    return true;
}

}  // namespace yr_ext
