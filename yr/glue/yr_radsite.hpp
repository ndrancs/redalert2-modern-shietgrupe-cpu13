// SPDX-License-Identifier: GPL-3.0-or-later
// Multi-type radiation fields (from Phobos's RadSite extension): the level a
// radiation site deposits on a cell, the three update phases the site runs over
// its cells, and how a cell's contributions from several sites become damage.
// In the original one RadSiteClass per cell owns one double RadLevel
// (vendor/ra2-decomp/src/cell.cpp:4449-4487); Phobos keys a list of sites per
// cell and gives each RadType its own level cap, factor and warhead
// (src/Ext/RadSite/Hooks.cpp). This header is the model only, pure C++ with no
// game headers, host-tested by tests/yr_radsite_test.cpp.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace yr_ext {

// A radiation site's contribution to one cell: which RadType and the level the
// site has deposited there (Phobos's CellExt::RadLevel).
struct RadContribution {
    int type = 0;
    int level = 0;
};

// What one RadType says about its radiation ([RadTypes] in Phobos).
struct RadTypeLimit {
    int level_max = 0;      // the most one type can put on a cell
    double level_factor = 0;  // level -> damage
};

// A site's reach in leptons. Phobos and the original SetSpread use
// spread cells * 256 + 128 (vendor/ra2-decomp/src/ramfile.cpp:158-162).
inline int rad_spread_leptons(int spread_cells) { return spread_cells * 256 + 128; }

// The level a site deposits at `distance` leptons from its base cell. The
// expression is the original's (ramfile.cpp:280-304) and Phobos's, truncated to
// int only at the end: (range - distance) / range * rad_level, 0 outside the
// range.
inline int rad_falloff(int spread_cells, int distance, int rad_level)
{
    int range = rad_spread_leptons(spread_cells);
    if (range <= 0 || distance > range) return 0;
    return (int)((double)(range - distance) / range * rad_level);
}

// The three update phases RadSiteClass runs over its cells: Radiate (on
// activation and while charging), Deactivate (when a site is merged or removed)
// and DecreaseRadiation (once per level delay). `level_steps` is
// RadDuration / LevelDelay; `step_count` is the number of elapsed steps the
// caller derived (Phobos reads it from RadTimeLeft for Decrease).
enum class RadPhase { Radiate, Deactivate, Decrease };

// The amount one update adds (Radiate) or removes (Deactivate, Decrease) at a
// cell. One truncation at the end, as in Phobos's three UpdateLevel hooks: the
// falloff is not rounded before the division and multiplication.
inline int rad_step(RadPhase phase, int spread_cells, int distance, int rad_level, int level_steps, int step_count)
{
    int range = rad_spread_leptons(spread_cells);
    if (range <= 0 || distance > range) return 0;
    double amount = (double)(range - distance) / range * rad_level;
    if (phase == RadPhase::Radiate) return (int)amount;
    if (level_steps <= 0) return 0;   // Phobos would divide by zero; a capped site never has 0 steps
    amount = amount / level_steps;
    amount *= step_count;
    return (int)amount;
}

// Applies one update to the level a site has stored on a cell. Radiate clamps at
// the type's LevelMax; Deactivate subtracts and never goes below 0; Decrease
// *assigns* the recomputed level (Phobos's DecreaseRadiation hook does
// `it->Level = max(level, 0)`, not a subtraction).
inline int rad_apply(RadPhase phase, int stored, int step, int level_max)
{
    switch (phase) {
    case RadPhase::Radiate:
        return std::min(stored + step, level_max);
    case RadPhase::Deactivate:
        return std::max(stored - std::max(step, 0), 0);
    case RadPhase::Decrease:
        return std::max(step, 0);
    }
    return stored;
}

// One damage application produced from a cell's radiation.
struct RadDamageHit {
    int type = 0;
    int damage = 0;
};

// Turns a cell's contributions into damage, in Phobos's order: the types in the
// order they first appear, within a type the highest level first, and each type
// capped at its LevelMax (a later site of the same type only gets the
// remainder). `limits` is indexed by type. Damage truncates like Phobos's
// (int) cast.
inline std::vector<RadDamageHit> rad_distribute(std::vector<RadContribution> contributions,
                                                std::vector<RadTypeLimit> const &limits)
{
    // Phobos drops non-positive entries before grouping.
    contributions.erase(std::remove_if(contributions.begin(), contributions.end(),
                                       [](RadContribution const &item) { return item.level <= 0; }),
                        contributions.end());

    std::vector<int> types;   // group order: first appearance
    for (RadContribution const &item : contributions)
        if (std::find(types.begin(), types.end(), item.type) == types.end()) types.push_back(item.type);

    std::stable_sort(contributions.begin(), contributions.end(),
                     [&types](RadContribution const &left, RadContribution const &right) {
                         size_t left_group = std::find(types.begin(), types.end(), left.type) - types.begin();
                         size_t right_group = std::find(types.begin(), types.end(), right.type) - types.begin();
                         if (left_group != right_group) return left_group < right_group;
                         return left.level > right.level;
                     });

    std::vector<RadDamageHit> hits;
    for (size_t at = 0; at < contributions.size();) {
        int type = contributions[at].type;
        size_t group_end = at + 1;
        while (group_end < contributions.size() && contributions[group_end].type == type) ++group_end;

        RadTypeLimit limit = (size_t)type < limits.size() ? limits[type] : RadTypeLimit{};
        int level_sum = 0;

        for (size_t j = at; j < group_end; ++j) {
            int remain = limit.level_max - level_sum;
            int damage = (int)(std::min(contributions[j].level, remain) * limit.level_factor);
            hits.push_back(RadDamageHit{type, damage});
            if (contributions[j].level >= remain) break;
            level_sum += contributions[j].level;
        }
        at = group_end;
    }
    return hits;
}

}  // namespace yr_ext
