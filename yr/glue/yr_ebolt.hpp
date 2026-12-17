// SPDX-License-Identifier: GPL-3.0-or-later
// The EBolt extension (Phobos batch B6): one weapon's Bolt.Color1-3,
// Bolt.Disable1-3 and Bolt.Arcs, and the per-bolt values the draw seam reads.
// Pure C++ (no game headers), host-tested by tests/yr_ebolt_test.cpp; the host
// keeps it in a side table keyed by the EBolt pointer.
#pragma once

#include <string>

#include "yr_ext.hpp"

namespace yr_ext {

// The strands the engine draws (its stack of segments is eight deep).
constexpr int kEboltStrands = 3;
constexpr int kEboltMaxArcs = 8;

struct EBoltExtData {
    bool has_color[kEboltStrands] = {false, false, false};   // Bolt.ColorN given
    int red[kEboltStrands] = {0, 0, 0};
    int green[kEboltStrands] = {0, 0, 0};
    int blue[kEboltStrands] = {0, 0, 0};
    bool disable[kEboltStrands] = {false, false, false};     // Bolt.DisableN
    int arcs = kEboltMaxArcs;                                // Bolt.Arcs
};

inline void load_ebolt_ext(IniSource const &ini, std::string const &section, EBoltExtData &out)
{
    out = EBoltExtData{};
    for (int i = 0; i < kEboltStrands; ++i) {
        std::string n = std::to_string(i + 1);
        out.has_color[i] = parse_rgb(ini.read(section, "Bolt.Color" + n), &out.red[i], &out.green[i], &out.blue[i]);
        out.disable[i] = parse_bool(ini.read(section, "Bolt.Disable" + n), false);
    }
    out.arcs = parse_int(ini.read(section, "Bolt.Arcs"), kEboltMaxArcs);
    // The engine's segment stack holds eight: a larger count would overflow it
    // (an upstream bug we do not reproduce).
    if (out.arcs < 0) out.arcs = 0;
    if (out.arcs > kEboltMaxArcs) out.arcs = kEboltMaxArcs;
}

// Whether one strand is drawn (its Bolt.DisableN is off).
inline bool ebolt_drawn(EBoltExtData const &data, int strand)
{
    return strand >= 0 && strand < kEboltStrands && !data.disable[strand];
}

// The strand's colour components when the weapon names them; false keeps the
// engine's own palette index for that strand.
inline bool ebolt_color(EBoltExtData const &data, int strand, int *red, int *green, int *blue)
{
    if (strand < 0 || strand >= kEboltStrands || !data.has_color[strand]) return false;
    if (red) *red = data.red[strand];
    if (green) *green = data.green[strand];
    if (blue) *blue = data.blue[strand];
    return true;
}

}  // namespace yr_ext
