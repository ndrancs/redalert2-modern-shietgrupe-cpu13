// SPDX-License-Identifier: GPL-3.0-or-later
// Shields (from Phobos): a techno's extra hit points that absorb damage before
// its own, then come back. The model only; the engine intercepts damage and draws
// the pips later. Pure C++ (no game headers), host-tested by tests/yr_shield_test.cpp.
#pragma once

#include <algorithm>
#include <climits>
#include <cmath>
#include <string>

namespace yr_ext {

// The pip colour class of a shield (Phobos's IsGreenSP/IsYellowSP/IsRedSP).
enum class ShieldCondition { Green, Yellow, Red };

// One shield type ([ShieldTypes] in Phobos).
struct ShieldType {
    std::string name;
    int strength = 0;           // hit points
    int initial_strength = -1;  // InitialStrength: the starting points (-1: Strength), clamped to Strength
    double armor = 1.0;         // multiplies the incoming damage (the caller resolves the verses; < 1 is tougher)
    int respawn = 0;            // frames from a break to the respawn amount; 0: never
    double respawn_amount = -1.0; // Respawn: percent (|v| <= 1) or absolute points restored; -1: full strength
    bool self_heal = false;     // legacy shorthand: +1 hp per frame
    double self_heal_amount = 0.0; // Phobos SelfHealing: hp per self_heal_rate frames (percent or absolute; 0 falls back to self_heal)
    int self_heal_rate = 1;     // frames between self-heal ticks (minimum 1)
    double absorb_percent = 1.0; // fraction of damage absorbed by the shield (0..1)
    double pass_percent = 0.0;   // fraction of damage that always passes through to the techno (0..1)
    bool absorb_over_damage = false; // if true, overkill on break does not spill to the techno
    bool immune_to_crit = false;     // if true, Warhead Crit.ExtraDamage does not trigger while shield is active
    bool immune_to_berserk = false;  // ImmuneToBerserk
    bool powered = false;           // Powered: online only while the owner has power
    int received_damage_min = INT_MIN; // ReceivedDamage.Minimum: clamp on the shield hp removed
    int received_damage_max = INT_MAX; // ReceivedDamage.Maximum
    int allow_transfer = -1;          // AllowTransfer (-1: Phobos default, !self-owned)
    int allow_transfer_convert = -1;  // AllowTransfer.Convert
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
    bool online = true;

    void set(ShieldType const *shield_type)
    {
        type = shield_type;
        current = shield_type ? shield_type->strength : 0;
        if (shield_type && shield_type->initial_strength >= 0
            && shield_type->initial_strength < shield_type->strength)
            current = shield_type->initial_strength;
        cooldown = 0;
        heal_timer = 0;
        online = true;
    }
    // The owner's power state (Powered shields go offline without it).
    void update_online(bool has_power) { online = !type || !type->powered || has_power; }
    // Phobos GetPercentageAmount: 0 is nothing, -1..1 is a fraction of Strength,
    // anything else is the points themselves (truncated).
    int percentage_amount(double value) const
    {
        if (!type || value == 0.0) return 0;
        if (value >= -1.0 && value <= 1.0) return (int)std::round(type->strength * value);
        return (int)std::trunc(value);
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
        if (!type || current <= 0 || damage <= 0 || !online) return damage;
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
        // ReceivedDamage.Minimum/Maximum bound the hp the shield actually loses.
        if (effective < type->received_damage_min) effective = type->received_damage_min;
        if (effective > type->received_damage_max) effective = type->received_damage_max;
        if (effective <= 0) return guaranteed_through;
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
    // one gains its amount every self_heal_rate frames (or +1/frame when
    // self_heal is set with no explicit amount).
    void update()
    {
        if (!type || !online) return;
        if (current <= 0) {
            if (cooldown > 0 && --cooldown == 0) {
                int amount = type->respawn_amount >= 0.0 ? percentage_amount(type->respawn_amount)
                                                         : type->strength;
                current = amount < type->strength ? amount : type->strength;
                if (current < 0) current = 0;
                heal_timer = 0;
            }
        } else if (current < type->strength) {
            int amount = type->self_heal_amount != 0.0 ? percentage_amount(type->self_heal_amount)
                                                       : (type->self_heal ? 1 : 0);
            if (amount != 0) {
                int rate = type->self_heal_rate > 0 ? type->self_heal_rate : 1;
                if (++heal_timer >= rate) {
                    heal_timer = 0;
                    current += amount;
                    if (current > type->strength) current = type->strength;
                    if (current < 0) current = 0;
                }
            }
        }
    }
    bool active() const { return type && current > 0 && online; }
    // Phobos GetHealthRatio / GetHealthRatioForDrawing (InvStrength).
    double health_ratio() const
    {
        return type && type->strength > 0 ? (double)current / type->strength : 0.0;
    }
    double health_ratio_for_drawing() const
    {
        if (!type || type->strength <= 0) return health_ratio();
        return (double)current / type->strength;
    }
    double condition_yellow(double engine_yellow) const
    {
        return type && type->condition_yellow >= 0.0 ? type->condition_yellow : engine_yellow;
    }
    double condition_red(double engine_red) const
    {
        return type && type->condition_red >= 0.0 ? type->condition_red : engine_red;
    }
    // Phobos IsGreenSP/IsYellowSP/IsRedSP: which threshold the hp is above.
    ShieldCondition condition(double engine_yellow, double engine_red) const
    {
        double const strength = type ? type->strength : 0;
        double const hp = current;
        if (hp > condition_yellow(engine_yellow) * strength) return ShieldCondition::Green;
        if (hp > condition_red(engine_red) * strength) return ShieldCondition::Yellow;
        return ShieldCondition::Red;
    }
    // Phobos DrawShieldBar_Pip: the PIPS.SHP frame for the condition.
    int pip_frame(bool is_building, double engine_yellow, double engine_red) const
    {
        if (!type) return is_building ? 5 : 16;
        int const *frames = is_building ? type->pip_frame_building : type->pip_frame;
        double const strength = type->strength;
        if (current > condition_yellow(engine_yellow) * strength && frames[0] != -1) return frames[0];
        if (current > condition_red(engine_red) * strength && (frames[1] != -1 || frames[0] != -1))
            return frames[1] == -1 ? frames[0] : frames[1];
        if (frames[2] != -1 || frames[0] != -1) return frames[2] == -1 ? frames[0] : frames[2];
        return is_building ? 5 : 16;
    }
    // Phobos DrawShieldBar_PipAmount: filled pips for a bar of `length`.
    int pip_amount(int length) const
    {
        if (!active() || length <= 0) return 0;
        int amount = (int)std::round(health_ratio_for_drawing() * length);
        return std::max(1, std::min(amount, length));
    }
    bool pips_hidden() const { return type && current <= 0 && type->pips_hide_if_no_strength; }
};

// One shield bar's draw inputs: the model half of Phobos's DrawShieldBar_*.
struct ShieldBar {
    bool hidden = false;
    int total = 0;       // filled pips
    int empty = 0;       // empty pips (buildings draw them)
    int frame = -1;      // the filled pip's frame
    int empty_frame = -1;
    int bracket_delta = 0;
    ShieldCondition condition = ShieldCondition::Green;
};

inline ShieldBar shield_bar(Shield const &shield, int length, bool is_building,
                            double engine_yellow, double engine_red)
{
    ShieldBar bar;
    if (!shield.type) return bar;
    bar.bracket_delta = shield.type->bracket_delta;
    bar.hidden = shield.pips_hidden();
    if (bar.hidden) return bar;
    bar.condition = shield.condition(engine_yellow, engine_red);
    bar.frame = shield.pip_frame(is_building, engine_yellow, engine_red);
    bar.total = shield.pip_amount(length);
    if (is_building) {
        bar.empty = length - bar.total;
        if (bar.empty < 0) bar.empty = 0;
        bar.empty_frame = shield.type->pip_frame_building_empty;
    }
    return bar;
}

// Phobos AllowTransfer/AllowTransfer.Convert: whether the shield moves with the
// object (an attached shield defaults to yes only for self-owned ones).
inline bool shield_transfer_allowed(ShieldType const &type, bool self_owned, bool convert)
{
    bool allowed = type.allow_transfer < 0 ? !self_owned : type.allow_transfer != 0;
    if (convert && type.allow_transfer_convert >= 0) allowed = type.allow_transfer_convert != 0;
    return allowed;
}

}  // namespace yr_ext
