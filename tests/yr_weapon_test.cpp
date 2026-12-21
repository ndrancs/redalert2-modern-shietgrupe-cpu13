// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_weapon.hpp (the weapon extensions' pure
// model): burst delays, the ExtraWarheads picker and weight parsing, ROF
// jitter, target filters, keep-range and extra-range. CI compiles it with g++.
#include "../yr/glue/yr_weapon.hpp"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace {

int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

using namespace yr_ext;

struct MapIni : IniSource {
    std::map<std::string, std::map<std::string, std::string>> sections;
    std::string read(std::string const &section, std::string const &key) const override
    {
        auto s = sections.find(section);
        if (s == sections.end()) return "";
        auto k = s->second.find(key);
        return k == s->second.end() ? "" : k->second;
    }
    std::vector<std::string> entries(std::string const &) const override { return {}; }
    void put(std::string const &section, std::string const &key, std::string const &value)
    {
        sections[section][key] = value;
    }
};

void test_burst_delays()
{
    std::vector<int> none;
    CHECK(burst_delay(none, 0) == 0);      // the first shot is immediate
    CHECK(burst_delay(none, 1) == -1);     // later shots: the engine's own logic
    std::vector<int> list{10, 20};
    CHECK(burst_delay(list, 0) == 0);
    CHECK(burst_delay(list, 1) == 10);
    CHECK(burst_delay(list, 2) == 20);
    CHECK(burst_delay(list, 9) == 20);     // the last value repeats
    std::vector<int> old_logic{10, -1};
    CHECK(burst_delay(old_logic, 2) == -1);   // -1 keeps the engine's logic for that shot
}

void test_at_or_last()
{
    std::vector<int> list{5, 7};
    CHECK(at_or_last(list, 0, 1) == 5);
    CHECK(at_or_last(list, 1, 1) == 7);
    CHECK(at_or_last(list, 5, 1) == 7);    // past the end: the last
    CHECK(at_or_last(list, -1, 1) == 7);
    CHECK(at_or_last(std::vector<int>{}, 3, 9) == 9);
}

void test_extra_warheads()
{
    WeaponExtData data;
    ExtraWarhead none = pick_extra_warhead(data, 100, {});
    CHECK(none.index == -1 && none.damage == 0);

    // Without weights: each listed warhead is tried in order against its chance.
    data.extra_warheads = {"A", "B"};
    data.extra_chances = {0.5, 1.0};
    data.extra_damage = {50};
    data.extra_full = {false};
    ExtraWarhead first = pick_extra_warhead(data, 100, {0.2, 0.9});
    CHECK(first.index == 0 && first.damage == 50 && !first.full);
    // 0.7 > A's 0.5: B is tried; its chance is the last listed (1.0) and its
    // damage and full flag are the last listed too (one damage, one flag).
    ExtraWarhead second = pick_extra_warhead(data, 100, {0.7, 0.9});
    CHECK(second.index == 1 && second.damage == 50 && !second.full);
    // Past a list, the fallback is used only when nothing is listed at all.
    WeaponExtData no_full = data;
    no_full.extra_full.clear();
    CHECK(pick_extra_warhead(no_full, 100, {0.7, 0.9}).full);
    // A miss everywhere: nothing.
    data.extra_chances = {0.1};
    CHECK(pick_extra_warhead(data, 100, {0.5, 0.5}).index == -1);

    // With weights: the roll's chance gates, the same dice picks the entry, then
    // the detonation chance is drawn.
    WeaponExtData weighted;
    weighted.extra_warheads = {"A", "B", "C"};
    weighted.extra_weights = {{1, 3}};   // 25% A, 75% B
    weighted.extra_rolls = {1.0};
    weighted.extra_chances = {1.0};
    CHECK(pick_extra_warhead(weighted, 10, {0.1, 0.5}).index == 0);
    CHECK(pick_extra_warhead(weighted, 10, {0.5, 0.5}).index == 1);
    weighted.extra_rolls = {0.4};
    CHECK(pick_extra_warhead(weighted, 10, {0.5, 0.5}).index == -1);   // 0.5 > roll chance 0.4
}

// Phobos reads ExtraWarheads.RandomWeights0, ...1, ... first, then the
// unsuffixed key replaces the first row (WeaponTypeExt::LoadFromINIFile).
void test_extra_warhead_weights_parsing()
{
    MapIni ini;
    ini.put("W", "ExtraWarheads", "A,B");
    ini.put("W", "ExtraWarheads.RandomWeights0", "1,3");
    ini.put("W", "ExtraWarheads.RandomWeights1", "2");
    WeaponExtData data;
    load_weapon_ext(ini, "W", data);
    CHECK(data.extra_weights.size() == 2);
    CHECK((data.extra_weights[0] == std::vector<int>{1, 3}));
    CHECK((data.extra_weights[1] == std::vector<int>{2}));

    // The unsuffixed key overrides row 0.
    ini.put("W", "ExtraWarheads.RandomWeights", "5,5");
    load_weapon_ext(ini, "W", data);
    CHECK(data.extra_weights.size() == 2);
    CHECK((data.extra_weights[0] == std::vector<int>{5, 5}));
    CHECK((data.extra_weights[1] == std::vector<int>{2}));

    // Alone, it is row 0.
    MapIni only;
    only.put("W", "ExtraWarheads.RandomWeights", "7");
    load_weapon_ext(only, "W", data);
    CHECK(data.extra_weights.size() == 1 && data.extra_weights[0][0] == 7);
}

void test_rof_delay()
{
    RofRandomDelay absent;
    CHECK(rof_delay(absent, 0.5) == 0);
    RofRandomDelay single;
    single.present = true;
    single.min = single.max = 12;
    CHECK(rof_delay(single, 0.99) == 12);
    RofRandomDelay range;
    range.present = true;
    range.min = 10;
    range.max = 19;   // ten values: 10..19
    CHECK(rof_delay(range, 0.0) == 10);
    CHECK(rof_delay(range, 0.5) == 15);
    CHECK(rof_delay(range, 1.0) == 19);     // clamped to the last value
    CHECK(rof_delay(range, -1.0) == 10);
    RofRandomDelay inverted;
    inverted.present = true;
    inverted.min = 20;
    inverted.max = 5;
    CHECK(rof_delay(inverted, 0.5) == 20);  // min >= max: the single value
}

void test_flags_and_lists()
{
    MapIni ini;
    ini.put("W", "Burst.FireWithinSequence", "yes");
    ini.put("W", "Burst.NoDelay", "true");
    ini.put("W", "FireOnce.ResetSequence", "no");
    ini.put("W", "TurretRecoil.Suppress", "yes");
    ini.put("W", "ChargeTurret.Delays", "5,8");
    ini.put("W", "ROF.RandomDelay", "7,9");
    ini.put("W", "Beam.Color", "10,20,30");
    ini.put("W", "Beam.Duration", "20");
    ini.put("W", "Beam.Amplitude", "12.5");
    ini.put("W", "Beam.IsHouseColor", "yes");
    ini.put("W", "LaserZAdjust", "-4");
    ini.put("W", "EBoltZAdjust", "3");
    ini.put("W", "EBoltZAdjust.ClampInitialDepthForBuilding", "yes");
    ini.put("W", "DiskLaser.Radius", "512.5");
    ini.put("W", "ProjectileRange", "1000");
    ini.put("W", "ProjectileRange.ApplyModifiers", "yes");
    ini.put("W", "VisualScatter", "yes");
    ini.put("W", "Strafing", "yes");
    ini.put("W", "Strafing.Shots", "3");
    ini.put("W", "Strafing.TargetCell", "yes");
    ini.put("W", "Strafing.EndDelay", "4");
    ini.put("W", "AreaFire.Target", "1");
    ini.put("W", "FeedbackWeapon", "FakeWeapon");
    ini.put("W", "LaserPositionUpdate", "1");
    ini.put("W", "LaserPositionUpdate.StopOnFirerConvert", "yes");
    ini.put("W", "AmbientDamage.Warhead", "AmbientWH");
    ini.put("W", "AmbientDamage.IgnoreTarget", "yes");
    ini.put("W", "IvanBomb.Visibility", "owner,allies");
    ini.put("General", "ExtraRange.TargetMoving", "64");
    ini.put("General", "ExtraRange.FirerMoving", "32");
    ini.put("General", "ExtraRange.Prefiring", "128");
    ini.put("General", "ExtraRange.Prefiring.IncludeBurst", "yes");

    WeaponExtData data;
    load_weapon_ext(ini, "W", data);
    CHECK(data.burst_fire_within_sequence && data.burst_no_delay);
    CHECK(!data.fire_once_reset_sequence);
    CHECK(data.turret_recoil_suppress);
    CHECK((data.charge_turret_delays == std::vector<int>{5, 8}));
    CHECK(data.rof_random_delay.present && data.rof_random_delay.min == 7 && data.rof_random_delay.max == 9);
    CHECK(data.beam.has_color && data.beam.red == 10 && data.beam.green == 20 && data.beam.blue == 30);
    CHECK(data.beam.duration == 20 && data.beam.amplitude == 12.5 && data.beam.is_house_color);
    CHECK(data.has_laser_z_adjust && data.laser_z_adjust == -4);
    CHECK(data.has_ebolt_z_adjust && data.ebolt_z_adjust == 3);
    CHECK(data.has_ebolt_z_clamp_building && data.ebolt_z_clamp_building);
    CHECK(data.disk_laser_radius == 512.5);
    CHECK(data.projectile_range == 1000 && data.has_projectile_range_apply_modifiers &&
          data.projectile_range_apply_modifiers);
    CHECK(data.visual_scatter);
    CHECK(data.strafe.enabled && data.strafe.shots == 3 && data.strafe.target_cell && data.strafe.end_delay == 4);
    CHECK(data.area_fire_target == 1);
    CHECK(data.feedback_weapon == "FakeWeapon");
    CHECK(data.laser_position_update == 1 && data.has_laser_position_stop_convert &&
          data.laser_position_stop_convert);
    CHECK(data.ambient_damage_warhead == "AmbientWH" && data.ambient_damage_ignore_target);
    CHECK(data.ivan_bomb_visibility == (house_flags::owner | house_flags::allies));
    CHECK(data.extra_range.target_moving == 64 && data.extra_range.firer_moving == 32 &&
          data.extra_range.prefiring == 128 && data.extra_range.prefiring_include_burst);
    CHECK(charge_turret_delay(data.charge_turret_delays, 0) == 5);
    CHECK(charge_turret_delay(data.charge_turret_delays, 1) == 8);
    CHECK(charge_turret_delay(data.charge_turret_delays, 9) == 8);
    CHECK(charge_turret_delay(std::vector<int>{}, 0) == -1);

    // Absent keys keep the engine's defaults.
    MapIni empty;
    load_weapon_ext(empty, "W", data);
    CHECK(data.laser_thickness == -1);
    CHECK(data.projectile_range == 100000);
    CHECK(!data.has_laser_z_adjust && !data.has_ebolt_z_adjust);
    CHECK(data.beam.duration == 15 && data.beam.amplitude == 40.0 && !data.beam.has_color);
    CHECK(data.fire_once_reset_sequence && !data.rof_random_delay.present);
    CHECK(data.can_target.targets == target_flags::all && data.can_target.houses == house_flags::all);
}

void test_target_filter()
{
    CanTargetFilter filter;
    TargetInfo target;
    target.targets = target_flags::unit;
    target.houses = house_flags::enemies;
    target.health_fraction = 0.5;
    target.veterancy = veterancy_flags::veteran;
    CHECK(can_target(filter, target));

    filter.targets = target_flags::infantry | target_flags::building;
    CHECK(!can_target(filter, target));
    filter.targets = target_flags::all;
    filter.houses = house_flags::owner | house_flags::allies;
    CHECK(!can_target(filter, target));
    filter.houses = house_flags::all;
    filter.max_health = 0.4;
    CHECK(!can_target(filter, target));
    filter.max_health = 1.0;
    filter.min_health = 0.6;
    CHECK(!can_target(filter, target));
    filter.min_health = 0.0;
    filter.veterancy = veterancy_flags::rookie | veterancy_flags::elite;
    CHECK(!can_target(filter, target));

    // Iron Curtain and driver-killed targets are filtered only when the keys say so.
    filter.veterancy = veterancy_flags::all;
    target.iron_curtained = true;
    CHECK(can_target(filter, target));          // no CanTarget.IronCurtained key: no filter
    filter.has_iron_curtained = true;
    filter.iron_curtained = false;
    CHECK(!can_target(filter, target));
    filter.iron_curtained = true;
    CHECK(can_target(filter, target));
    target.iron_curtained = false;
    target.driver_killed = true;
    CHECK(can_target(filter, target));          // CanTarget.DriverKilled defaults to true
    filter.driver_killed = false;
    CHECK(!can_target(filter, target));
}

void test_keep_range()
{
    KeepRangeData data;
    CHECK(keep_range_distance(data, false, true, 100, true) == 0);   // off
    data.range = 500;
    CHECK(keep_range_distance(data, false, true, 100, true) == 500); // minimum
    CHECK(keep_range_distance(data, false, false, 100, true) == 0);  // not eligible
    data.allow_ai = false;
    CHECK(keep_range_distance(data, false, true, 100, true) == 0);
    CHECK(keep_range_distance(data, true, true, 100, true) == 500);  // player still allowed

    KeepRangeData max;
    max.range = -600;
    CHECK(keep_range_distance(max, false, true, 0, false) == 600);   // no target: the cap
    // check_range = 600 - 128 = 472; distance 500 >= 472 -> max(472, 443) = 472
    CHECK(keep_range_distance(max, false, true, 500, true) == 472);
    CHECK(keep_range_distance(max, false, true, 300, true) == 600);
}

void test_extra_range()
{
    ExtraRangeData data;
    data.target_moving = 64;
    data.firer_moving = 32;
    data.prefiring = 128;
    CHECK(extra_range(data, false, false, false, true) == 0);
    CHECK(extra_range(data, true, false, false, true) == 64);
    CHECK(extra_range(data, true, true, false, true) == 96);
    CHECK(extra_range(data, false, false, true, true) == 128);
    CHECK(extra_range(data, false, false, true, false) == 0);   // burst 2 without IncludeBurst
    data.prefiring_include_burst = true;
    CHECK(extra_range(data, false, false, true, false) == 128);
    data.target_moving = -5;   // a negative extra never applies
    CHECK(extra_range(data, true, false, false, true) == 0);
}

// DelayedFire.*: parsing, the ranged duration draw and the firing-hook states.
void test_delayed_fire()
{
    MapIni ini;
    ini.put("W", "DelayedFire.Duration", "10,20");
    ini.put("W", "DelayedFire.SkipInTransport", "yes");
    ini.put("W", "DelayedFire.Animation", "DELAYANIM");
    ini.put("W", "DelayedFire.OpenToppedAnimation", "OTANIM");
    ini.put("W", "DelayedFire.AnimOffset", "1,2,3");
    ini.put("W", "DelayedFire.PauseFiringSequence", "yes");
    ini.put("W", "DelayedFire.OnlyOnInitialBurst", "yes");
    WeaponExtData data;
    load_weapon_ext(ini, "W", data);
    DelayedFireData const &d = data.delayed_fire;
    CHECK(d.has_duration && d.duration_min == 10 && d.duration_max == 20);
    CHECK(d.skip_in_transport && d.pause_firing_sequence && d.only_on_initial_burst);
    CHECK(d.animation == "DELAYANIM" && d.has_open_topped_animation && d.open_topped_animation == "OTANIM");
    CHECK(d.has_anim_offset && d.anim_offset_x == 1 && d.anim_offset_y == 2 && d.anim_offset_z == 3);
    CHECK(d.anim_is_attached && d.anim_on_turret);   // Phobos defaults
    CHECK(delayed_fire_duration(d, 0.0) == 10);
    CHECK(delayed_fire_duration(d, 0.5) == 15);
    CHECK(delayed_fire_duration(d, 1.0) == 20);
    CHECK(delayed_fire_anim(d, false) == "DELAYANIM");
    CHECK(delayed_fire_anim(d, true) == "OTANIM");

    // A single duration value is that value; no duration is always 0.
    DelayedFireData single;
    single.has_duration = true;
    single.duration_min = single.duration_max = 7;
    CHECK(delayed_fire_duration(single, 0.9) == 7);
    CHECK(delayed_fire_duration(DelayedFireData{}, 0.5) == 0);

    // The firing-hook decision.
    CHECK(delayed_fire(DelayedFireData{}, false, false, 1, 0, false, false) == DelayedFireResult::proceed);
    CHECK(delayed_fire(d, false, false, 1, 0, false, false) == DelayedFireResult::start_and_skip);
    CHECK(delayed_fire(d, false, false, 1, 0, true, true) == DelayedFireResult::skip);
    CHECK(delayed_fire(d, false, false, 1, 0, true, false) == DelayedFireResult::proceed);
    CHECK(delayed_fire(d, true, false, 1, 0, false, false) == DelayedFireResult::proceed);   // in transport
    CHECK(delayed_fire(d, false, true, 1, 0, false, false) == DelayedFireResult::proceed);   // pause path
    CHECK(delayed_fire(d, false, false, 3, 1, false, false) == DelayedFireResult::proceed);  // later burst
    CHECK(delayed_fire(d, false, false, 3, 0, false, false) == DelayedFireResult::start_and_skip);
}

// AttachEffect.Required*/Disallowed*: parsing and the gate over an effect list.
void test_attach_effect_gate()
{
    MapIni ini;
    ini.put("W", "AttachEffect.RequiredTypes", "A,B");
    ini.put("W", "AttachEffect.DisallowedTypes", "C");
    ini.put("W", "AttachEffect.RequiredGroups", "G1");
    ini.put("W", "AttachEffect.RequiredMinCounts", "2");
    ini.put("W", "AttachEffect.Required.Any", "yes");
    ini.put("W", "AttachEffect.Required.Houses", "owner,allies");
    ini.put("W", "AttachEffect.CheckOnFirer", "yes");
    ini.put("W", "AttachEffect.IgnoreFromSameSource", "yes");
    WeaponExtData data;
    load_weapon_ext(ini, "W", data);
    AttachEffectGateData const &g = data.attach_effect_gate;
    CHECK((g.required_types == std::vector<std::string>{"A", "B"}));
    CHECK((g.disallowed_types == std::vector<std::string>{"C"}));
    CHECK((g.required_groups == std::vector<std::string>{"G1"}));
    CHECK((g.required_min_counts == std::vector<int>{2}));
    CHECK(g.required_any && g.check_on_firer && g.ignore_from_same_source);
    CHECK(g.disallowed_any);                 // Phobos default
    CHECK(g.required_houses == (house_flags::owner | house_flags::allies));

    // The gate itself.
    std::vector<AttachedEffectView> none;
    AttachEffectGateData empty;
    CHECK(weapon_attach_effect_gate(empty, none, none, true, true));

    AttachEffectGateData required;
    required.required_types = {"A"};
    std::vector<AttachedEffectView> has_a{{"A", {}}};
    CHECK(weapon_attach_effect_gate(required, has_a, none, true, true));
    CHECK(!weapon_attach_effect_gate(required, none, none, true, true));
    CHECK(weapon_attach_effect_gate(required, none, none, false, true));   // no techno: passes

    // Required.Any: one of the listed types is enough.
    AttachEffectGateData any = required;
    any.required_types = {"A", "B"};
    any.required_any = true;
    std::vector<AttachedEffectView> has_b{{"B", {}}};
    CHECK(weapon_attach_effect_gate(any, has_b, none, true, true));
    any.required_any = false;
    CHECK(!weapon_attach_effect_gate(any, has_b, none, true, true));
    std::vector<AttachedEffectView> both{{"A", {}}, {"B", {}}};
    CHECK(weapon_attach_effect_gate(any, both, none, true, true));

    // Disallowed.Any defaults to yes: one C blocks; with it off every type must match.
    AttachEffectGateData disallowed;
    disallowed.disallowed_types = {"C", "D"};
    std::vector<AttachedEffectView> has_c{{"C", {}}};
    CHECK(!weapon_attach_effect_gate(disallowed, has_c, none, true, true));
    disallowed.disallowed_any = false;
    CHECK(weapon_attach_effect_gate(disallowed, has_c, none, true, true));
    std::vector<AttachedEffectView> has_cd{{"C", {}}, {"D", {}}};
    CHECK(!weapon_attach_effect_gate(disallowed, has_cd, none, true, true));

    // Groups match an instance that lists the group.
    AttachEffectGateData groups;
    groups.required_groups = {"G"};
    std::vector<AttachedEffectView> grouped{{"X", {"G"}}};
    CHECK(weapon_attach_effect_gate(groups, grouped, none, true, true));
    CHECK(!weapon_attach_effect_gate(groups, has_a, none, true, true));

    // Counts apply to cumulative types (last value repeats).
    AttachEffectGateData counts;
    counts.required_types = {"A"};
    counts.required_min_counts = {2};
    counts.required_max_counts = {2};
    AttachedEffectView stacked{"A", {}};
    stacked.cumulative = true;
    CHECK(!weapon_attach_effect_gate(counts, {stacked}, none, true, true));
    stacked.count = 2;
    CHECK(weapon_attach_effect_gate(counts, {stacked}, none, true, true));
    stacked.count = 3;
    CHECK(!weapon_attach_effect_gate(counts, {stacked}, none, true, true));

    // Houses are checked only when an invoker/source exists and the mask is not All.
    AttachEffectGateData houses;
    houses.required_types = {"A"};
    houses.required_houses = house_flags::owner;
    AttachedEffectView ally{"A", {}};
    ally.invoker_house = house_flags::allies;
    CHECK(!weapon_attach_effect_gate(houses, {ally}, none, true, true));
    CHECK(weapon_attach_effect_gate(houses, {ally}, none, true, false));   // no invoker: no house check
    ally.invoker_house = house_flags::owner;
    CHECK(weapon_attach_effect_gate(houses, {ally}, none, true, true));

    // Source filters.
    AttachEffectGateData source;
    source.required_types = {"A"};
    source.ignore_from_same_source = true;
    AttachedEffectView same{"A", {}};
    same.from_source = true;
    CHECK(!weapon_attach_effect_gate(source, {same}, none, true, true));
    CHECK(weapon_attach_effect_gate(source, {same}, none, true, false));   // needs invoker+source
    source.ignore_from_same_source = false;
    source.same_source_only = true;
    CHECK(weapon_attach_effect_gate(source, {same}, none, true, true));
    AttachedEffectView other{"A", {}};
    CHECK(!weapon_attach_effect_gate(source, {other}, none, true, true));

    // CheckOnFirer reads the firer's effects instead of the target's.
    AttachEffectGateData on_firer;
    on_firer.required_types = {"A"};
    on_firer.check_on_firer = true;
    CHECK(!weapon_attach_effect_gate(on_firer, has_a, none, true, true));
    CHECK(weapon_attach_effect_gate(on_firer, none, has_a, true, true));
}

void test_flag_parsing()
{    MapIni ini;
    ini.put("W", "CanTarget", "infantry,units");
    ini.put("W", "CanTargetHouses", "owner,allies");
    ini.put("W", "CanTargetVeterancy", "veteran,elite");
    ini.put("W", "CanTarget.MinHealth", "25%");
    ini.put("W", "CanTarget.MaxHealth", "0.75");
    ini.put("W", "CanTarget.IronCurtained", "no");
    ini.put("W", "AutoTarget.IronCurtained", "yes");
    ini.put("W", "CanTarget.DriverKilled", "no");
    ini.put("W", "KeepRange", "-800");
    ini.put("W", "KeepRange.AllowAI", "no");
    WeaponExtData data;
    load_weapon_ext(ini, "W", data);
    CHECK(data.can_target.targets == (target_flags::infantry | target_flags::unit));
    CHECK(data.can_target.houses == (house_flags::owner | house_flags::allies));
    CHECK(data.can_target.veterancy == (veterancy_flags::veteran | veterancy_flags::elite));
    CHECK(data.can_target.min_health == 0.25 && data.can_target.max_health == 0.75);
    CHECK(data.can_target.has_iron_curtained && !data.can_target.iron_curtained);
    CHECK(data.can_target.has_auto_iron_curtained && data.can_target.auto_iron_curtained);
    CHECK(!data.can_target.driver_killed);
    CHECK(data.keep_range.range == -800 && !data.keep_range.allow_ai);
}

}  // namespace

int main()
{
    CHECK(!can_fire_check_bridge_coordinates(false, false));
    CHECK(can_fire_check_bridge_coordinates(true, false));
    CHECK(!can_fire_check_bridge_coordinates(false, true));
    CHECK(!can_fire_check_bridge_coordinates(true, true));
    test_burst_delays();
    test_at_or_last();
    test_extra_warheads();
    test_extra_warhead_weights_parsing();
    test_rof_delay();
    test_flags_and_lists();
    test_target_filter();
    test_keep_range();
    test_extra_range();
    test_delayed_fire();
    test_attach_effect_gate();
    test_flag_parsing();
    if (failures) {
        std::fprintf(stderr, "weapon ext: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("weapon ext: all checks passed\n");
    return 0;
}
