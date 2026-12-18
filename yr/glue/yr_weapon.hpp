// SPDX-License-Identifier: GPL-3.0-or-later
// The weapon extensions (Phobos, src/Ext/WeaponType): the per-weapon data our
// seams read and the pure decisions they make - laser thickness and single
// colour, beam shape, burst delays and flags, OmniFire turning, ROF jitter,
// charge-turret delays, the ExtraWarheads picker, target filters, keep-range and
// extra-range maths. Pure C++ (no game headers), host-tested by
// tests/yr_weapon_test.cpp; yr_ext_host.cpp parses and stores it.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "yr_ext.hpp"

namespace yr_ext {

// ---- AffectedTarget / AffectedHouse / AffectedVeterancy ----------------------------
// The bit values of Phobos's own enums (src/Utilities/Enum.h), so a mask parsed
// here means exactly the same as one parsed by the upstream code.
namespace target_flags {
constexpr int none = 0x0;
constexpr int land = 0x1;
constexpr int water = 0x2;
constexpr int no_content = 0x4;
constexpr int infantry = 0x8;
constexpr int unit = 0x10;
constexpr int building = 0x20;
constexpr int aircraft = 0x40;
constexpr int all = 0xFF;
constexpr int all_cells = land | water;
constexpr int all_technos = infantry | unit | building | aircraft;
constexpr int all_contents = no_content | all_technos;
}  // namespace target_flags

namespace house_flags {
constexpr int none = 0x0;
constexpr int owner = 0x1;
constexpr int allies = 0x2;
constexpr int enemies = 0x4;
constexpr int neutral = 0x8;
constexpr int team = owner | allies;
constexpr int all = 0xF;
}  // namespace house_flags

namespace veterancy_flags {
constexpr int none = 0x0;
constexpr int rookie = 0x1;
constexpr int veteran = 0x2;
constexpr int elite = 0x4;
constexpr int all = 0x7;
}  // namespace veterancy_flags

// An "infantry,units" style list of AffectedTarget names into the mask above.
inline int parse_target_flags(std::string const &text, int fallback)
{
    if (text.empty()) return fallback;
    int mask = 0;
    for (std::string const &part : split_names(text)) {
        if (same_name(part, "all")) mask |= target_flags::all;
        else if (same_name(part, "none")) mask |= target_flags::none;
        else if (same_name(part, "land")) mask |= target_flags::land;
        else if (same_name(part, "water")) mask |= target_flags::water;
        else if (same_name(part, "empty")) mask |= target_flags::no_content;
        else if (same_name(part, "infantry")) mask |= target_flags::infantry;
        else if (same_name(part, "units") || same_name(part, "unit")) mask |= target_flags::unit;
        else if (same_name(part, "buildings") || same_name(part, "building")) mask |= target_flags::building;
        else if (same_name(part, "aircraft")) mask |= target_flags::aircraft;
    }
    return mask;
}

// "owner,allies" style AffectedHouse names into the mask above.
inline int parse_house_flags(std::string const &text, int fallback)
{
    if (text.empty()) return fallback;
    int mask = 0;
    for (std::string const &part : split_names(text)) {
        if (same_name(part, "all")) mask |= house_flags::all;
        else if (same_name(part, "none")) mask |= house_flags::none;
        else if (same_name(part, "owner") || same_name(part, "self")) mask |= house_flags::owner;
        else if (same_name(part, "allies") || same_name(part, "ally")) mask |= house_flags::allies;
        else if (same_name(part, "enemies") || same_name(part, "enemy")) mask |= house_flags::enemies;
        else if (same_name(part, "neutral")) mask |= house_flags::neutral;
        else if (same_name(part, "team")) mask |= house_flags::team;
        else if (same_name(part, "others")) mask |= house_flags::all & ~house_flags::owner;
    }
    return mask;
}

// "veteran,elite" style AffectedVeterancy names into the mask above.
inline int parse_veterancy_flags(std::string const &text, int fallback)
{
    if (text.empty()) return fallback;
    int mask = 0;
    for (std::string const &part : split_names(text)) {
        if (same_name(part, "all")) mask |= veterancy_flags::all;
        else if (same_name(part, "none")) mask |= veterancy_flags::none;
        else if (same_name(part, "rookie")) mask |= veterancy_flags::rookie;
        else if (same_name(part, "veteran")) mask |= veterancy_flags::veteran;
        else if (same_name(part, "elite")) mask |= veterancy_flags::elite;
    }
    return mask;
}

// ---- small per-weapon data groups --------------------------------------------------

// ROF.RandomDelay: a one- or two-number range (Phobos's PartialVector2D<int>).
struct RofRandomDelay {
    bool present = false;
    int min = 0;
    int max = 0;
};

// One random roll for the rearm delay: the range's inclusive integer draw, or
// the single value when only one number was listed (GeneralUtils::
// GetRangedRandomOrSingleValue).
inline int rof_delay(RofRandomDelay const &delay, double roll)
{
    if (!delay.present) return 0;
    if (delay.min >= delay.max) return delay.min;
    double clamped = std::min(1.0, std::max(0.0, roll));
    int value = delay.min + (int)(clamped * (delay.max - delay.min + 1));
    return std::min(delay.max, value);
}

// Beam.Color / Duration / Amplitude / IsHouseColor: what the laser draw reads.
struct BeamData {
    bool has_color = false;
    int red = 0;
    int green = 0;
    int blue = 0;
    int duration = 15;
    double amplitude = 40.0;
    bool is_house_color = false;
};

// Strafing.*: an aircraft's repeated passes over its target.
struct StrafeData {
    bool enabled = false;
    int shots = -1;              // -1: the engine's burst count
    bool simulate_burst = false;
    bool use_ammo_per_shot = false;
    bool target_cell = false;
    int end_delay = -1;
};

// CanTarget.* and friends: the filter applied while a weapon is picked.
struct CanTargetFilter {
    int targets = target_flags::all;       // CanTarget
    int houses = house_flags::all;         // CanTargetHouses
    double min_health = 0.0;               // CanTarget.MinHealth (fraction)
    double max_health = 1.0;               // CanTarget.MaxHealth (fraction)
    int veterancy = veterancy_flags::all;  // CanTargetVeterancy
    bool iron_curtained = false;           // CanTarget.IronCurtained
    bool has_iron_curtained = false;
    bool auto_iron_curtained = false;      // AutoTarget.IronCurtained
    bool has_auto_iron_curtained = false;
    bool driver_killed = true;             // CanTarget.DriverKilled
};

// What a candidate target is, for the filter above. `houses` is the single
// relation bit of the target to the firer (owner/allies/enemies/neutral).
struct TargetInfo {
    int targets = target_flags::unit;
    int houses = house_flags::enemies;
    double health_fraction = 1.0;
    int veterancy = veterancy_flags::rookie;
    bool iron_curtained = false;
    bool driver_killed = false;
};

// Whether the filter accepts the target: every listed threshold must hold
// (Phobos's CanTarget/CanTargetHouses/health/veterancy/IronCurtained checks).
inline bool can_target(CanTargetFilter const &filter, TargetInfo const &target)
{
    if ((filter.targets & target.targets) == 0) return false;
    if ((filter.houses & target.houses) == 0) return false;
    if (target.health_fraction < filter.min_health || target.health_fraction > filter.max_health) return false;
    if ((filter.veterancy & target.veterancy) == 0) return false;
    if (target.iron_curtained && filter.has_iron_curtained && !filter.iron_curtained) return false;
    if (target.driver_killed && !filter.driver_killed) return false;
    return true;
}

// KeepRange: a weapon that holds a distance instead of closing in.
struct KeepRangeData {
    int range = 0;             // >0 minimum, <0 maximum, 0 off
    bool allow_ai = true;
    bool allow_player = true;
    int early_stop_frame = -1;
};

// The distance override (Phobos WeaponTypeExt::GetTechnoKeepRange): 0 when off
// or not allowed, a positive minimum, or a negative maximum. `eligible` is the
// caller's "infantry or unit, not transported" check; the rearm/spawn checks
// that gate the original are the seam's to make.
inline int keep_range_distance(KeepRangeData const &data, bool player_controlled, bool eligible,
                               int distance_to_target, bool has_target)
{
    if (data.range == 0 || !eligible) return 0;
    if (player_controlled ? !data.allow_player : !data.allow_ai) return 0;
    if (data.range > 0) return data.range;
    int check_range = -data.range - 128;
    if (has_target && distance_to_target >= check_range) return std::max(check_range, 443);
    return -data.range;
}

// ExtraRange.* (read from [General]): a bonus while chasing, moving-firing or
// before the first shot.
struct ExtraRangeData {
    int target_moving = -1;
    int firer_moving = -1;
    int prefiring = -1;
    bool prefiring_include_burst = false;
};

inline int extra_range(ExtraRangeData const &data, bool chasing_target, bool moving_fire,
                       bool prefiring, bool initial_burst)
{
    int range = 0;
    if (chasing_target && data.target_moving > 0) range += data.target_moving;
    if (moving_fire && data.firer_moving > 0) range += data.firer_moving;
    if (prefiring && data.prefiring > 0 && (initial_burst || data.prefiring_include_burst)) range += data.prefiring;
    return range;
}

// The weapon's full extension record. Fields the INI does not set keep the
// engine's own value (the defaults below are the engine's or Phobos's).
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

    // Parsed by the same post-load pass; wiring into the engine is the seam's.
    double disk_laser_radius = -1.0;      // DiskLaser.Radius (-1: the engine's)
    int projectile_range = 100000;        // ProjectileRange (leptons)
    bool has_projectile_range_apply_modifiers = false;
    bool projectile_range_apply_modifiers = false;
    bool has_laser_z_adjust = false;      // LaserZAdjust
    int laser_z_adjust = 0;
    bool has_ebolt_z_adjust = false;      // EBoltZAdjust
    int ebolt_z_adjust = 0;
    bool has_ebolt_z_clamp_building = false;  // EBoltZAdjust.ClampInitialDepthForBuilding
    bool ebolt_z_clamp_building = false;
    bool visual_scatter = false;         // VisualScatter
    BeamData beam;                       // Beam.Color/Duration/Amplitude/IsHouseColor
    RofRandomDelay rof_random_delay;     // ROF.RandomDelay
    std::vector<int> charge_turret_delays;  // ChargeTurret.Delays
    bool burst_fire_within_sequence = false;  // Burst.FireWithinSequence
    bool burst_no_delay = false;              // Burst.NoDelay
    bool fire_once_reset_sequence = true;     // FireOnce.ResetSequence
    bool turret_recoil_suppress = false;      // TurretRecoil.Suppress
    StrafeData strafe;                   // Strafing.*
    CanTargetFilter can_target;          // CanTarget.* / AutoTarget.*
    KeepRangeData keep_range;            // KeepRange.*
    ExtraRangeData extra_range;          // ExtraRange.* (from [General])
    int area_fire_target = 0;             // AreaFire.Target (base)
    std::string feedback_weapon;          // FeedbackWeapon (resolved by the host)
    int laser_position_update = 0;        // LaserPositionUpdate (none)
    bool has_laser_position_stop_convert = false;
    bool laser_position_stop_convert = false;
    std::string ambient_damage_warhead;   // AmbientDamage.Warhead
    bool ambient_damage_ignore_target = false;  // AmbientDamage.IgnoreTarget
    int ivan_bomb_visibility = house_flags::all;  // IvanBomb.Visibility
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

// ChargeTurret.Delays: the charge time of one burst shot (the last repeats).
inline int charge_turret_delay(std::vector<int> const &delays, int burst_index)
{
    if (delays.empty() || burst_index < 0) return -1;
    return at_or_last(delays, burst_index, -1);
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
    auto read_bool = [&](char const *key, bool fallback) {
        return parse_bool(ini.read(section, key), fallback);
    };
    std::string thickness = ini.read(section, "LaserThickness");
    out.laser_thickness = thickness.empty() ? -1 : std::atoi(thickness.c_str());
    out.single_color = read_bool("IsSingleColor", false);
    out.burst_delays = int_list(ini.read(section, "Burst.Delays"));
    out.omni_turn = read_bool("OmniFire.TurnToTarget", false);
    out.extra_warheads = split_names(ini.read(section, "ExtraWarheads"));
    out.extra_damage = int_list(ini.read(section, "ExtraWarheads.DamageOverrides"));
    out.extra_chances = fraction_list(ini.read(section, "ExtraWarheads.DetonationChances"));
    out.extra_rolls = fraction_list(ini.read(section, "ExtraWarheads.RollChances"));
    out.extra_full = bool_list(ini.read(section, "ExtraWarheads.FullDetonation"));

    // Phobos reads ExtraWarheads.RandomWeights0, ...1, ... first, then the
    // unsuffixed key overrides the first row if it is present.
    for (int n = 0;; ++n) {
        std::string row = ini.read(section, "ExtraWarheads.RandomWeights" + std::to_string(n));
        if (row.empty()) break;
        out.extra_weights.push_back(int_list(row));
    }
    std::string first_row = ini.read(section, "ExtraWarheads.RandomWeights");
    if (!first_row.empty()) {
        std::vector<int> row = int_list(first_row);
        if (out.extra_weights.empty()) out.extra_weights.push_back(std::move(row));
        else out.extra_weights[0] = std::move(row);
    }

    // The drawing and firing flags.
    out.disk_laser_radius = parse_double(ini.read(section, "DiskLaser.Radius"), -1.0);
    out.projectile_range = parse_int(ini.read(section, "ProjectileRange"), 100000);
    std::string apply_modifiers = ini.read(section, "ProjectileRange.ApplyModifiers");
    out.has_projectile_range_apply_modifiers = !apply_modifiers.empty();
    out.projectile_range_apply_modifiers = parse_bool(apply_modifiers, false);
    std::string z_adjust = ini.read(section, "LaserZAdjust");
    out.has_laser_z_adjust = !z_adjust.empty();
    out.laser_z_adjust = parse_int(z_adjust, 0);
    z_adjust = ini.read(section, "EBoltZAdjust");
    out.has_ebolt_z_adjust = !z_adjust.empty();
    out.ebolt_z_adjust = parse_int(z_adjust, 0);
    std::string clamp = ini.read(section, "EBoltZAdjust.ClampInitialDepthForBuilding");
    out.has_ebolt_z_clamp_building = !clamp.empty();
    out.ebolt_z_clamp_building = parse_bool(clamp, false);
    out.visual_scatter = read_bool("VisualScatter", false);
    std::string color = ini.read(section, "Beam.Color");
    out.beam.has_color = parse_rgb(color, &out.beam.red, &out.beam.green, &out.beam.blue);
    out.beam.duration = parse_int(ini.read(section, "Beam.Duration"), 15);
    out.beam.amplitude = parse_double(ini.read(section, "Beam.Amplitude"), 40.0);
    out.beam.is_house_color = read_bool("Beam.IsHouseColor", false);

    // ROF.RandomDelay: one value, or a "min,max" pair.
    std::vector<int> rof = int_list(ini.read(section, "ROF.RandomDelay"));
    if (!rof.empty()) {
        out.rof_random_delay.present = true;
        out.rof_random_delay.min = rof[0];
        out.rof_random_delay.max = rof.size() > 1 ? rof[1] : rof[0];
    }
    out.charge_turret_delays = int_list(ini.read(section, "ChargeTurret.Delays"));
    out.burst_fire_within_sequence = read_bool("Burst.FireWithinSequence", false);
    out.burst_no_delay = read_bool("Burst.NoDelay", false);
    out.fire_once_reset_sequence = read_bool("FireOnce.ResetSequence", true);
    out.turret_recoil_suppress = read_bool("TurretRecoil.Suppress", false);

    // Strafing.
    out.strafe.enabled = read_bool("Strafing", false);
    out.strafe.shots = parse_int(ini.read(section, "Strafing.Shots"), -1);
    out.strafe.simulate_burst = read_bool("Strafing.SimulateBurst", false);
    out.strafe.use_ammo_per_shot = read_bool("Strafing.UseAmmoPerShot", false);
    out.strafe.target_cell = read_bool("Strafing.TargetCell", false);
    out.strafe.end_delay = parse_int(ini.read(section, "Strafing.EndDelay"), -1);

    // Target filters.
    out.can_target.targets = parse_target_flags(ini.read(section, "CanTarget"), target_flags::all);
    out.can_target.houses = parse_house_flags(ini.read(section, "CanTargetHouses"), house_flags::all);
    out.can_target.min_health = parse_fraction(ini.read(section, "CanTarget.MinHealth"), 0.0);
    out.can_target.max_health = parse_fraction(ini.read(section, "CanTarget.MaxHealth"), 1.0);
    out.can_target.veterancy = parse_veterancy_flags(ini.read(section, "CanTargetVeterancy"), veterancy_flags::all);
    std::string iron = ini.read(section, "CanTarget.IronCurtained");
    out.can_target.has_iron_curtained = !iron.empty();
    out.can_target.iron_curtained = parse_bool(iron, false);
    iron = ini.read(section, "AutoTarget.IronCurtained");
    out.can_target.has_auto_iron_curtained = !iron.empty();
    out.can_target.auto_iron_curtained = parse_bool(iron, false);
    out.can_target.driver_killed = read_bool("CanTarget.DriverKilled", true);

    // KeepRange.
    out.keep_range.range = parse_int(ini.read(section, "KeepRange"), 0);
    out.keep_range.allow_ai = read_bool("KeepRange.AllowAI", true);
    out.keep_range.allow_player = read_bool("KeepRange.AllowPlayer", true);
    out.keep_range.early_stop_frame = parse_int(ini.read(section, "KeepRange.EarlyStopFrame"), -1);

    // ExtraRange lives in [General], not the weapon's section.
    out.extra_range.target_moving = parse_int(ini.read("General", "ExtraRange.TargetMoving"), -1);
    out.extra_range.firer_moving = parse_int(ini.read("General", "ExtraRange.FirerMoving"), -1);
    out.extra_range.prefiring = parse_int(ini.read("General", "ExtraRange.Prefiring"), -1);
    out.extra_range.prefiring_include_burst =
        parse_bool(ini.read("General", "ExtraRange.Prefiring.IncludeBurst"), false);

    out.area_fire_target = parse_int(ini.read(section, "AreaFire.Target"), 0);
    out.feedback_weapon = ini.read(section, "FeedbackWeapon");
    out.laser_position_update = parse_int(ini.read(section, "LaserPositionUpdate"), 0);
    std::string stop = ini.read(section, "LaserPositionUpdate.StopOnFirerConvert");
    out.has_laser_position_stop_convert = !stop.empty();
    out.laser_position_stop_convert = parse_bool(stop, false);
    out.ambient_damage_warhead = ini.read(section, "AmbientDamage.Warhead");
    out.ambient_damage_ignore_target = read_bool("AmbientDamage.IgnoreTarget", false);
    out.ivan_bomb_visibility = parse_house_flags(ini.read(section, "IvanBomb.Visibility"), house_flags::all);
}

}  // namespace yr_ext
