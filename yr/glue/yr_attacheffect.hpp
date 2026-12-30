// SPDX-License-Identifier: GPL-3.0-or-later
// AttachEffect (from Ares and Phobos): a timed effect a techno carries, with stat
// multipliers, stacking and groups. This is the model only (the types, the list and
// the effective multipliers); the engine applies it on update and damage later.
// Pure C++ (no game headers), host-tested by tests/yr_attacheffect_test.cpp.
#pragma once

#include "yr_ext.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace yr_ext {

// Phobos's DiscardCondition: the bit flags that name when an attached effect is
// removed. The numeric values are upstream's (they are not saved, but keeping
// them makes the port's tables comparable with Phobos's documentation).
enum DiscardCondition : unsigned int {
    DiscardCondition_None = 0x0,
    DiscardCondition_Entry = 0x1,
    DiscardCondition_Move = 0x2,
    DiscardCondition_Stationary = 0x4,
    DiscardCondition_Drain = 0x8,
    DiscardCondition_InRange = 0x10,
    DiscardCondition_OutOfRange = 0x20,
    DiscardCondition_Firing = 0x40,
    DiscardCondition_Selling = 0x80,
    DiscardCondition_Undeploying = 0x100,
    DiscardCondition_Harvesting = 0x200,
    DiscardCondition_InvokerDie = 0x400,
    DiscardCondition_Ammo = 0x800,
    DiscardCondition_Health = 0x1000,
    DiscardCondition_Mission = 0x2000,
    DiscardCondition_LandType = 0x4000,
    DiscardCondition_Sequence = 0x8000,
    DiscardCondition_ReceivedDamage = 0x10000,
    DiscardCondition_OwnerChange = 0x20000
};

// Phobos's ExpireWeaponCondition: when an effect's ExpireWeapon fires.
enum ExpireWeaponCondition : unsigned char {
    ExpireWeaponCondition_None = 0x0,
    ExpireWeaponCondition_Expire = 0x1,
    ExpireWeaponCondition_Remove = 0x2,
    ExpireWeaponCondition_Death = 0x4,
    ExpireWeaponCondition_Discard = 0x8,
    ExpireWeaponCondition_All = 0xFF
};

inline bool discard_has(unsigned int mask, DiscardCondition condition)
{
    return (mask & (unsigned int)condition) != 0;
}

inline bool name_in(std::vector<std::string> const &names, std::string const &name)
{
    for (std::string const &item : names)
        if (same_name(item, name)) return true;
    return false;
}

// DiscardOn= is a comma/space list of condition names. Unknown names are
// ignored (upstream fails to parse them silently too).
inline unsigned int parse_discard_conditions(std::string const &text)
{
    struct Named {
        char const *name;
        DiscardCondition value;
    };
    static Named const names[] = {
        {"Entry", DiscardCondition_Entry},
        {"Move", DiscardCondition_Move},
        {"Stationary", DiscardCondition_Stationary},
        {"Drain", DiscardCondition_Drain},
        {"InRange", DiscardCondition_InRange},
        {"OutOfRange", DiscardCondition_OutOfRange},
        {"Firing", DiscardCondition_Firing},
        {"Selling", DiscardCondition_Selling},
        {"Undeploying", DiscardCondition_Undeploying},
        {"Harvesting", DiscardCondition_Harvesting},
        {"InvokerDie", DiscardCondition_InvokerDie},
        {"Ammo", DiscardCondition_Ammo},
        {"Health", DiscardCondition_Health},
        {"Mission", DiscardCondition_Mission},
        {"LandType", DiscardCondition_LandType},
        {"Sequence", DiscardCondition_Sequence},
        {"ReceivedDamage", DiscardCondition_ReceivedDamage},
        {"OwnerChange", DiscardCondition_OwnerChange},
    };
    unsigned int mask = DiscardCondition_None;
    for (std::string const &item : split_names(text))
        for (Named const &named : names)
            if (same_name(item, named.name)) mask |= (unsigned int)named.value;
    return mask;
}

// ExpireWeapon.TriggerOn= is the same idea for the expire reasons.
inline unsigned char parse_expire_weapon_conditions(std::string const &text)
{
    struct Named {
        char const *name;
        ExpireWeaponCondition value;
    };
    static Named const names[] = {
        {"Expire", ExpireWeaponCondition_Expire},
        {"Remove", ExpireWeaponCondition_Remove},
        {"Death", ExpireWeaponCondition_Death},
        {"Discard", ExpireWeaponCondition_Discard},
        {"All", ExpireWeaponCondition_All},
    };
    unsigned char mask = ExpireWeaponCondition_None;
    for (std::string const &item : split_names(text))
        for (Named const &named : names)
            if (same_name(item, named.name)) mask |= (unsigned char)named.value;
    return mask;
}

// One AttachEffect type ([AttachEffectTypes] in Phobos): its duration and limits
// and what it multiplies while attached.
struct AttachEffectType {
    std::string name;
    int duration = 0;          // frames; negative: until removed
    int max_stack = 1;         // how many of this type may be attached at once
    int group = -1;            // same non-negative group: the newest replaces the older ones
    double firepower = 1.0;
    double armor = 1.0;
    double speed = 1.0;
    double rof = 1.0;
    bool disable_weapons = false;
    std::string animation;    // Animation: one anim shown while the effect is on
    std::vector<std::string> cumulative_animations; // CumulativeAnimations: one per stack level

    // Phobos AttachEffectTypeClass: cumulative stacking and its animation controls.
    bool cumulative = false;              // Cumulative: stack entries are one cumulative count
    int cumulative_max_count = -1;        // Cumulative.MaxCount (-1: the MaxStack cap)
    int cumulative_animations_count_increment = 1; // CumulativeAnimations.CountIncrement
    bool cumulative_animations_restart_on_change = true; // CumulativeAnimations.RestartOnChange
    bool animation_reset_on_reapply = false; // Animation.ResetOnReapply
    bool powered = false;                 // Powered: goes offline while the owner has no power

    // DiscardOn= and its thresholds.
    unsigned int discard_on = DiscardCondition_None;
    int discard_ammo_minimum = -1;
    int discard_ammo_maximum = -1;
    double discard_health_below = -1.0;
    double discard_health_above = -1.0;
    int discard_firing_count = 1;
    int discard_received_damage_count = 1;
    std::vector<std::string> discard_missions;
    std::vector<std::string> discard_ai_missions;
    std::vector<std::string> discard_land_types;
    std::vector<std::string> discard_sequences;

    // Which techno types the effect may attach to (empty AffectTypes: all).
    std::vector<std::string> affect_types;
    std::vector<std::string> ignore_types;

    // Modifiers the engine reads at its own seams.
    double weapon_range_multiplier = 1.0; // WeaponRange.Multiplier
    double weapon_range_extra = 0.0;      // WeaponRange.ExtraRange
    double crit_multiplier = 1.0;         // Crit.Multiplier
    double crit_extra_chance = 0.0;       // Crit.ExtraChance

    // Lifecycle flags.
    bool penetrates_iron_curtain = false; // PenetratesIronCurtain
    bool penetrates_force_shield = false; // PenetratesForceShield (falls back to IronCurtain)
    bool unkillable = false;              // Unkillable: the techno cannot die while attached
    bool cloakable = false;               // Cloakable
    bool force_decloak = false;           // ForceDecloak
    bool discard_on_entry = false;        // Ares AttachEffect.DiscardOnEntry
    int ares_delay = 0;                   // Ares AttachEffect.Delay (0 = none, <0 = once, >0 = cooldown frames)
    unsigned char expire_weapon_trigger_on = ExpireWeaponCondition_Expire;
};

// One attached effect: its type, the frames left (negative: no limit) and the
// per-instance state Phobos keeps on AttachEffectClass.
struct AttachedEffect {
    AttachEffectType const *type = nullptr;
    int remaining = 0;
    bool online = true;          // Powered types are offline while the owner has no power
    int firing_count = 0;        // DiscardOn=Firing counter
    int received_damage_count = 0; // DiscardOn=ReceivedDamage counter
};

// The techno state DiscardOn= is evaluated against: a plain snapshot so the
// model stays engine-neutral (the glue fills it from the live object).
struct DiscardContext {
    bool moving = false;
    bool harvesting = false;
    bool selling = false;
    bool undeploying = false;
    bool draining = false;
    bool has_target = false;
    int distance = 0;
    int weapon_range = 0;
    int ammo = 0;
    double health_ratio = 1.0;
    std::string land_type;
    std::string mission;
    bool controlled_by_human = true;
    bool is_infantry = false;
    std::string sequence;
    bool invoker_died = false;
    bool owner_changed = false;
};

// Phobos AttachEffectClass::ShouldBeDiscardedNow, minus the engine calls: the
// effect is discarded when any enabled condition matches the snapshot.
inline bool should_discard(AttachEffectType const &type, DiscardContext const &context,
                           AttachedEffect const *effect = nullptr)
{
    unsigned int const discard_on = type.discard_on;
    if (discard_on == DiscardCondition_None) return false;

    if (context.moving) {
        if (discard_has(discard_on, DiscardCondition_Move)) return true;
    } else if (context.harvesting) {
        if (discard_has(discard_on, DiscardCondition_Harvesting)) return true;
    } else if (discard_has(discard_on, DiscardCondition_Stationary)) {
        return true;
    }

    if (context.selling && discard_has(discard_on, DiscardCondition_Selling)) return true;
    if (context.undeploying && discard_has(discard_on, DiscardCondition_Undeploying)) return true;
    if (context.draining && discard_has(discard_on, DiscardCondition_Drain)) return true;

    if (discard_has(discard_on, DiscardCondition_Ammo)) {
        int const min = type.discard_ammo_minimum;
        int const max = type.discard_ammo_maximum;
        // Upstream discards when the ammo is *inside* the configured window.
        if ((min < 0 || context.ammo >= min) && (max < 0 || context.ammo <= max)) return true;
    }

    if (discard_has(discard_on, DiscardCondition_Health)) {
        double const min = type.discard_health_above;
        double const max = type.discard_health_below;
        double const hp = context.health_ratio;
        if ((hp > 0 ? hp > min : hp >= min) && hp <= max) return true;
    }

    if (discard_has(discard_on, DiscardCondition_LandType) && !context.land_type.empty()
        && name_in(type.discard_land_types, context.land_type))
        return true;

    if (discard_has(discard_on, DiscardCondition_Mission)) {
        std::vector<std::string> const &missions =
            context.controlled_by_human || type.discard_ai_missions.empty() ? type.discard_missions
                                                                           : type.discard_ai_missions;
        if (!missions.empty() && name_in(missions, context.mission)) return true;
    }

    if (discard_has(discard_on, DiscardCondition_Sequence) && context.is_infantry
        && !type.discard_sequences.empty() && name_in(type.discard_sequences, context.sequence))
        return true;

    if (context.has_target
        && ((discard_has(discard_on, DiscardCondition_InRange) && context.distance <= context.weapon_range)
            || (discard_has(discard_on, DiscardCondition_OutOfRange) && context.distance >= context.weapon_range)))
        return true;

    if (context.invoker_died && discard_has(discard_on, DiscardCondition_InvokerDie)) return true;
    if (context.owner_changed && discard_has(discard_on, DiscardCondition_OwnerChange)) return true;

    if (effect) {
        if (discard_has(discard_on, DiscardCondition_Firing)
            && effect->firing_count >= type.discard_firing_count)
            return true;
        if (discard_has(discard_on, DiscardCondition_ReceivedDamage)
            && effect->received_damage_count >= type.discard_received_damage_count)
            return true;
    }

    return false;
}

// The animation one effect shows at a given stack count: CumulativeAnimations
// indexed by count (CountIncrement groups several counts per entry) with the
// last entry repeating, else Animation.
inline std::string cumulative_animation(AttachEffectType const &type, int count)
{
    if (type.cumulative_animations.empty()) return type.animation;
    int index = type.cumulative_animations_count_increment > 1
                    ? count / type.cumulative_animations_count_increment
                    : count - 1;
    if (index < 0) index = 0;
    if ((size_t)index >= type.cumulative_animations.size()) index = (int)type.cumulative_animations.size() - 1;
    return type.cumulative_animations[(size_t)index];
}

// Phobos AttachEffectTypeClass::AffectTypes/IgnoreTypes: IgnoreTypes wins.
inline bool effect_applies_to(AttachEffectType const &type, std::string const &techno_type_name)
{
    if (name_in(type.ignore_types, techno_type_name)) return false;
    return type.affect_types.empty() || name_in(type.affect_types, techno_type_name);
}

// PenetratesIronCurtain/PenetratesForceShield: a force shield falls back to the
// Iron Curtain flag when its own is unset (upstream Nullable).
inline bool penetrates_invulnerability(AttachEffectType const &type, bool force_shielded)
{
    return force_shielded ? (type.penetrates_force_shield || type.penetrates_iron_curtain)
                          : type.penetrates_iron_curtain;
}

// ExpireWeapon.TriggerOn: whether the expire reason fires the weapon. For a
// cumulative effect with CumulativeOnlyOnce the caller passes how many of the
// type remain so only the last removal fires.
inline bool expire_weapon_fires(AttachEffectType const &type, ExpireWeaponCondition reason,
                                bool cumulative_only_once = false, int remaining_count = 1)
{
    if ((type.expire_weapon_trigger_on & (unsigned char)reason) == 0) return false;
    if (type.cumulative && cumulative_only_once && remaining_count > 1) return false;
    return true;
}

// The effects on one techno.
class AttachEffectList {
public:
    // Attaches the type for duration frames (0: the type's own). Stacking is capped
    // by max_stack (a further one refreshes the oldest's duration), and a grouped
    // type removes the older effects of its group first. A Cumulative type uses
    // Cumulative.MaxCount as its cap instead and refreshes the shortest entry.
    void attach(AttachEffectType const *type, int duration = 0)
    {
        if (!type) return;
        if (duration <= 0) duration = type->duration;
        int const same = count(type);
        int cap = type->max_stack > 0 ? type->max_stack : 1;
        if (type->cumulative && type->cumulative_max_count >= 0) cap = type->cumulative_max_count;
        if (same >= cap) {
            AttachedEffect *match = nullptr;
            for (AttachedEffect &e : effects_)
                if (e.type == type && (!match || e.remaining < match->remaining)) match = &e;
            if (match && match->remaining >= 0 && duration > match->remaining) match->remaining = duration;
            return;
        }
        if (type->group >= 0) {
            effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                          [&](AttachedEffect const &e) { return e.type->group == type->group; }),
                           effects_.end());
        }
        effects_.push_back(AttachedEffect{type, duration});
    }
    // One game frame: the durations fall, the expired go.
    void update()
    {
        for (AttachedEffect &e : effects_)
            if (e.remaining > 0) --e.remaining;
        effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                      [](AttachedEffect const &e) { return e.remaining == 0; }),
                       effects_.end());
    }
    // The owner's power state: Powered types go offline without it, all others
    // stay online.
    void set_online(bool has_power)
    {
        for (AttachedEffect &e : effects_) e.online = !e.type->powered || has_power;
    }
    // Drops every effect whose DiscardOn= matches the snapshot; returns how many.
    int discard(DiscardContext const &context)
    {
        size_t const before = effects_.size();
        effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                      [&](AttachedEffect const &e) {
                                          return should_discard(*e.type, context, &e);
                                      }),
                       effects_.end());
        return (int)(before - effects_.size());
    }
    // Ares removes marked effects when their owner leaves the map by entering
    // a transport or building. This is deliberately separate from Phobos's
    // DiscardOn conditions, whose Entry flag is not the Ares key's meaning.
    int discard_on_entry()
    {
        size_t const before = effects_.size();
        effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                      [](AttachedEffect const &e) {
                                          return e.type && e.type->discard_on_entry;
                                      }),
                       effects_.end());
        return (int)(before - effects_.size());
    }
    void clear() { effects_.clear(); }
    // Drops every entry of one type and returns how many went (a type
    // conversion replaces its own effect; others stay, PLANTOMODS M1).
    int remove_type(AttachEffectType const *type)
    {
        size_t before = effects_.size();
        effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                      [&](AttachedEffect const &e) { return e.type == type; }),
                       effects_.end());
        return (int)(before - effects_.size());
    }
    // Drops every entry in a non-negative group and returns how many went.
    int remove_group(int group)
    {
        if (group < 0) return 0;
        size_t before = effects_.size();
        effects_.erase(std::remove_if(effects_.begin(), effects_.end(),
                                      [group](AttachedEffect const &e) { return e.type->group == group; }),
                       effects_.end());
        return (int)(before - effects_.size());
    }
    int count() const { return (int)effects_.size(); }
    int count(AttachEffectType const *type) const
    {
        int total = 0;
        for (AttachedEffect const &e : effects_)
            if (e.type == type) ++total;
        return total;
    }
    AttachedEffect const &at(int i) const { return effects_[i]; }
    // The product of the active types' multipliers (each online attached entry counts).
    double firepower() const { return product([](AttachEffectType const &t) { return t.firepower; }); }
    double armor() const { return product([](AttachEffectType const &t) { return t.armor; }); }
    double speed() const { return product([](AttachEffectType const &t) { return t.speed; }); }
    double rof() const { return product([](AttachEffectType const &t) { return t.rof; }); }
    double weapon_range_multiplier() const
    {
        return product([](AttachEffectType const &t) { return t.weapon_range_multiplier; });
    }
    double crit_multiplier() const { return product([](AttachEffectType const &t) { return t.crit_multiplier; }); }
    double weapon_range_extra() const { return sum([](AttachEffectType const &t) { return t.weapon_range_extra; }); }
    double crit_extra_chance() const { return sum([](AttachEffectType const &t) { return t.crit_extra_chance; }); }
    bool weapons_disabled() const
    {
        for (AttachedEffect const &e : effects_)
            if (e.online && e.type->disable_weapons) return true;
        return false;
    }
    bool unkillable() const { return any([](AttachEffectType const &t) { return t.unkillable; }); }
    bool cloakable() const { return any([](AttachEffectType const &t) { return t.cloakable; }); }
    bool force_decloak() const { return any([](AttachEffectType const &t) { return t.force_decloak; }); }

private:
    template <typename F>
    double product(F field) const
    {
        double value = 1.0;
        for (AttachedEffect const &e : effects_)
            if (e.online) value *= field(*e.type);
        return value;
    }
    template <typename F>
    double sum(F field) const
    {
        double value = 0.0;
        for (AttachedEffect const &e : effects_)
            if (e.online) value += field(*e.type);
        return value;
    }
    template <typename F>
    bool any(F predicate) const
    {
        for (AttachedEffect const &e : effects_)
            if (e.online && predicate(*e.type)) return true;
        return false;
    }
    std::vector<AttachedEffect> effects_;
};

// The animation names the list's effects ask for, once each: the engine keeps
// one anim per name and removes it when the last effect naming it goes
// (Phobos AttachEffectClass::CreateAnim/RemoveAnim, one anim per type name).
// A type with CumulativeAnimations uses the entry for its stack count, so a
// change of count changes the name.
inline std::vector<std::string> effect_animations(AttachEffectList const &list)
{
    std::vector<std::string> names;
    std::vector<AttachEffectType const *> seen;
    for (int i = 0; i < list.count(); ++i) {
        AttachEffectType const *type = list.at(i).type;
        if (!type) continue;
        if (std::find(seen.begin(), seen.end(), type) != seen.end()) continue;
        seen.push_back(type);
        std::string name = cumulative_animation(*type, list.count(type));
        if (!name.empty() && std::find(names.begin(), names.end(), name) == names.end()) names.push_back(name);
    }
    return names;
}

// Parses Ares inline AttachEffect.* keys directly on a TechnoType or Warhead
// section (when Phobos AttachEffect.AttachTypes= is not used).
// CRITICAL Ares semantics (ares-attach-effect.md): Ares ArmorMultiplier scales
// armor strength (damage / ArmorMultiplier), whereas Phobos multiplies damage
// directly (damage * armor). Firepower, Speed, and ROF keep their direction.
inline bool read_ares_inline_attach_effect(IniSource const &ini, std::string const &section,
                                           AttachEffectType &out)
{
    int duration = parse_int(ini.read(section, "AttachEffect.Duration"), 0);
    if (duration == 0) return false;

    std::string anim = ini.read(section, "AttachEffect.Animation");
    if (same_name(anim, "none") || same_name(anim, "<none>")) anim.clear();

    double fp = parse_double(ini.read(section, "AttachEffect.FirepowerMultiplier"), 1.0);
    if (fp <= 0.0) fp = 1.0;

    double arm_raw = parse_double(ini.read(section, "AttachEffect.ArmorMultiplier"), 1.0);
    double arm = (arm_raw > 0.0 && arm_raw != 1.0) ? (1.0 / arm_raw) : 1.0;

    double spd = parse_double(ini.read(section, "AttachEffect.SpeedMultiplier"), 1.0);
    if (spd <= 0.0) spd = 1.0;

    double rof = parse_double(ini.read(section, "AttachEffect.ROFMultiplier"), 1.0);
    if (rof <= 0.0) rof = 1.0;

    bool cumulative = parse_bool(ini.read(section, "AttachEffect.Cumulative"), false);
    bool cloakable = parse_bool(ini.read(section, "AttachEffect.Cloakable"), false);
    bool force_decloak = parse_bool(ini.read(section, "AttachEffect.ForceDecloak"), false);
    bool discard_on_entry = parse_bool(ini.read(section, "AttachEffect.DiscardOnEntry"), false);
    int delay = parse_int(ini.read(section, "AttachEffect.Delay"), 0);

    bool has_effect = !anim.empty() || fp != 1.0 || arm != 1.0 || spd != 1.0 || rof != 1.0 ||
                      cloakable || force_decloak || discard_on_entry;
    if (!has_effect) return false;

    out.duration = duration;
    out.animation = std::move(anim);
    out.firepower = fp;
    out.armor = arm;
    out.speed = spd;
    out.rof = rof;
    out.cumulative = cumulative;
    if (cumulative) {
        out.max_stack = 16;
        out.cumulative_max_count = 16;
    }
    out.cloakable = cloakable;
    out.force_decloak = force_decloak;
    out.discard_on_entry = discard_on_entry;
    out.ares_delay = delay;
    return true;
}

}  // namespace yr_ext
