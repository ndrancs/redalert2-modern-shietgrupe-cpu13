// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

// The YR units use the Win32 SDK shim. Keep the clock and logging on the port side.
namespace ra2perf {
enum Phase { MapLoad, ShapeLoad, VoxelLoad, RleDecode, Logic, LogicScenario, LogicTeams,
    LogicEffects, LogicObjects, LogicMap, LogicHouses, Render, Upload, Present, Count };
void enable(bool on);
void report();
uint64_t begin();
void end(Phase phase, uint64_t start);
struct Scope {
    Phase phase;
    uint64_t start;
    explicit Scope(Phase p) : phase(p), start(begin()) {}
    ~Scope() { if (start) end(phase, start); }
};
}
