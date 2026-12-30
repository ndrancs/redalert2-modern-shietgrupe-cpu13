// SPDX-License-Identifier: GPL-3.0-or-later
// The warhead extensions (Phobos, src/Ext/WarheadType): the Versus table by
// armor type, Phobos's combat keys (Crit, Shield, SplashList, targeting,
// removal, damage multipliers, AttachEffect on hit) and the pure decisions
// they make. The engine's own Versus entries stay in WarheadTypeClass::Modifier;
// only the extension's are kept here. Pure C++ (no game headers), host-tested by
// tests/yr_warhead_test.cpp.
#pragma once

#include <cctype>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

#include "yr_ext.hpp"
#include "yr_ext_registry.hpp"
// The AffectedTarget/AffectedHouse/AffectedVeterancy mask vocabulary is shared
// with the weapon extensions (yr_weapon.hpp defines it once).
#include "yr_weapon.hpp"

namespace yr_ext {

// One warhead's multipliers by armor index; a missing entry is the neutral 1.0.
// Optional explicit Ares targeting flags: -1 = derive from value, 0 = false, 1 = true.
struct VersusTable {
    std::vector<double> values;
    std::vector<signed char> force_fire;
    std::vector<signed char> retaliate;
    std::vector<signed char> passive_acquire;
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
    void set_flag(int armor, int which, signed char state)
    {
        if (armor < 0) return;
        std::vector<signed char> *vec = (which == 0) ? &force_fire
                                      : (which == 1) ? &retaliate
                                      : (which == 2) ? &passive_acquire : nullptr;
        if (!vec) return;
        if ((size_t)armor >= vec->size()) vec->resize(armor + 1, -1);
        (*vec)[armor] = state;
    }
    int explicit_flag_at(int armor, int which) const
    {
        if (armor < 0) return -1;
        std::vector<signed char> const *vec = (which == 0) ? &force_fire
                                            : (which == 1) ? &retaliate
                                            : (which == 2) ? &passive_acquire : nullptr;
        if (!vec || (size_t)armor >= vec->size()) return -1;
        return (*vec)[armor];
    }
    bool empty() const { return values.empty(); }
    bool flag_at(int armor, int which) const;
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

inline bool VersusTable::flag_at(int armor, int which) const
{
    int explicit_flag = explicit_flag_at(armor, which);
    if (explicit_flag >= 0) return explicit_flag != 0;
    VersusFlags d = versus_flags(at(armor));
    return which == 0 ? d.force_fire : (which == 1 ? d.retaliate : d.passive_acquire);
}

// Reads [<warhead>] Versus.<armor>=<value> in a single pass over ini.entries(section)
// ("50%" is the fraction 0.5, as Promotable reads it) into the table, which is
// resized to the registry first (so each armor has its neutral entry). Also reads
// optional Ares explicit flags .ForceFire, .Retaliate, and .PassiveAcquire.
// Unset engine armors seed from engine_verses[0..engine_verse_count-1]; unset
// custom armors resolve literal percent defaults or walk the inheritance chain.
inline void load_versus(IniSource const &ini, std::string const &section, VersusTable &table,
                        double const *engine_verses = nullptr, int engine_verse_count = 0)
{
    Enumerable<ArmorType> const &armor = registries().armor_types;
    size_t const count = armor.size();
    table.values.assign(count, 1.0);
    table.force_fire.assign(count, -1);
    table.retaliate.assign(count, -1);
    table.passive_acquire.assign(count, -1);
    std::vector<bool> explicit_val(count, false);

    auto lower_str = [](std::string const &s) {
        std::string out = s;
        for (char &ch : out) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        return out;
    };

    static std::unordered_map<std::string, int> armor_index;
    static size_t cached_count = 0;
    static std::string cached_first, cached_last;
    std::string cur_first = count > 0 ? armor.at(0).name : "";
    std::string cur_last = count > 0 ? armor.at(count - 1).name : "";
    if (cached_count != count || cached_first != cur_first || cached_last != cur_last) {
        armor_index.clear();
        armor_index.reserve(count * 2 + 1);
        for (size_t i = 0; i < count; ++i) {
            armor_index[lower_str(armor.at(i).name)] = (int)i;
        }
        cached_count = count;
        cached_first = std::move(cur_first);
        cached_last = std::move(cur_last);
    }

    for (std::string const &key : ini.entries(section)) {
        if (key.size() <= 7) continue;
        std::string lk = lower_str(key);
        if (lk.compare(0, 7, "versus.") != 0) continue;
        std::string rest = lk.substr(7);
        int which = -1;
        if (rest.size() > 10 && rest.compare(rest.size() - 10, 10, ".forcefire") == 0) {
            rest.resize(rest.size() - 10);
            which = 0;
        } else if (rest.size() > 10 && rest.compare(rest.size() - 10, 10, ".retaliate") == 0) {
            rest.resize(rest.size() - 10);
            which = 1;
        } else if (rest.size() > 15 && rest.compare(rest.size() - 15, 15, ".passiveacquire") == 0) {
            rest.resize(rest.size() - 15);
            which = 2;
        }
        auto it = armor_index.find(rest);
        if (it == armor_index.end()) continue;
        int idx = it->second;
        std::string text = ini.read(section, key);
        if (text.empty()) continue;
        if (which >= 0) {
            table.set_flag(idx, which, parse_bool(text, true) ? 1 : 0);
        } else {
            bool percent = text.back() == '%';
            std::string num_text = percent ? text.substr(0, text.size() - 1) : text;
            if (!num_text.empty()) {
                char *end = nullptr;
                double parsed = std::strtod(num_text.c_str(), &end);
                if (end && end != num_text.c_str() && *end == '\0') {
                    table.set(idx, percent ? parsed / 100.0 : parsed);
                    explicit_val[(size_t)idx] = true;
                }
            }
        }
    }

    if (engine_verses && engine_verse_count > 0) {
        size_t lim = (size_t)engine_verse_count < count ? (size_t)engine_verse_count : count;
        for (size_t i = 0; i < lim; ++i) {
            if (!explicit_val[i]) table.values[i] = engine_verses[i];
        }
    }

    for (size_t i = 0; i < count; ++i) {
        if (explicit_val[i]) continue;
        ArmorType const &a = armor.at(i);
        if (a.has_default_percent) {
            table.values[i] = a.default_percent;
        } else if (a.default_index >= 0) {
            int cur = a.default_index;
            for (int hops = 0; hops < 32 && cur >= 0 && (size_t)cur < count; ++hops) {
                if (explicit_val[(size_t)cur]) {
                    table.values[i] = table.values[(size_t)cur];
                    for (int w = 0; w < 3; ++w) {
                        int cf = table.explicit_flag_at(cur, w);
                        if (table.explicit_flag_at((int)i, w) < 0 && cf >= 0) {
                            table.set_flag((int)i, w, (signed char)cf);
                        }
                    }
                    break;
                }
                ArmorType const &base = armor.at((size_t)cur);
                if (base.has_default_percent) {
                    table.values[i] = base.default_percent;
                    break;
                }
                if (base.default_index >= 0) {
                    cur = base.default_index;
                    continue;
                }
                if (engine_verses && cur < engine_verse_count) {
                    table.values[i] = engine_verses[cur];
                }
                break;
            }
        }
    }
}

// Phobos WarheadType combat extensions: critical hits, shield
// penetration/break, house targeting, nonprovocative, transact money,
// on-hit AttachEffect attach/remove lists, animation lists, removals and
// the per-relation damage multipliers.
struct WarheadExtData {
    // Existing combat extensions.
    double crit_chance = 0.0;        // Crit.Chance (0.0..1.0)
    int crit_extra_damage = 0;       // Crit.ExtraDamage
    bool crit_affects_infantry = true;
    bool crit_affects_unit = true;
    bool crit_affects_building = true;
    bool crit_affects_aircraft = true;
    bool shield_penetrate = false;   // Shield.Penetrate
    bool shield_break = false;       // Shield.Break
    bool affects_enemies = true;     // AffectsEnemies (default yes)
    bool has_affects_owner = false;
    bool affects_owner = true;       // AffectsOwner (default yes)
    bool nonprovocative = false;     // Nonprovocative (skip House::Add_Anger)
    int transact_money = 0;          // TransactMoney (credit/debit attacker house)
    int attach_duration = 0;        // AttachEffect.Duration (0 = type default)
    std::vector<std::string> attach_effects;  // AttachEffect.AttachTypes
    std::vector<int> attach_duration_overrides; // AttachEffect.DurationOverrides, aligned with AttachTypes
    std::vector<std::string> remove_effects;  // AttachEffect.RemoveTypes
    std::vector<int> remove_groups;           // AttachEffect.RemoveGroups

    // The rest of the warhead model (parsed here, wired by a seam when one owns it).
    int reveal = 0;                  // Reveal
    int create_gap = 0;               // CreateGap
    std::vector<std::string> splash_list;   // SplashList (anim names)
    bool splash_pick_random = false;  // SplashList.PickRandom
    bool splash_create_all = false;   // SplashList.CreateAll
    int splash_interval = 0;          // SplashList.CreationInterval
    int splash_scatter_min = 0;       // SplashList.ScatterMin
    int splash_scatter_max = 0;       // SplashList.ScatterMax
    bool anim_pick_random = false;    // AnimList.PickRandom
    bool anim_create_all = false;     // AnimList.CreateAll
    int anim_interval = 0;            // AnimList.CreationInterval
    int anim_scatter_min = 0;         // AnimList.ScatterMin
    int anim_scatter_max = 0;         // AnimList.ScatterMax
    bool has_create_anims_on_zero_damage = false;  // CreateAnimsOnZeroDamage
    bool create_anims_on_zero_damage = false;
    bool conventional_ignore_units = false;        // Conventional.IgnoreUnits
    bool remove_disguise = false;     // RemoveDisguise
    bool remove_mind_control = false; // RemoveMindControl
    bool has_remove_mind_control_silent = false;
    bool remove_mind_control_silent = false;  // RemoveMindControl.Silent
    bool remove_parasite = false;     // RemoveParasite
    bool has_remove_parasite = false;
    std::vector<std::string> remove_parasite_allow;     // RemoveParasite.Allow
    std::vector<std::string> remove_parasite_disallow;  // RemoveParasite.Disallow
    bool has_decloak_damaged_targets = false;
    bool decloak_damaged_targets = false;  // DecloakDamagedTargets
    bool penetrates_iron_curtain = false;  // PenetratesIronCurtain
    bool penetrates_force_shield = false;  // PenetratesForceShield
    double rocker_amplitude_multiplier = 1.0;  // Rocker.AmplitudeMultiplier
    bool has_rocker_amplitude_override = false;
    int rocker_amplitude_override = 0;          // Rocker.AmplitudeOverride
    bool temporal_apply_versus = false;         // Temporal.ApplyVersus
    bool temporal_apply_multiplier = false;     // Temporal.ApplyMultiplier
    std::string crit_warhead;        // Crit.Warhead (resolved by the host)
    bool crit_warhead_full_detonation = false;  // Crit.Warhead.FullDetonation
    double crit_affects_below_percent = 1.0;    // Crit.AffectsBelowPercent
    double crit_affects_above_percent = 0.0;    // Crit.AffectsAbovePercent
    std::string return_warhead;      // ReturnWarhead
    int return_warhead_damage = 0;    // ReturnWarhead.Damage
    double return_warhead_chance = 1.0;  // ReturnWarhead.Chance
    bool return_warhead_full_detonation = false;
    bool affects_air = true;         // AffectsAir
    bool affects_ground = true;      // AffectsGround
    bool cell_spread_cylinder = false;  // CellSpread.Cylinder
    bool has_allow_damage_on_self = false;
    bool allow_damage_on_self = false;  // AllowDamageOnSelf
    bool allow_zero_damage = false;     // AllowZeroDamage (Phobos: allow 0-damage warhead detonation)
    int cell_spread_max_affect = -1;    // CellSpread.MaxAffect (Phobos: cap AoE targets per detonation)
    bool has_merge_building_damage = false;
    bool merge_building_damage = true;  // MergeBuildingDamage
    double damage_owner_multiplier = 1.0;    // DamageOwnerMultiplier
    double damage_allies_multiplier = 1.0;   // DamageAlliesMultiplier
    double damage_enemies_multiplier = 1.0;  // DamageEnemiesMultiplier
    double damage_owner_multiplier_berzerk = 1.0;
    double damage_allies_multiplier_berzerk = 1.0;
    double damage_enemies_multiplier_berzerk = 1.0;
    double damage_source_health_multiplier = 1.0;  // DamageSourceHealthMultiplier
    double damage_target_health_multiplier = 1.0;  // DamageTargetHealthMultiplier

    // Target gating (WarheadTypeExt::CanAffectTarget/CanTargetHouse).
    double affects_below_percent = 1.0;  // AffectsBelowPercent
    double affects_above_percent = 0.0;  // AffectsAbovePercent
    int affects_veterancy = veterancy_flags::all;  // AffectsVeterancy
    bool affects_neutral = true;         // AffectsNeutral
    bool affects_invoker_only = false;   // AffectsInvokerOnly
    bool affects_invoker_only_reverse = false;  // AffectsInvokerOnly.Reverse
    bool has_affects_invoker_only_ignore = false;
    bool affects_invoker_only_ignore = false;   // AffectsInvokerOnly.IgnoreInvokerState
    int airstrike_targets = target_flags::building;  // AirstrikeTargets
    bool effects_require_verses = false;  // EffectsRequireVerses

    bool has_any() const
    {
        return crit_chance > 0.0 || crit_extra_damage != 0 || shield_penetrate || shield_break ||
               !affects_enemies || !affects_owner || nonprovocative || transact_money != 0 ||
               !attach_effects.empty() || !remove_effects.empty() || !remove_groups.empty() ||
               reveal != 0 || create_gap != 0 || !splash_list.empty() || remove_disguise ||
               remove_mind_control || remove_parasite || penetrates_iron_curtain ||
               !affects_air || !affects_ground || cell_spread_cylinder ||
               damage_owner_multiplier != 1.0 || damage_allies_multiplier != 1.0 ||
               damage_enemies_multiplier != 1.0 || !return_warhead.empty() || !crit_warhead.empty() ||
               allow_zero_damage || cell_spread_max_affect > 0;
    }
};

// Whether a critical hit may apply to a target at this health fraction
// (Crit.AffectsAbovePercent .. Crit.AffectsBelowPercent).
inline bool crit_health_allowed(WarheadExtData const &data, double health_fraction)
{
    return health_fraction >= data.crit_affects_above_percent &&
           health_fraction <= data.crit_affects_below_percent;
}

// The damage multiplier by the victim's relation to the warhead's owner: one of
// the three flags is set; a berzerk attacker uses the *.Berzerk values.
inline double house_damage_multiplier(WarheadExtData const &data, bool owner, bool ally, bool enemy,
                                      bool berzerk)
{
    if (owner) return berzerk ? data.damage_owner_multiplier_berzerk : data.damage_owner_multiplier;
    if (ally) return berzerk ? data.damage_allies_multiplier_berzerk : data.damage_allies_multiplier;
    if (enemy) return berzerk ? data.damage_enemies_multiplier_berzerk : data.damage_enemies_multiplier;
    return 1.0;
}

// Whether the warhead may damage an object at this height (AffectsAir/Ground).
inline bool affects_height(WarheadExtData const &data, bool in_air)
{
    return in_air ? data.affects_air : data.affects_ground;
}

// What a candidate target is, for the warhead's target gate.
struct WarheadTargetInfo {
    double health_fraction = 1.0;
    int veterancy = veterancy_flags::rookie;
    bool is_invoker = false;
    bool invoker_exists = false;
    bool in_air = false;
};

// WarheadTypeExt::CanAffectTarget's pure part: the health threshold, the
// veterancy mask, AffectsInvokerOnly and - only when EffectsRequireVerses -
// the air/ground check. The versus-armor test stays with the caller that owns
// the armor table.
inline bool can_affect_target(WarheadExtData const &data, WarheadTargetInfo const &target,
                              bool rules_ignore_invoker_state)
{
    if (target.health_fraction < data.affects_above_percent ||
        target.health_fraction > data.affects_below_percent)
        return false;
    if ((data.affects_veterancy & target.veterancy) == 0) return false;
    if (data.affects_invoker_only) {
        if (target.invoker_exists) {
            bool allowed = data.affects_invoker_only_reverse ? !target.is_invoker : target.is_invoker;
            if (!allowed) return false;
        } else {
            bool ignore = data.has_affects_invoker_only_ignore ? data.affects_invoker_only_ignore
                                                              : rules_ignore_invoker_state;
            if (!ignore) return false;
        }
    }
    if (!data.effects_require_verses) return true;
    if (target.in_air && !data.affects_air) return false;
    if (!target.in_air && !data.affects_ground) return false;
    return true;
}

// WarheadTypeExt::CanTargetHouse: neutral filtering, owner, allies, enemies.
// `is_allied` is HouseClass::IsAlliedWith(target) and `affects_allies` the
// engine warhead's own AffectsAllies (AffectsOwner falls back to it when the
// INI does not set it).
inline bool can_target_house(WarheadExtData const &data, bool target_is_neutral, bool target_is_owner,
                             bool is_allied, bool affects_allies)
{
    if (!data.affects_neutral && target_is_neutral) return false;
    bool affects_owner = data.has_affects_owner ? data.affects_owner : affects_allies;
    if (affects_owner && target_is_owner) return true;
    if (affects_allies && is_allied) return !target_is_owner;
    if (data.affects_enemies && !is_allied) return true;
    return false;
}

// The animation index a splash list picks for a damage value and list size
// (Phobos: min(size*35-1, damage)/35, or a random entry when PickRandom).
inline int splash_anim_index(WarheadExtData const &data, int damage, int list_size, unsigned random)
{
    if (list_size <= 0) return -1;
    if (data.splash_pick_random) return (int)(random % (unsigned)list_size);
    int scaled = list_size * 35 - 1;
    int clamped = damage > 0 ? (damage < scaled ? damage : scaled) : 0;
    return clamped / 35;
}

inline void load_warhead_ext(IniSource const &ini, std::string const &section, WarheadExtData &out)
{
    out = WarheadExtData{};
    out.crit_chance = parse_fraction(ini.read(section, "Crit.Chance"), 0.0);
    if (out.crit_chance < 0.0) out.crit_chance = 0.0;
    if (out.crit_chance > 1.0) out.crit_chance = 1.0;
    out.crit_extra_damage = parse_int(ini.read(section, "Crit.ExtraDamage"), 0);
    std::vector<std::string> crit_targets = split_names(ini.read(section, "Crit.Affects"));
    if (!crit_targets.empty()) {
        out.crit_affects_infantry = false;
        out.crit_affects_unit = false;
        out.crit_affects_building = false;
        out.crit_affects_aircraft = false;
        for (std::string const &t : crit_targets) {
            if (same_name(t, "all")) {
                out.crit_affects_infantry = out.crit_affects_unit = out.crit_affects_building = out.crit_affects_aircraft = true;
            } else if (same_name(t, "infantry")) {
                out.crit_affects_infantry = true;
            } else if (same_name(t, "units") || same_name(t, "unit")) {
                out.crit_affects_unit = true;
            } else if (same_name(t, "buildings") || same_name(t, "building")) {
                out.crit_affects_building = true;
            } else if (same_name(t, "aircraft")) {
                out.crit_affects_aircraft = true;
            }
        }
    }
    out.shield_penetrate = parse_bool(ini.read(section, "Shield.Penetrate"), false);
    out.shield_break = parse_bool(ini.read(section, "Shield.Break"), false);
    out.affects_enemies = parse_bool(ini.read(section, "AffectsEnemies"), true);
    std::string owner_text = ini.read(section, "AffectsOwner");
    out.has_affects_owner = !owner_text.empty();
    out.affects_owner = parse_bool(owner_text, true);
    out.nonprovocative = parse_bool(ini.read(section, "Nonprovocative"), false);
    out.transact_money = parse_int(ini.read(section, "TransactMoney"), 0);
    out.attach_duration = parse_int(ini.read(section, "AttachEffect.Duration"), 0);
    out.attach_effects = split_names(ini.read(section, "AttachEffect.AttachTypes"));
    for (std::string const &token : split_names(ini.read(section, "AttachEffect.DurationOverrides")))
        out.attach_duration_overrides.push_back(parse_int(token, 0));
    out.remove_effects = split_names(ini.read(section, "AttachEffect.RemoveTypes"));
    for (std::string const &token : split_names(ini.read(section, "AttachEffect.RemoveGroups"))) {
        int group = parse_int(token, -1);
        if (group >= 0) out.remove_groups.push_back(group);
    }

    auto read_bool = [&](char const *key, bool fallback) {
        return parse_bool(ini.read(section, key), fallback);
    };

    out.reveal = parse_int(ini.read(section, "Reveal"), 0);
    out.create_gap = parse_int(ini.read(section, "CreateGap"), 0);
    out.splash_list = split_names(ini.read(section, "SplashList"));
    out.splash_pick_random = read_bool("SplashList.PickRandom", false);
    out.splash_create_all = read_bool("SplashList.CreateAll", false);
    out.splash_interval = parse_int(ini.read(section, "SplashList.CreationInterval"), 0);
    out.splash_scatter_min = parse_int(ini.read(section, "SplashList.ScatterMin"), 0);
    out.splash_scatter_max = parse_int(ini.read(section, "SplashList.ScatterMax"), 0);
    out.anim_pick_random = read_bool("AnimList.PickRandom", false);
    out.anim_create_all = read_bool("AnimList.CreateAll", false);
    out.anim_interval = parse_int(ini.read(section, "AnimList.CreationInterval"), 0);
    out.anim_scatter_min = parse_int(ini.read(section, "AnimList.ScatterMin"), 0);
    out.anim_scatter_max = parse_int(ini.read(section, "AnimList.ScatterMax"), 0);
    std::string text = ini.read(section, "CreateAnimsOnZeroDamage");
    out.has_create_anims_on_zero_damage = !text.empty();
    out.create_anims_on_zero_damage = parse_bool(text, false);
    out.conventional_ignore_units = read_bool("Conventional.IgnoreUnits", false);
    out.remove_disguise = read_bool("RemoveDisguise", false);
    out.remove_mind_control = read_bool("RemoveMindControl", false);
    text = ini.read(section, "RemoveMindControl.Silent");
    out.has_remove_mind_control_silent = !text.empty();
    out.remove_mind_control_silent = parse_bool(text, false);
    text = ini.read(section, "RemoveParasite");
    out.has_remove_parasite = !text.empty();
    out.remove_parasite = parse_bool(text, false);
    out.remove_parasite_allow = split_names(ini.read(section, "RemoveParasite.Allow"));
    out.remove_parasite_disallow = split_names(ini.read(section, "RemoveParasite.Disallow"));
    text = ini.read(section, "DecloakDamagedTargets");
    out.has_decloak_damaged_targets = !text.empty();
    out.decloak_damaged_targets = parse_bool(text, false);
    out.penetrates_iron_curtain = read_bool("PenetratesIronCurtain", false);
    out.penetrates_force_shield = read_bool("PenetratesForceShield", false);
    out.rocker_amplitude_multiplier = parse_double(ini.read(section, "Rocker.AmplitudeMultiplier"), 1.0);
    text = ini.read(section, "Rocker.AmplitudeOverride");
    out.has_rocker_amplitude_override = !text.empty();
    out.rocker_amplitude_override = parse_int(text, 0);
    out.temporal_apply_versus = read_bool("Temporal.ApplyVersus", false);
    out.temporal_apply_multiplier = read_bool("Temporal.ApplyMultiplier", false);
    out.crit_warhead = ini.read(section, "Crit.Warhead");
    out.crit_warhead_full_detonation = read_bool("Crit.Warhead.FullDetonation", false);
    out.crit_affects_below_percent = parse_fraction(ini.read(section, "Crit.AffectsBelowPercent"), 1.0);
    out.crit_affects_above_percent = parse_fraction(ini.read(section, "Crit.AffectsAbovePercent"), 0.0);
    out.return_warhead = ini.read(section, "ReturnWarhead");
    out.return_warhead_damage = parse_int(ini.read(section, "ReturnWarhead.Damage"), 0);
    out.return_warhead_chance = parse_fraction(ini.read(section, "ReturnWarhead.Chance"), 1.0);
    out.return_warhead_full_detonation = read_bool("ReturnWarhead.FullDetonation", false);
    out.affects_air = read_bool("AffectsAir", true);
    out.affects_ground = read_bool("AffectsGround", true);
    out.cell_spread_cylinder = read_bool("CellSpread.Cylinder", false);
    text = ini.read(section, "AllowDamageOnSelf");
    out.has_allow_damage_on_self = !text.empty();
    out.allow_damage_on_self = parse_bool(text, false);
    out.allow_zero_damage = read_bool("AllowZeroDamage", false);
    out.cell_spread_max_affect = parse_int(ini.read(section, "CellSpread.MaxAffect"), -1);
    text = ini.read(section, "MergeBuildingDamage");
    out.has_merge_building_damage = !text.empty();
    out.merge_building_damage = parse_bool(text, true);
    out.damage_owner_multiplier = parse_double(ini.read(section, "DamageOwnerMultiplier"), 1.0);
    out.damage_allies_multiplier = parse_double(ini.read(section, "DamageAlliesMultiplier"), 1.0);
    out.damage_enemies_multiplier = parse_double(ini.read(section, "DamageEnemiesMultiplier"), 1.0);
    out.damage_owner_multiplier_berzerk = parse_double(ini.read(section, "DamageOwnerMultiplier.Berzerk"), 1.0);
    out.damage_allies_multiplier_berzerk = parse_double(ini.read(section, "DamageAlliesMultiplier.Berzerk"), 1.0);
    out.damage_enemies_multiplier_berzerk = parse_double(ini.read(section, "DamageEnemiesMultiplier.Berzerk"), 1.0);
    out.damage_source_health_multiplier = parse_double(ini.read(section, "DamageSourceHealthMultiplier"), 1.0);
    out.damage_target_health_multiplier = parse_double(ini.read(section, "DamageTargetHealthMultiplier"), 1.0);

    // Target gating.
    out.affects_below_percent = parse_fraction(ini.read(section, "AffectsBelowPercent"), 1.0);
    out.affects_above_percent = parse_fraction(ini.read(section, "AffectsAbovePercent"), 0.0);
    out.affects_veterancy = parse_veterancy_flags(ini.read(section, "AffectsVeterancy"), veterancy_flags::all);
    out.affects_neutral = read_bool("AffectsNeutral", true);
    out.affects_invoker_only = read_bool("AffectsInvokerOnly", false);
    out.affects_invoker_only_reverse = read_bool("AffectsInvokerOnly.Reverse", false);
    text = ini.read(section, "AffectsInvokerOnly.IgnoreInvokerState");
    out.has_affects_invoker_only_ignore = !text.empty();
    out.affects_invoker_only_ignore = parse_bool(text, false);
    out.airstrike_targets = parse_target_flags(ini.read(section, "AirstrikeTargets"), target_flags::building);
    out.effects_require_verses = read_bool("EffectsRequireVerses", false);
}

}  // namespace yr_ext
