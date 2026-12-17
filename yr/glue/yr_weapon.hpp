// SPDX-License-Identifier: GPL-3.0-or-later
// The weapon extensions (Phobos batch B5): the per-weapon data our seams read -
// laser thickness and single colour, burst delays, OmniFire turning, and the
// ExtraWarheads picker. Pure C++ (no game headers), host-tested by
// tests/yr_weapon_test.cpp; yr_ext_host.cpp parses and stores it.
#pragma once

#include <cstdlib>
#include <string>
#include <vector>

#include "yr_ext.hpp"

namespace yr_ext {

struct WeaponExtData {
    int laser_thickness = -1;             // LaserThickness (-1: the engine's own)
    bool single_color = false;            // IsSingleColor
    std::vector<int> burst_delays;        // Burst.Delays; -1 keeps the engine's logic for that shot
    bool omni_turn = false;               // OmniFire.TurnToTarget
    std::vector<std::string> extra_warheads;     // ExtraWarheads
    std::vector<int> extra_damage;               // ExtraWarheads.DamageOverrides
    std::vector<double> extra_chances;           // ExtraWarheads.DetonationChances (0..1)
    std::vector<double> extra_rolls;             // ExtraWarheads.RollChances (0..1)
    std::vector<std::vector<int>> extra_weights; // ExtraWarheads.RandomWeightsN
    std::vector<bool> extra_full;                // ExtraWarheads.FullDetonation
};

// A value at index, else the last listed, else fallback (Phobos's vector reads).
template <typename T>
T at_or_last(std::vector<T> const &list, int index, T fallback)
{
    if (list.empty()) return fallback;
    if (index >= 0 && index < (int)list.size()) return list[(size_t)index];
    return list.back();
}

// The burst delay of one shot (Phobos's WeaponTypeExt::GetBurstDelay): the
// first shot has none (0), later ones the list's value (the last one repeats),
// and -1 when the list is empty or names -1 - the engine's own logic then.
inline int burst_delay(std::vector<int> const &delays, int burst_index)
{
    if (burst_index <= 0) return 0;
    if (delays.empty()) return -1;
    return at_or_last(delays, burst_index - 1, -1);
}

// One ExtraWarheads decision: which listed warhead (-1: none), the damage to
// apply and whether a full detonation was asked for.
struct ExtraWarhead {
    int index = -1;
    int damage = 0;
    bool full = true;
};

// Picks the warhead to detonate after the main one, drawing from `dice` (the
// engine's random values in [0,1), in order) exactly as Phobos does: without
// weights each listed warhead is tried in order against its detonation chance;
// with weights each roll first has its own chance, then one of the weighted
// entries is chosen with the same dice value, then its detonation chance is
// drawn. `weapon_damage` is the fallback damage.
inline ExtraWarhead pick_extra_warhead(WeaponExtData const &data, int weapon_damage, std::vector<double> dice)
{
    ExtraWarhead out;
    size_t next = 0;
    auto draw = [&]() { return next < dice.size() ? dice[next++] : 0.0; };
    if (data.extra_warheads.empty()) return out;
    if (!data.extra_weights.empty()) {
        int rolls = data.extra_rolls.empty() ? 1 : (int)data.extra_rolls.size();
        for (int i = 0; i < rolls; ++i) {
            double roll = draw();
            if (!data.extra_rolls.empty() && roll > data.extra_rolls[(size_t)i]) continue;
            std::vector<int> const &weights = at_or_last(data.extra_weights, i, std::vector<int>());
            int chosen = 0;
            if (!weights.empty()) {
                int total = 0;
                for (int w : weights) total += w > 0 ? w : 0;
                double at = roll * total;
                int seen = 0;
                for (size_t k = 0; k < weights.size(); ++k) {
                    seen += weights[k] > 0 ? weights[k] : 0;
                    if (at <= seen) {
                        chosen = (int)k;
                        break;
                    }
                    chosen = (int)k;
                }
            }
            double chance = at_or_last(data.extra_chances, chosen, 1.0);
            if (draw() > chance) continue;
            out.index = chosen;
            out.damage = at_or_last(data.extra_damage, chosen, weapon_damage);
            out.full = at_or_last(data.extra_full, chosen, true);
            return out;
        }
        return out;
    }
    for (size_t i = 0; i < data.extra_warheads.size(); ++i) {
        double chance = at_or_last(data.extra_chances, (int)i, 1.0);
        if (draw() > chance) continue;
        out.index = (int)i;
        out.damage = at_or_last(data.extra_damage, (int)i, weapon_damage);
        out.full = at_or_last(data.extra_full, (int)i, true);
        return out;
    }
    return out;
}

// Reads one weapon's extension section (any case of the keys, absent fields
// keep their defaults). The same post-load pass as the RadType cache reads it,
// so no engine Read_INI anchor is edited.
inline void load_weapon_ext(IniSource const &ini, std::string const &section, WeaponExtData &out)
{
    out = WeaponExtData{};
    auto int_list = [](std::string const &text) {
        std::vector<int> values;
        for (std::string const &part : split_names(text)) values.push_back(std::atoi(part.c_str()));
        return values;
    };
    auto fraction_list = [](std::string const &text) {
        std::vector<double> values;
        for (std::string const &part : split_names(text)) values.push_back(parse_fraction(part, 0.0));
        return values;
    };
    auto bool_list = [](std::string const &text) {
        std::vector<bool> values;
        for (std::string const &part : split_names(text)) values.push_back(parse_bool(part, true));
        return values;
    };
    std::string thickness = ini.read(section, "LaserThickness");
    out.laser_thickness = thickness.empty() ? -1 : std::atoi(thickness.c_str());
    out.single_color = parse_bool(ini.read(section, "IsSingleColor"), false);
    out.burst_delays = int_list(ini.read(section, "Burst.Delays"));
    out.omni_turn = parse_bool(ini.read(section, "OmniFire.TurnToTarget"), false);
    out.extra_warheads = split_names(ini.read(section, "ExtraWarheads"));
    out.extra_damage = int_list(ini.read(section, "ExtraWarheads.DamageOverrides"));
    out.extra_chances = fraction_list(ini.read(section, "ExtraWarheads.DetonationChances"));
    out.extra_rolls = fraction_list(ini.read(section, "ExtraWarheads.RollChances"));
    out.extra_full = bool_list(ini.read(section, "ExtraWarheads.FullDetonation"));
    for (int n = 0;; ++n) {
        std::string key = n == 0 ? std::string("ExtraWarheads.RandomWeights")
                                 : "ExtraWarheads.RandomWeights" + std::to_string(n);
        std::string row = ini.read(section, key);
        if (row.empty()) break;
        out.extra_weights.push_back(int_list(row));
    }
}

}  // namespace yr_ext
