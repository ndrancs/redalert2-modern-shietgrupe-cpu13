// SPDX-License-Identifier: GPL-3.0-or-later
// The named-type registries of the extension layer (batch B1, PHOBOS-PORT-PLAN.md):
// each [<Something>Types] section of the rules INI extends a list of named types,
// seeded with the engine's own names so an index means what the engine means.
// Pure C++ (no game headers), host-tested by tests/yr_ext_registry_test.cpp.
#pragma once

#include <string>
#include <vector>

#include "yr_attacheffect.hpp"
#include "yr_ext.hpp"
#include "yr_lasertrail.hpp"
#include "yr_radsite.hpp"
#include "yr_shield.hpp"

namespace yr_ext {

// One armor type. Indices 0.. are the engine's own, in armor.hh's ArmorType
// order (none, flak, plate, ...); a type from [ArmorTypes] comes after them and
// may name the engine armor whose damage multipliers it inherits
// (default_index, -1 when it names none).
struct ArmorType {
    std::string name;
    int default_index = -1;
    bool has_default_percent = false;
    double default_percent = 1.0;
};

// The registries, filled by each rules load.
struct Registries {
    Enumerable<ArmorType> armor_types;
    Enumerable<AttachEffectType> attach_effects;
    Enumerable<ShieldType> shield_types;
    Enumerable<RadType> rad_types;
    RadDefaults rad_defaults;
    Enumerable<LaserTrailType> laser_trails;
};

inline Registries &registries()
{
    static Registries all;
    return all;
}

inline bool parse_armor_literal_percent(std::string const &raw, double &out)
{
    size_t b = 0, e = raw.size();
    while (b < e && std::isspace(static_cast<unsigned char>(raw[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(raw[e - 1]))) --e;
    if (b >= e) return false;
    std::string s = raw.substr(b, e - b);
    bool is_pct = false;
    if (!s.empty() && s.back() == '%') {
        is_pct = true;
        s.pop_back();
        if (s.empty()) return false;
    }
    size_t i = 0;
    if (s[i] == '+' || s[i] == '-') ++i;
    bool has_digit = false;
    bool has_dot = false;
    for (; i < s.size(); ++i) {
        unsigned char ch = static_cast<unsigned char>(s[i]);
        if (std::isdigit(ch)) {
            has_digit = true;
        } else if (ch == '.' && !has_dot) {
            has_dot = true;
        } else {
            return false;
        }
    }
    if (!has_digit) return false;
    char *end = nullptr;
    double val = std::strtod(s.c_str(), &end);
    if (!end || *end != '\0') return false;
    if (is_pct) val /= 100.0;
    if (val < 0.0) val = 0.0;
    out = val;
    return true;
}

// Seeds the armor registry with the engine's names (in its own order, so index
// i is ArmorType i), then reads [ArmorTypes] in two passes:
// Pass 1 registers all armor names so forward references resolve cleanly.
// Pass 2 parses literal percent/numeric defaults (e.g. "0%", "50%") or base
// armor inheritance (e.g. "alpha=wood", "super3=super2"), skipping self-links.
// Types are never removed so live pointers into the registry remain valid.
inline int load_armor_types(IniSource const &ini, std::vector<std::string> const &engine_names)
{
    Enumerable<ArmorType> &registry = registries().armor_types;
    for (std::string const &name : engine_names) {
        ArmorType &t = registry.find_or_create(name);
        t.default_index = -1;   // index i stays ArmorType i
        t.has_default_percent = false;
        t.default_percent = 1.0;
    }
    int added = 0;
    std::vector<std::pair<std::string, std::string>> entries;
    for (std::string const &name : ini.entries("ArmorTypes")) {
        if (name == "none") continue;
        bool is_new = registry.find(name) == nullptr;
        registry.find_or_create(name);
        entries.emplace_back(name, ini.read("ArmorTypes", name));
        if (is_new) ++added;
    }
    for (auto const &kv : entries) {
        ArmorType *type = registry.find(kv.first);
        if (!type) continue;
        type->default_index = -1;
        type->has_default_percent = false;
        type->default_percent = 1.0;
        std::string const &raw = kv.second;
        size_t b = 0, e = raw.size();
        while (b < e && std::isspace(static_cast<unsigned char>(raw[b]))) ++b;
        while (e > b && std::isspace(static_cast<unsigned char>(raw[e - 1]))) --e;
        if (b >= e) continue;
        std::string trimmed = raw.substr(b, e - b);
        double pct_val = 1.0;
        if (parse_armor_literal_percent(trimmed, pct_val)) {
            type->has_default_percent = true;
            type->default_percent = pct_val;
        } else {
            ArmorType *base = registry.find(trimmed);
            if (base && base != type) {
                for (size_t i = 0; i < registry.size(); ++i) {
                    if (&registry.at(i) == base) {
                        type->default_index = (int)i;
                        break;
                    }
                }
            }
        }
    }
    return added;
}

// Reads [AttachEffectTypes]: as upstream Phobos's Enumerable::LoadFromINIList,
// each entry's *value* names a type ("0=Haste"), whose fields are in the type's
// own section ([Haste] Duration=...), with or without the AttachEffect. prefix.
inline void load_attach_effects(IniSource const &ini)
{
    Enumerable<AttachEffectType> &registry = registries().attach_effects;
    auto field = [&](std::string const &name, char const *key) {
        std::string value = ini.read(name, std::string("AttachEffect.") + key);
        return value.empty() ? ini.read(name, key) : value;
    };
    for (std::string const &key : ini.entries("AttachEffectTypes")) {
        std::string name = ini.read("AttachEffectTypes", key);
        if (name.empty() || name == "none") continue;
        AttachEffectType &type = registry.find_or_create(name);
        type.duration = parse_int(field(name, "Duration"), type.duration);
        type.max_stack = parse_int(field(name, "MaxStack"), type.max_stack);
        type.group = parse_int(field(name, "Group"), type.group);
        type.firepower = parse_double(field(name, "FirepowerMultiplier"), type.firepower);
        type.armor = parse_double(field(name, "ArmorMultiplier"), type.armor);
        type.speed = parse_double(field(name, "SpeedMultiplier"), type.speed);
        type.rof = parse_double(field(name, "ROFMultiplier"), type.rof);
        type.disable_weapons = parse_bool(field(name, "DisableWeapons"), type.disable_weapons);
        type.animation = field(name, "Animation");
        type.cumulative = parse_bool(field(name, "Cumulative"), type.cumulative);
        type.cumulative_max_count = parse_int(field(name, "Cumulative.MaxCount"), type.cumulative_max_count);
        type.cumulative_animations_count_increment =
            parse_int(field(name, "CumulativeAnimations.CountIncrement"), type.cumulative_animations_count_increment);
        type.cumulative_animations_restart_on_change =
            parse_bool(field(name, "CumulativeAnimations.RestartOnChange"), type.cumulative_animations_restart_on_change);
        type.animation_reset_on_reapply =
            parse_bool(field(name, "Animation.ResetOnReapply"), type.animation_reset_on_reapply);
        type.powered = parse_bool(field(name, "Powered"), type.powered);
        type.discard_on = parse_discard_conditions(field(name, "DiscardOn"));
        type.discard_ammo_minimum = parse_int(field(name, "DiscardOn.Ammo.MinimumAmount"), type.discard_ammo_minimum);
        type.discard_ammo_maximum = parse_int(field(name, "DiscardOn.Ammo.MaximumAmount"), type.discard_ammo_maximum);
        type.discard_health_below = parse_double(field(name, "DiscardOn.Health.BelowPercent"), type.discard_health_below);
        type.discard_health_above = parse_double(field(name, "DiscardOn.Health.AbovePercent"), type.discard_health_above);
        type.discard_firing_count = parse_int(field(name, "DiscardOn.Firing.Count"), type.discard_firing_count);
        type.discard_received_damage_count =
            parse_int(field(name, "DiscardOn.ReceivedDamage.Count"), type.discard_received_damage_count);
        type.discard_missions = split_names(field(name, "DiscardOn.Missions"));
        type.discard_ai_missions = split_names(field(name, "DiscardOn.AIMissions"));
        type.discard_land_types = split_names(field(name, "DiscardOn.LandTypes"));
        type.discard_sequences = split_names(field(name, "DiscardOn.Sequences"));
        type.affect_types = split_names(field(name, "AffectTypes"));
        type.ignore_types = split_names(field(name, "IgnoreTypes"));
        type.weapon_range_multiplier = parse_double(field(name, "WeaponRange.Multiplier"), type.weapon_range_multiplier);
        type.weapon_range_extra = parse_double(field(name, "WeaponRange.ExtraRange"), type.weapon_range_extra);
        type.crit_multiplier = parse_double(field(name, "Crit.Multiplier"), type.crit_multiplier);
        type.crit_extra_chance = parse_double(field(name, "Crit.ExtraChance"), type.crit_extra_chance);
        type.penetrates_iron_curtain = parse_bool(field(name, "PenetratesIronCurtain"), type.penetrates_iron_curtain);
        type.penetrates_force_shield = parse_bool(field(name, "PenetratesForceShield"), type.penetrates_force_shield);
        type.unkillable = parse_bool(field(name, "Unkillable"), type.unkillable);
        type.cloakable = parse_bool(field(name, "Cloakable"), type.cloakable);
        type.force_decloak = parse_bool(field(name, "ForceDecloak"), type.force_decloak);
        type.expire_weapon_trigger_on =
            parse_expire_weapon_conditions(field(name, "ExpireWeapon.TriggerOn"));
        type.cumulative_animations.clear();
        std::string cumulative = field(name, "CumulativeAnimations");
        size_t at = 0;
        while (at < cumulative.size()) {
            size_t comma = cumulative.find(',', at);
            if (comma == std::string::npos) comma = cumulative.size();
            std::string item = cumulative.substr(at, comma - at);
            size_t first = item.find_first_not_of(" \t");
            size_t last = item.find_last_not_of(" \t");
            if (first != std::string::npos) type.cumulative_animations.push_back(item.substr(first, last - first + 1));
            at = comma + 1;
        }
    }
}

// Reads [ShieldTypes], the same way: each entry's value names a type, whose
// fields are in its own section ([MyShield] Strength=...). A missing field
// keeps the model's default.
inline void load_shield_types(IniSource const &ini)
{
    Enumerable<ShieldType> &registry = registries().shield_types;
    auto field = [&](std::string const &name, char const *key) {
        std::string value = ini.read(name, std::string("Shield.") + key);
        return value.empty() ? ini.read(name, key) : value;
    };
    auto parse_frac = [](std::string text, double fallback) {
        if (text.empty()) return fallback;
        bool percent = text.back() == '%';
        if (percent) text.pop_back();
        double value = parse_double(text, fallback);
        return percent ? value / 100.0 : value;
    };
    for (std::string const &key : ini.entries("ShieldTypes")) {
        std::string name = ini.read("ShieldTypes", key);
        if (name.empty() || name == "none") continue;
        ShieldType &type = registry.find_or_create(name);
        type.strength = parse_int(field(name, "Strength"), type.strength);
        type.initial_strength = parse_int(field(name, "InitialStrength"), type.initial_strength);
        type.armor = parse_double(field(name, "Armor"), type.armor);
        // Respawn.Rate is the timer in in-game minutes (upstream); the legacy
        // Respawn= as frames is kept when no rate is given.
        std::string respawn_rate = field(name, "Respawn.Rate");
        type.respawn = respawn_rate.empty() ? parse_int(field(name, "Respawn"), type.respawn)
                                            : (int)(parse_double(respawn_rate, 0.0) * 900.0);
        type.respawn_amount = respawn_rate.empty() ? type.respawn_amount
                                                   : parse_double(field(name, "Respawn"), type.respawn_amount);
        type.powered = parse_bool(field(name, "Powered"), type.powered);
        type.immune_to_berserk = parse_bool(field(name, "ImmuneToBerserk"), type.immune_to_berserk);
        type.received_damage_min = parse_int(field(name, "ReceivedDamage.Minimum"), type.received_damage_min);
        type.received_damage_max = parse_int(field(name, "ReceivedDamage.Maximum"), type.received_damage_max);
        auto parse_optional_bool = [](std::string const &text, int fallback) {
            if (text.empty()) return fallback;
            return parse_bool(text, fallback != 0) ? 1 : 0;
        };
        type.allow_transfer = parse_optional_bool(field(name, "AllowTransfer"), type.allow_transfer);
        type.allow_transfer_convert = parse_optional_bool(field(name, "AllowTransfer.Convert"), type.allow_transfer_convert);
        type.self_heal = parse_bool(field(name, "SelfHeal"), type.self_heal);
        type.self_heal_amount = parse_double(field(name, "SelfHealing"), type.self_heal_amount);
        type.self_heal_rate = parse_int(field(name, "SelfHealing.Rate"), type.self_heal_rate);
        type.absorb_percent = parse_frac(field(name, "AbsorbPercent"), type.absorb_percent);
        type.pass_percent = parse_frac(field(name, "PassPercent"), type.pass_percent);
        type.absorb_over_damage = parse_bool(field(name, "AbsorbOverDamage"), type.absorb_over_damage);
        type.immune_to_crit = parse_bool(field(name, "ImmuneToCrit"), type.immune_to_crit);
        type.hit_anim = field(name, "HitAnim");
        type.break_anim = field(name, "BreakAnim");
        auto read_frames = [&](char const *key, int (&frames)[3]) {
            std::string text = field(name, key);
            if (text.empty()) return;
            size_t at = 0;
            for (int i = 0; i < 3; ++i) {
                size_t comma = text.find(',', at);
                std::string part = text.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
                frames[i] = parse_int(part, -1);
                if (comma == std::string::npos) break;
                at = comma + 1;
            }
        };
        read_frames("Pips", type.pip_frame);
        read_frames("Pips.Building", type.pip_frame_building);
        type.pip_frame_building_empty = parse_int(field(name, "Pips.Building.Empty"), type.pip_frame_building_empty);
        type.pips_hide_if_no_strength = parse_bool(field(name, "Pips.HideIfNoStrength"), type.pips_hide_if_no_strength);
        type.bracket_delta = parse_int(field(name, "BracketDelta"), type.bracket_delta);
        type.condition_yellow = parse_frac(field(name, "ConditionYellow"), type.condition_yellow);
        type.condition_red = parse_frac(field(name, "ConditionRed"), type.condition_red);
    }
}

// Reads [RadiationTypes] (Phobos's main section; [RadTypes] is accepted too,
// the spelling the port's plan documents use): each entry's value names a type
// ("0=Radiation"), whose fields are in its own section ([Radiation]
// RadLevelMax=...). The default "Radiation" type is always present and reads the
// engine's own [Radiation] section, so a mod that names no type keeps the
// original's values. [Radiation]'s UseGlobalRadApplicationDelay is the global
// switch Phobos adds.
inline void load_rad_types(IniSource const &ini)
{
    RadDefaults &defaults = registries().rad_defaults;
    defaults.use_global_application_delay = parse_bool(
        ini.read("Radiation", "UseGlobalRadApplicationDelay"), defaults.use_global_application_delay);
    defaults.has_owner = parse_bool(ini.read("Radiation", "RadHasOwner"), defaults.has_owner);
    defaults.has_invoker = parse_bool(ini.read("Radiation", "RadHasInvoker"), defaults.has_invoker);

    Enumerable<RadType> &registry = registries().rad_types;
    registry.find_or_create("Radiation");
    auto load_one = [&](std::string const &name) {
        if (name.empty() || name == "none") return;
        RadType &type = registry.find_or_create(name);
        type.name = name;
        type.level_max = parse_int(ini.read(name, "RadLevelMax"), defaults.level_max);
        type.level_delay = parse_int(ini.read(name, "RadLevelDelay"), defaults.level_delay);
        type.light_delay = parse_int(ini.read(name, "RadLightDelay"), defaults.light_delay);
        type.application_delay = parse_int(ini.read(name, "RadApplicationDelay"), defaults.application_delay);
        type.duration_multiple = parse_int(ini.read(name, "RadDurationMultiple"), defaults.duration_multiple);
        type.level_factor = parse_double(ini.read(name, "RadLevelFactor"), defaults.level_factor);
        type.light_factor = parse_double(ini.read(name, "RadLightFactor"), defaults.light_factor);
        type.tint_factor = parse_double(ini.read(name, "RadTintFactor"), defaults.tint_factor);
        type.red = defaults.red;
        type.green = defaults.green;
        type.blue = defaults.blue;
        parse_rgb(ini.read(name, "RadColor"), &type.red, &type.green, &type.blue);
        std::string warhead = ini.read(name, "RadSiteWarhead");
        type.warhead = warhead.empty() ? defaults.warhead : warhead;
        type.has_owner = parse_bool(ini.read(name, "RadHasOwner"), defaults.has_owner);
        type.has_invoker = parse_bool(ini.read(name, "RadHasInvoker"), defaults.has_invoker);
    };
    auto load_list = [&](char const *section) {
        for (std::string const &key : ini.entries(section)) load_one(ini.read(section, key));
    };
    load_one("Radiation");
    load_list("RadiationTypes");
    load_list("RadTypes");
}

// Reads [LaserTrailTypes] (Phobos's section): each entry names a type whose
// fields are in its own section. Types persist across a reload (a save load
// reads the rules again), so a live trail's index stays valid.
inline void load_laser_trail_types(IniSource const &ini)
{
    Enumerable<LaserTrailType> &registry = registries().laser_trails;
    for (std::string const &key : ini.entries("LaserTrailTypes")) {
        std::string name = ini.read("LaserTrailTypes", key);
        if (name.empty() || name == "none") continue;
        LaserTrailType &type = registry.find_or_create(name);
        type.name = name;
        type.draw_type = parse_int(ini.read(name, "DrawType"), type.draw_type);
        if (type.draw_type < 0 || type.draw_type > 2) type.draw_type = 0;
        type.house_color = parse_bool(ini.read(name, "IsHouseColor"), type.house_color);
        type.alternate_color = parse_bool(ini.read(name, "IsAlternateColor"), type.alternate_color);
        parse_rgb(ini.read(name, "Color"), &type.red, &type.green, &type.blue);
        type.thickness = parse_int(ini.read(name, "Thickness"), type.thickness);
        if (type.thickness < 1) type.thickness = 1;
        type.fade_duration = parse_int(ini.read(name, "FadeDuration"), type.fade_duration);
        if (type.fade_duration < 0) type.fade_duration = 0;
        type.segment_length = parse_int(ini.read(name, "SegmentLength"), type.segment_length);
        if (type.segment_length < 0) type.segment_length = 0;
        type.ignore_vertical = parse_bool(ini.read(name, "IgnoreVertical"), type.ignore_vertical);
    }
}

}  // namespace yr_ext
