// SPDX-License-Identifier: GPL-3.0-or-later
// The warhead side of the armor extensions (batch B5): each warhead's damage
// multipliers by armor type, index-aligned with the armor registry so a custom
// armor type gets its [Warhead] Versus.<name> value. The engine's own entries
// stay in WarheadTypeClass::Modifier; only the extension's are kept here.
// Pure C++ (no game headers), host-tested by tests/yr_warhead_test.cpp.
#pragma once

#include <string>
#include <vector>

#include "yr_ext.hpp"
#include "yr_ext_registry.hpp"

namespace yr_ext {

// One warhead's multipliers by armor index; a missing entry is the neutral 1.0.
struct VersusTable {
    std::vector<double> values;
    double at(int armor) const
    {
        return armor >= 0 && armor < (int)values.size() ? values[armor] : 1.0;
    }
    void set(int armor, double value)
    {
        if (armor < 0) return;
        if ((size_t)armor >= values.size()) values.resize(armor + 1, 1.0);
        values[armor] = value;
    }
    bool empty() const { return values.empty(); }
};

// The three targeting flags a versus value carries when the engine (or a layer
// that only stores the value) has to derive them: the game's own thresholds,
// as Antares's Verses parser derives them (PLANTOMODS M1). Ares exposes explicit
// Versus.<armour>.ForceFire/.Retaliate/.PassiveAcquire flags; with Ares enabled
// the shared seam uses those instead.
struct VersusFlags {
    bool force_fire = true;
    bool retaliate = true;
    bool passive_acquire = true;
};

inline VersusFlags versus_flags(double value)
{
    VersusFlags flags;
    flags.force_fire = value != 0.0;
    flags.retaliate = value > 0.01;
    flags.passive_acquire = value > 0.02;
    return flags;
}

// Reads [<warhead>] Versus.<armor>=<value> for every armor type of the registry
// ("50%" is the fraction 0.5, as Promotable reads it) into the table, which is
// resized to the registry first (so each armor has its neutral entry).
inline void load_versus(IniSource const &ini, std::string const &section, VersusTable &table)
{
    Enumerable<ArmorType> const &armor = registries().armor_types;
    table.values.assign(armor.size(), 1.0);
    for (size_t i = 0; i < armor.size(); ++i) {
        std::string text = ini.read(section, "Versus." + armor.at(i).name);
        if (text.empty()) continue;
        bool percent = text.back() == '%';
        if (percent) text.pop_back();
        double value = parse_double(text, table.values[i]);
        table.set((int)i, percent ? value / 100.0 : value);
    }
}

}  // namespace yr_ext
