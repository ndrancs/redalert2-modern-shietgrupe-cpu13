// SPDX-License-Identifier: GPL-3.0-or-later
// Shields (from Phobos): a techno's extra hit points that absorb damage before
// its own, then come back. The model only; the engine intercepts damage and draws
// the pips later. Pure C++ (no game headers), host-tested by tests/yr_shield_test.cpp.
#pragma once

#include <string>

namespace yr_ext {

// One shield type ([ShieldTypes] in Phobos).
struct ShieldType {
    std::string name;
    int strength = 0;           // hit points
    double armor = 1.0;         // multiplies the incoming damage (the caller resolves the verses; < 1 is tougher)
    int respawn = 0;            // frames from a break to full again; 0: never
    bool self_heal = false;     // legacy shorthand: +1 hp per frame
    int self_heal_amount = 0;   // Phobos SelfHealing: hp restored per self_heal_rate frames (0 falls back to self_heal)
    int self_heal_rate = 1;     // frames between self-heal ticks (minimum 1)
    double absorb_percent = 1.0; // fraction of damage absorbed by the shield (0..1)
    double pass_percent = 0.0;   // fraction of damage that always passes through to the techno (0..1)
    bool absorb_over_damage = false; // if true, overkill on break does not spill to the techno
    bool immune_to_crit = false;     // if true, Warhead Crit.ExtraDamage does not trigger while shield is active
    std::string hit_anim;            // HitAnim: played when the shield absorbs a hit
    std::string break_anim;          // BreakAnim: played when the shield breaks
    // The shield bar (Phobos DrawShieldBar): the PIPS.SHP frame per condition
    // (x above yellow, y above red, z otherwise; -1 keeps the engine's), the
    // building bar's frames and empty frame, and where the bar sits.
    int pip_frame[3] = {-1, -1, -1};
    int pip_frame_building[3] = {-1, -1, -1};
    int pip_frame_building_empty = -1;
    bool pips_hide_if_no_strength = false;
    int bracket_delta = 0;
    double condition_yellow = -1.0;   // -1: the engine's ConditionYellow
    double condition_red = -1.0;      // -1: the engine's ConditionRed
};

// One techno's shield: the type, the points left, respawn timer and self-heal timer.
class Shield {
public:
    ShieldType const *type = nullptr;
    int current = 0;
    int cooldown = 0;
    int heal_timer = 0;

    void set(ShieldType const *shield_type)
    {
        type = shield_type;
        current = shield_type ? shield_type->strength : 0;
        cooldown = 0;
        heal_timer = 0;
    }
    void break_shield()
    {
        if (!type || current <= 0) return;
        current = 0;
        cooldown = type->respawn;
        heal_timer = 0;
    }
    // Takes a hit: the shield loses points (scaled by its armor and absorb_percent)
    // and returns the part of the damage that passes through to the techno.
    int absorb(int damage)
    {
        if (!type || current <= 0 || damage <= 0) return damage;
        double absorb_frac = type->absorb_percent;
        if (absorb_frac < 0.0) absorb_frac = 0.0;
        if (absorb_frac > 1.0) absorb_frac = 1.0;
        double pass_frac = type->pass_percent;
        if (pass_frac < 0.0) pass_frac = 0.0;
        if (pass_frac > 1.0) pass_frac = 1.0;

        int pass_through = pass_frac > 0.0 ? (int)(damage * pass_frac + 0.5) : 0;
        int to_absorb = absorb_frac < 1.0 ? (int)(damage * absorb_frac + 0.5) : damage;
        int unabsorbed = damage - to_absorb;
        if (unabsorbed < 0) unabsorbed = 0;
        int guaranteed_through = pass_through > unabsorbed ? pass_through : unabsorbed;

        double scale = type->armor > 0 ? type->armor : 1.0;
        int effective = (int)(to_absorb * scale + 0.5);
        if (effective < current) {
            current -= effective;
            return guaranteed_through;
        }
        int leftover = effective - current;
        current = 0;
        cooldown = type->respawn;
        heal_timer = 0;
        int spill = type->absorb_over_damage ? 0 : (int)(leftover / scale + 0.5);
        return guaranteed_through + spill;
    }
    // One game frame: a broken shield comes back after its respawn; a self-healing
    // one gains self_heal_amount every self_heal_rate frames (or +1/frame when
    // self_heal is set with no explicit amount).
    void update()
    {
        if (!type) return;
        if (current <= 0) {
            if (cooldown > 0 && --cooldown == 0) {
                current = type->strength;
                heal_timer = 0;
            }
        } else if (current < type->strength) {
            int amount = type->self_heal_amount > 0 ? type->self_heal_amount : (type->self_heal ? 1 : 0);
            if (amount > 0) {
                int rate = type->self_heal_rate > 0 ? type->self_heal_rate : 1;
                if (++heal_timer >= rate) {
                    heal_timer = 0;
                    current += amount;
                    if (current > type->strength) current = type->strength;
                }
            }
        }
    }
    bool active() const { return type && current > 0; }
};

}  // namespace yr_ext
