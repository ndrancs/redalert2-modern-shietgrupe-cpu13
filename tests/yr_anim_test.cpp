// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_anim_ext.hpp (the Anim/AnimType
// extension's pure model): INI vocabulary, translucency keyframes, anim damage,
// DestroyAnim index, type change plan and the draw helpers. CI compiles it
// with g++.
#include "../yr/glue/yr_anim_ext.hpp"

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

struct TestIni : IniSource {
    std::map<std::string, std::string> values;
    std::string read(std::string const &section, std::string const &key) const override
    {
        auto found = values.find(section + "." + key);
        return found == values.end() ? std::string() : found->second;
    }
    std::vector<std::string> entries(std::string const &) const override { return {}; }
};

void test_vocabulary()
{
    AttachedAnimPosition position = AttachedAnimPosition::Default;
    CHECK(parse_attached_anim_position("GROUND", position) && position == AttachedAnimPosition::Ground);
    CHECK(parse_attached_anim_position("centre", position) && position == AttachedAnimPosition::Center);
    CHECK(!parse_attached_anim_position("nowhere", position));

    int houses = -1;
    CHECK(parse_affected_house("owner, allies", houses));
    CHECK(houses == (AffectedHouse_Owner | AffectedHouse_Allies));
    CHECK(parse_affected_house("all", houses) && houses == AffectedHouse_All);
    CHECK(parse_affected_house("others", houses));
    CHECK(houses == (AffectedHouse_Allies | AffectedHouse_Enemies));
    CHECK(!parse_affected_house("owner, bogus", houses));

    OwnerHouseKind kind = OwnerHouseKind::Default;
    CHECK(parse_owner_house_kind("Invoker", kind) && kind == OwnerHouseKind::Invoker);
    CHECK(!parse_owner_house_kind("bogus", kind));

    // Phobos HouseExt::GetHouseKind's cases.
    CHECK(house_kind_source(OwnerHouseKind::Invoker, true, true, true) == HouseSource::Invoker);
    CHECK(house_kind_source(OwnerHouseKind::Killer, true, false, true) == HouseSource::Default);
    CHECK(house_kind_source(OwnerHouseKind::Victim, true, true, true) == HouseSource::Victim);
    CHECK(house_kind_source(OwnerHouseKind::Victim, true, true, false) == HouseSource::Default);
    CHECK(house_kind_source(OwnerHouseKind::Random, false, true, true) == HouseSource::Default);
    CHECK(house_kind_source(OwnerHouseKind::Random, true, true, true) == HouseSource::Random);
    CHECK(house_kind_source(OwnerHouseKind::Neutral, true, true, true) == HouseSource::Neutral);
}

void test_translucency_keyframes()
{
    CHECK(anim_clamp_translucency(24) == 0);
    CHECK(anim_clamp_translucency(25) == 25);
    CHECK(anim_clamp_translucency(56) == 50);
    CHECK(anim_clamp_translucency(74) == 50);
    CHECK(anim_clamp_translucency(75) == 75);
    CHECK(anim_clamp_translucency(99) == 75);

    TestIni ini;
    ini.values["S.T.Keyframe0.Percentage"] = "0.0";
    ini.values["S.T.Keyframe0.Value"] = "0";
    ini.values["S.T.Keyframe1.Percentage"] = "0.5";
    ini.values["S.T.Keyframe1.Value"] = "50";
    ini.values["S.T.Keyframe2.Percentage"] = "1.0";
    ini.values["S.T.Keyframe2.Value"] = "0";
    ini.values["S.T.Interpolation"] = "linear";

    AnimatableInt animated;
    animated.read(ini, "S", "T");
    CHECK(animated.has_values() && animated.keyframes.size() == 3);
    CHECK(animated.get(0.0) == 0);
    CHECK(animated.get(0.25) == 25);   // interpolated 0 -> 50
    CHECK(animated.get(0.5) == 50);
    CHECK(animated.get(0.75) == 25);   // interpolated 50 -> 0
    CHECK(animated.get(1.0) == 0);
    CHECK(animated.get(-1.0) == 0);    // before the first keyframe

    // No interpolation: the previous keyframe's value.
    ini.values.erase("S.T.Interpolation");
    AnimatableInt stepped;
    stepped.read(ini, "S", "T");
    CHECK(stepped.get(0.25) == 0);
    CHECK(stepped.get(0.75) == 50);

    // The single base-key fallback.
    TestIni single;
    single.values["S.T"] = "50";
    AnimatableInt fallback;
    fallback.read(single, "S", "T");
    CHECK(fallback.has_values() && fallback.get(0.9) == 50);

    // Absolute frame index, converted with the type's End.
    TestIni absolute;
    absolute.values["S.T.Keyframe0.Absolute"] = "25";
    absolute.values["S.T.Keyframe0.Value"] = "75";
    AnimatableInt by_frame;
    by_frame.read(absolute, "S", "T", 100);
    CHECK(by_frame.keyframes.size() == 1 && by_frame.keyframes[0].percentage == 0.25);
    CHECK(by_frame.get(0.3) == 75);

    // ResetValues drops the earlier keyframes.
    absolute.values["S.T.ResetValues"] = "yes";
    by_frame.read(absolute, "S", "T", 100);
    CHECK(by_frame.keyframes.size() == 1);
}

void test_translucency_draw()
{
    int level = -1;
    CHECK(anim_translucency(0, false, 0, &level) && level == 0);
    CHECK(!anim_translucency(0, false, 20, &level));    // engine says transparent
    CHECK(anim_translucency(0, false, 6, &level) && level == 50);
    CHECK(anim_translucency(0, false, 3, &level) && level == 25);
    CHECK(anim_translucency(50, true, 0, &level) && level == 50);
    CHECK(!anim_translucency(50, true, 15, &level));
}

void test_damage()
{
    // Fractional damage accumulates in Accum until a whole point is there.
    AnimDamageStep step;
    step.base_damage = 0.4;
    AnimDamageResult result = anim_damage_step(step);
    CHECK(!result.apply && result.accum > 0.39 && result.accum < 0.41);
    step.accum = result.accum;
    result = anim_damage_step(step);
    CHECK(!result.apply && result.accum > 0.79 && result.accum < 0.81);
    step.accum = result.accum;
    result = anim_damage_step(step);
    CHECK(result.apply && result.damage == 1 && result.accum > 0.19 && result.accum < 0.21);

    // Damage.Delay: one point per N updates, whole Type->Damage each time.
    AnimDamageStep delayed;
    delayed.base_damage = 2.5;
    delayed.damage_delay = 3;
    delayed.animation_value = 5;
    result = anim_damage_step(delayed);
    CHECK(!result.apply && result.accum == 1.0);
    delayed.accum = result.accum;
    result = anim_damage_step(delayed);
    CHECK(!result.apply && result.accum == 2.0);
    delayed.accum = result.accum;
    result = anim_damage_step(delayed);
    CHECK(result.apply && result.damage == 3 && result.accum == 0.0);   // lround(2.5)

    // Damage.ApplyOncePerLoop fires only at the first frame.
    AnimDamageStep once;
    once.base_damage = 2.4;
    once.damage_delay = 3;
    once.apply_once_per_loop = true;
    once.animation_value = 2;   // max(delay - 1, 1)
    result = anim_damage_step(once);
    CHECK(result.apply && result.damage == 2);
    once.animation_value = 3;
    result = anim_damage_step(once);
    CHECK(!result.apply);

    // Terrain multiplies the damage by five.
    AnimDamageStep terrain;
    terrain.base_damage = 2.0;
    terrain.is_terrain = true;
    result = anim_damage_step(terrain);
    CHECK(result.apply && result.damage == 10);

    // Inert animations deal nothing and keep Accum.
    AnimDamageStep inert;
    inert.inert = true;
    inert.base_damage = 9.0;
    inert.accum = 0.5;
    result = anim_damage_step(inert);
    CHECK(!result.apply && result.accum == 0.5);
}

void test_destroy_index()
{
    CHECK(anim_destroy_index(0, 0, false, 0) == -1);
    CHECK(anim_destroy_index(4, 200, false, 0) == 0);
    CHECK(anim_destroy_index(9, 0, false, 0) == 8);
    CHECK(anim_destroy_index(8, 128, false, 0) == 3);   // 128/256 * 7
    CHECK(anim_destroy_index(8, 255, false, 0) == 6);
    CHECK(anim_destroy_index(3, 0, true, 5) == 2);
    CHECK(anim_destroy_index(1, 0, true, 5) == 0);
}

void test_change_type()
{
    AnimTypeCycle old_type;
    old_type.end = 100;
    AnimTypeCycle new_type;
    new_type.start = 10;
    new_type.end = 200;
    new_type.loop_end = -1;
    new_type.loop_count = 3;
    new_type.rate = 7;
    new_type.reverse = true;

    AnimTypeChangePlan plan = anim_change_type_plan(old_type, new_type, 50, false, false, 9, 11);
    CHECK(plan.loop_end == 200);   // -1 resolved to End
    CHECK(plan.reverse && plan.rate == 7);
    CHECK(plan.value == 100);      // 50% of the new End
    CHECK(!plan.reset_loops);

    plan = anim_change_type_plan(old_type, new_type, 50, true, true, 9, 11);
    CHECK(plan.reset_loops && plan.remaining_iterations == 3);
    CHECK(plan.value == 200);      // restart at the reversed end

    new_type.random_rate_min = 1;
    plan = anim_change_type_plan(old_type, new_type, 50, false, false, 9, 11);
    CHECK(plan.rate == 9);
    new_type.random_rate_min = 0;
    new_type.normalized = true;
    plan = anim_change_type_plan(old_type, new_type, 50, false, false, 9, 11);
    CHECK(plan.rate == 11);

    old_type.end = 0;   // never divide by zero
    plan = anim_change_type_plan(old_type, new_type, 50, false, false, 9, 11);
    CHECK(plan.value == 0);
}

void test_draw_helpers()
{
    CHECK(anim_alt_palette_scheme(false, 0, 5, false) == 5);
    CHECK(anim_alt_palette_scheme(true, 10, 5, false) == 9);
    CHECK(anim_alt_palette_scheme(true, 10, 5, true) == 10);

    CHECK(anim_tiled_interval(30, 0) == 30);
    CHECK(anim_tiled_interval(30, 12) == 12);
    CHECK(anim_tiled_center_offset(true, 30) == 0);
    CHECK(anim_tiled_center_offset(false, 30) == 15);

    CHECK(anim_hide_if_no_ore(0, 0));
    CHECK(!anim_hide_if_no_ore(1, 0));
    CHECK(anim_hide_if_no_ore(2, -2));
    CHECK(!anim_hide_if_no_ore(3, -2));

    CHECK(anim_list_value_at({}, 0, 0.5, 1.0) == 0.5);
    CHECK(anim_list_value_at({}, 1, 0.5, 1.0) == 1.0);
    CHECK(anim_list_value_at({0.2, 0.9}, 0, 0.5, 1.0) == 0.2);
    CHECK(anim_list_value_at({0.2, 0.9}, 5, 0.5, 1.0) == 0.9);
    CHECK(anim_pick_type({}, 3, 0) == 3);
    CHECK(anim_pick_type({4}, 3, 0) == 4);
    CHECK(anim_pick_type({5, 7}, 3, 3) == 7);
    CHECK(anim_chance_hit(0.5, 0.5));
    CHECK(!anim_chance_hit(0.5, 0.6));
}

void test_type_ini()
{
    TestIni ini;
    ini.values["TEST.HideIfNoOre.Threshold"] = "4";
    ini.values["TEST.Layer.UseObjectLayer"] = "yes";
    ini.values["TEST.AttachedAnimPosition"] = "ground";
    ini.values["TEST.Damage.Delay"] = "3";
    ini.values["TEST.Damage.DealtByInvoker"] = "yes";
    ini.values["TEST.Damage.ApplyOncePerLoop"] = "true";
    ini.values["TEST.VisibleTo"] = "owner, allies";
    ini.values["TEST.ExtraShadow"] = "no";
    ini.values["TEST.MakeInfantryOwner"] = "invoker";
    ini.values["TEST.Tiled.Interval"] = "12";
    ini.values["TEST.Tiled.AlignToCenter"] = "true";
    ini.values["TEST.SmallFireCount"] = "2";
    ini.values["TEST.SmallFireChances"] = "0.5,0.25";
    ini.values["TEST.SmallFireDistances"] = "1.5 2.5";
    ini.values["TEST.CreateUnit"] = "HTNK";
    ini.values["TEST.CreateUnit.RandomFacing"] = "no";
    ini.values["TEST.CreateUnit.Owner"] = "killer";
    ini.values["TEST.CreateUnit.SpawnHeight"] = "120";
    ini.values["TEST.Translucency.Keyframe0.Percentage"] = "0.0";
    ini.values["TEST.Translucency.Keyframe0.Value"] = "75";

    AnimTypeIni data = anim_type_read_ini(ini, "TEST", 100);
    CHECK(data.hide_if_no_ore_threshold == 4);
    CHECK(data.layer_use_object_layer_present && data.layer_use_object_layer);
    CHECK(data.attached_position == AttachedAnimPosition::Ground);
    CHECK(data.damage_delay == 3);
    CHECK(data.damage_dealt_by_invoker_present && data.damage_dealt_by_invoker);
    CHECK(data.damage_apply_once_per_loop);
    CHECK(data.visible_to == (AffectedHouse_Owner | AffectedHouse_Allies));
    CHECK(!data.extra_shadow);
    CHECK(data.make_infantry_owner == OwnerHouseKind::Invoker);
    CHECK(data.tiled_interval == 12 && data.tiled_align_to_center);
    CHECK(data.small_fire_count_present && data.small_fire_count == 2);
    CHECK(data.small_fire_chances.size() == 2 && data.small_fire_chances[1] == 0.25);
    CHECK(data.small_fire_distances.size() == 2 && data.small_fire_distances[0] == 1.5);
    CHECK(data.create_unit.present && data.create_unit.type == "HTNK");
    CHECK(!data.create_unit.random_facing);
    CHECK(data.create_unit.owner == OwnerHouseKind::Killer);
    CHECK(data.create_unit.spawn_height == 120);
    CHECK(data.translucency.has_values() && data.translucency.get(0.5) == 75);
    CHECK(!data.translucency_cloaked.has_values());

    // Defaults with an empty section match Phobos's field defaults.
    AnimTypeIni empty = anim_type_read_ini(ini, "EMPTY", 100);
    CHECK(empty.extra_shadow);
    CHECK(empty.detach_on_cloak);
    CHECK(empty.damage_delay == 0);
    CHECK(empty.make_infantry_owner == OwnerHouseKind::Victim);
    CHECK(empty.visible_to == AffectedHouse_All);
    CHECK(empty.large_fire_count == 1);
    CHECK(!empty.create_unit.present);
}

}  // namespace

int main()
{
    test_vocabulary();
    test_translucency_keyframes();
    test_translucency_draw();
    test_damage();
    test_destroy_index();
    test_change_type();
    test_draw_helpers();
    test_type_ini();

    if (failures) {
        std::fprintf(stderr, "anim: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("anim: all checks passed\n");
    return 0;
}
