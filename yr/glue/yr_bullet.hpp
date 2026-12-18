// SPDX-License-Identifier: GPL-3.0-or-later
// The BulletType extension model (Phobos, src/Ext/BulletType/Body.cpp): the
// per-bullet-type keys and the pure maths the flight/detonation seams need -
// gravity, terrain subjects, scatter, parachute fall, airburst/self-retarget.
// Trajectories themselves live in yr_trajectory.hpp. Pure C++ (no game
// headers), host-tested by tests/yr_bullet_test.cpp.
#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "yr_ext.hpp"

namespace yr_ext {

// One bullet type's [<BulletType>] extension record.
struct BulletExtData {
    std::string armor;                 // Armor (an armor type name)
    bool has_armor = false;
    bool interceptable = false;        // Interceptable
    bool has_interceptable = false;
    bool interceptable_delete_on_intercept = false;  // Interceptable.DeleteOnIntercept
    std::string interceptable_weapon;  // Interceptable.WeaponOverride
    bool aa_only = false;             // AAOnly
    bool has_gravity = false;          // Gravity
    double gravity = 0.0;
    bool has_vertical_aircraft_fix = false;  // Vertical.AircraftFix
    bool vertical_aircraft_fix = false;
    bool has_vertical_initial_facing = false;  // VerticalInitialFacing
    bool vertical_initial_facing = false;

    bool has_subject_to_land = false;  // SubjectToLand
    bool subject_to_land = false;
    bool subject_to_land_detonate = true;  // SubjectToLand.Detonate
    bool has_subject_to_water = false;     // SubjectToWater
    bool subject_to_water = false;
    bool subject_to_water_detonate = true;  // SubjectToWater.Detonate
    bool subject_to_ground = false;         // SubjectToGround

    int cluster_scatter_min = 256;     // ClusterScatter.Min
    int cluster_scatter_max = 512;     // ClusterScatter.Max
    bool splits = false;              // Splits
    double airburst_spread = 1.5;      // AirburstSpread
    double retarget_accuracy = 0.0;    // RetargetAccuracy
    bool retarget_self = true;         // RetargetSelf
    double retarget_self_probability = 0.5;  // RetargetSelf.Probability
    bool has_around_target = false;    // AroundTarget
    bool around_target = false;
    bool has_airburst_use_cluster = false;  // Airburst.UseCluster
    bool airburst_use_cluster = false;
    bool airburst_random_clusters = false;  // Airburst.RandomClusters
    bool airburst_target_as_source = false; // Airburst.TargetAsSource
    bool splits_allow_repeat_targets = false;  // Splits.AllowRepeatTargets
    int splits_target_cell_range = 3;  // Splits.TargetCellRange
    bool splits_use_weapon_targeting = false;  // Splits.UseWeaponTargeting

    bool has_shrapnel_affects_ground = false;  // Shrapnel.AffectsGround
    bool shrapnel_affects_ground = false;
    bool has_shrapnel_affects_buildings = false;  // Shrapnel.AffectsBuildings
    bool shrapnel_affects_buildings = false;
    bool has_shrapnel_use_weapon_targeting = false;
    bool shrapnel_use_weapon_targeting = false;
    bool has_shrapnel_ignore_hit_buildings = false;
    bool shrapnel_ignore_hit_buildings = false;
    bool has_shrapnel_obey_warhead_conditions = false;
    bool shrapnel_obey_warhead_conditions = false;

    std::string return_weapon;         // ReturnWeapon
    bool has_return_weapon_apply_firepower = false;
    bool return_weapon_apply_firepower = false;

    bool parachuted = false;          // Parachuted
    int parachuted_fall_rate = 1;      // Parachuted.FallRate
    bool has_parachuted_max_fall_rate = false;
    int parachuted_max_fall_rate = 0;  // Parachuted.MaxFallRate
    std::string bomb_parachute;        // BombParachute

    int z_adjust = 0;                 // ZAdjust
    bool has_missile_keep_target_coord = false;  // MissileKeepTargetCoord
    bool missile_keep_target_coord = false;
    bool has_missile_safety_altitude = false;    // MissileSafetyAltitude
    int missile_safety_altitude = 0;
    bool has_ballistic_scatter_min = false;      // BallisticScatter.Min
    int ballistic_scatter_min = 0;
    bool has_ballistic_scatter_max = false;      // BallisticScatter.Max
    int ballistic_scatter_max = 0;

    bool has_arcing_allow_elevation_inaccuracy = false;  // Arcing.AllowElevationInaccuracy
    bool arcing_allow_elevation_inaccuracy = false;
    bool has_arcing_consider_building_foundation = false;
    bool arcing_consider_building_foundation = false;

    // Airburst/cluster extras of this batch.
    bool has_airburst_target_as_source_skip_height = false;
    bool airburst_target_as_source_skip_height = false;  // Airburst.TargetAsSource.SkipHeight
    int splits_targeting_distance = 1280;                // Splits.TargetingDistance
    bool has_splits_targeting_distance_cylindrical = false;
    bool splits_targeting_distance_cylindrical = false;  // Splits.TargetingDistance.Cylindrical
    bool has_airburst_weapon_apply_firepower = false;
    bool airburst_weapon_apply_firepower = false;         // AirburstWeapon.ApplyFirepowerMult
    int airburst_weapon_source_scatter_min = 0;           // AirburstWeapon.SourceScatterMin
    int airburst_weapon_source_scatter_max = 0;           // AirburstWeapon.SourceScatterMax
    bool has_airburst_weapon_use_firing_effects = false;
    bool airburst_weapon_use_firing_effects = false;      // AirburstWeapon.UseFiringEffects
    bool has_airburst_weapon_head_to_target = false;
    bool airburst_weapon_head_to_target = false;          // AirburstWeapon.HeadToTarget
    int airburst_weapon_radial_fire_segments = 0;         // AirburstWeapon.RadialFireSegments
};

// The gravity a bullet flies under (Phobos BulletTypeExt::GetAdjustedGravity):
// the type's Gravity or the rules' own, halved for a floater.
inline double adjusted_gravity(BulletExtData const &data, double rules_gravity, bool floater)
{
    double value = data.has_gravity ? data.gravity : rules_gravity;
    return floater ? value * 0.5 : value;
}

// A cluster's scatter distance in leptons: the inclusive range draw, or the
// minimum when the range is empty or inverted.
inline int cluster_scatter(BulletExtData const &data, double roll)
{
    if (data.cluster_scatter_min >= data.cluster_scatter_max) return data.cluster_scatter_min;
    double clamped = std::min(1.0, std::max(0.0, roll));
    int value = data.cluster_scatter_min +
                (int)(clamped * (data.cluster_scatter_max - data.cluster_scatter_min + 1));
    return std::min(data.cluster_scatter_max, value);
}

// The airburst source scatter in leptons (AirburstWeapon.SourceScatterMin/Max),
// with the same inclusive draw as the cluster scatter.
inline int airburst_source_scatter(BulletExtData const &data, double roll)
{
    if (data.airburst_weapon_source_scatter_min >= data.airburst_weapon_source_scatter_max)
        return data.airburst_weapon_source_scatter_min;
    int low = data.airburst_weapon_source_scatter_min;
    int high = data.airburst_weapon_source_scatter_max;
    double clamped = std::min(1.0, std::max(0.0, roll));
    int value = low + (int)(clamped * (high - low + 1));
    return std::min(high, value);
}

// Whether an airburst cluster may retarget its own source (RetargetSelf and
// RetargetSelf.Probability).
inline bool retarget_self(BulletExtData const &data, double roll)
{
    return data.retarget_self && roll <= data.retarget_self_probability;
}

// What a split projectile does when it reaches terrain: whether it detonates
// there at all (`detonate`) given the type's SubjectTo* keys and the rules'
// defaults. `is_land`/`is_water` describe the cell it hit.
inline bool subject_to_terrain(BulletExtData const &data, bool is_land, bool is_water,
                               bool rules_subject_to_land, bool rules_subject_to_water,
                               bool *detonate)
{
    bool subject = true;
    bool explode = true;
    if (is_land) {
        subject = data.has_subject_to_land ? data.subject_to_land : rules_subject_to_land;
        explode = data.subject_to_land_detonate;
    } else if (is_water) {
        subject = data.has_subject_to_water ? data.subject_to_water : rules_subject_to_water;
        explode = data.subject_to_water_detonate;
    }
    if (detonate) *detonate = subject && explode;
    return subject;
}

inline void load_bullet_ext(IniSource const &ini, std::string const &section, BulletExtData &out)
{
    out = BulletExtData{};
    auto read_bool = [&](char const *key, bool fallback) {
        return parse_bool(ini.read(section, key), fallback);
    };
    auto read_nullable_bool = [&](char const *key, bool &has, bool &value) {
        std::string text = ini.read(section, key);
        has = !text.empty();
        value = parse_bool(text, false);
    };
    auto read_nullable_int = [&](char const *key, bool &has, int &value) {
        std::string text = ini.read(section, key);
        has = !text.empty();
        value = parse_int(text, 0);
    };

    out.armor = ini.read(section, "Armor");
    out.has_armor = !out.armor.empty();
    read_nullable_bool("Interceptable", out.has_interceptable, out.interceptable);
    out.interceptable_delete_on_intercept = read_bool("Interceptable.DeleteOnIntercept", false);
    out.interceptable_weapon = ini.read(section, "Interceptable.WeaponOverride");
    out.aa_only = read_bool("AAOnly", false);
    std::string gravity = ini.read(section, "Gravity");
    out.has_gravity = !gravity.empty();
    out.gravity = parse_double(gravity, 0.0);
    read_nullable_bool("Vertical.AircraftFix", out.has_vertical_aircraft_fix, out.vertical_aircraft_fix);
    read_nullable_bool("VerticalInitialFacing", out.has_vertical_initial_facing, out.vertical_initial_facing);

    read_nullable_bool("SubjectToLand", out.has_subject_to_land, out.subject_to_land);
    out.subject_to_land_detonate = read_bool("SubjectToLand.Detonate", true);
    read_nullable_bool("SubjectToWater", out.has_subject_to_water, out.subject_to_water);
    out.subject_to_water_detonate = read_bool("SubjectToWater.Detonate", true);
    out.subject_to_ground = read_bool("SubjectToGround", false);

    out.cluster_scatter_min = parse_int(ini.read(section, "ClusterScatter.Min"), 256);
    out.cluster_scatter_max = parse_int(ini.read(section, "ClusterScatter.Max"), 512);
    out.splits = read_bool("Splits", false);
    out.airburst_spread = parse_double(ini.read(section, "AirburstSpread"), 1.5);
    out.retarget_accuracy = parse_double(ini.read(section, "RetargetAccuracy"), 0.0);
    out.retarget_self = read_bool("RetargetSelf", true);
    out.retarget_self_probability = parse_double(ini.read(section, "RetargetSelf.Probability"), 0.5);
    read_nullable_bool("AroundTarget", out.has_around_target, out.around_target);
    read_nullable_bool("Airburst.UseCluster", out.has_airburst_use_cluster, out.airburst_use_cluster);
    out.airburst_random_clusters = read_bool("Airburst.RandomClusters", false);
    out.airburst_target_as_source = read_bool("Airburst.TargetAsSource", false);
    out.splits_allow_repeat_targets = read_bool("Splits.AllowRepeatTargets", false);
    out.splits_target_cell_range = parse_int(ini.read(section, "Splits.TargetCellRange"), 3);
    out.splits_use_weapon_targeting = read_bool("Splits.UseWeaponTargeting", false);

    read_nullable_bool("Shrapnel.AffectsGround", out.has_shrapnel_affects_ground, out.shrapnel_affects_ground);
    read_nullable_bool("Shrapnel.AffectsBuildings", out.has_shrapnel_affects_buildings, out.shrapnel_affects_buildings);
    read_nullable_bool("Shrapnel.UseWeaponTargeting", out.has_shrapnel_use_weapon_targeting, out.shrapnel_use_weapon_targeting);
    read_nullable_bool("Shrapnel.IgnoreHitBuildings", out.has_shrapnel_ignore_hit_buildings, out.shrapnel_ignore_hit_buildings);
    read_nullable_bool("Shrapnel.ObeyWarheadTriggerConditions", out.has_shrapnel_obey_warhead_conditions,
                       out.shrapnel_obey_warhead_conditions);

    out.return_weapon = ini.read(section, "ReturnWeapon");
    read_nullable_bool("ReturnWeapon.ApplyFirepowerMult", out.has_return_weapon_apply_firepower,
                       out.return_weapon_apply_firepower);

    out.parachuted = read_bool("Parachuted", false);
    out.parachuted_fall_rate = parse_int(ini.read(section, "Parachuted.FallRate"), 1);
    read_nullable_int("Parachuted.MaxFallRate", out.has_parachuted_max_fall_rate, out.parachuted_max_fall_rate);
    out.bomb_parachute = ini.read(section, "BombParachute");

    out.z_adjust = parse_int(ini.read(section, "ZAdjust"), 0);
    read_nullable_bool("MissileKeepTargetCoord", out.has_missile_keep_target_coord, out.missile_keep_target_coord);
    read_nullable_int("MissileSafetyAltitude", out.has_missile_safety_altitude, out.missile_safety_altitude);
    read_nullable_int("BallisticScatter.Min", out.has_ballistic_scatter_min, out.ballistic_scatter_min);
    read_nullable_int("BallisticScatter.Max", out.has_ballistic_scatter_max, out.ballistic_scatter_max);

    read_nullable_bool("Arcing.AllowElevationInaccuracy", out.has_arcing_allow_elevation_inaccuracy,
                       out.arcing_allow_elevation_inaccuracy);
    read_nullable_bool("Arcing.ConsiderBuildingFoundation", out.has_arcing_consider_building_foundation,
                       out.arcing_consider_building_foundation);

    read_nullable_bool("Airburst.TargetAsSource.SkipHeight", out.has_airburst_target_as_source_skip_height,
                       out.airburst_target_as_source_skip_height);
    out.splits_targeting_distance = parse_int(ini.read(section, "Splits.TargetingDistance"), 1280);
    read_nullable_bool("Splits.TargetingDistance.Cylindrical",
                       out.has_splits_targeting_distance_cylindrical,
                       out.splits_targeting_distance_cylindrical);
    read_nullable_bool("AirburstWeapon.ApplyFirepowerMult", out.has_airburst_weapon_apply_firepower,
                       out.airburst_weapon_apply_firepower);
    out.airburst_weapon_source_scatter_min =
        parse_int(ini.read(section, "AirburstWeapon.SourceScatterMin"), 0);
    out.airburst_weapon_source_scatter_max =
        parse_int(ini.read(section, "AirburstWeapon.SourceScatterMax"), 0);
    read_nullable_bool("AirburstWeapon.UseFiringEffects", out.has_airburst_weapon_use_firing_effects,
                       out.airburst_weapon_use_firing_effects);
    read_nullable_bool("AirburstWeapon.HeadToTarget", out.has_airburst_weapon_head_to_target,
                       out.airburst_weapon_head_to_target);
    out.airburst_weapon_radial_fire_segments =
        parse_int(ini.read(section, "AirburstWeapon.RadialFireSegments"), 0);
}

}  // namespace yr_ext
