// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_attacheffect.hpp (the AttachEffect model).
// CI compiles it with g++.
#include "../yr/glue/yr_attacheffect.hpp"

#include <cmath>
#include <cstdio>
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

AttachEffectType make_type(char const *name, int duration, int max_stack, int group,
                           double firepower = 1.0, double armor = 1.0, double speed = 1.0)
{
    AttachEffectType type;
    type.name = name;
    type.duration = duration;
    type.max_stack = max_stack;
    type.group = group;
    type.firepower = firepower;
    type.armor = armor;
    type.speed = speed;
    return type;
}

// Stacking is capped; a further attach refreshes but does not add.
void test_stacking()
{
    AttachEffectType buff = make_type("Buff", 100, 2, -1, 1.5);
    AttachEffectList list;
    list.attach(&buff);
    list.attach(&buff);
    CHECK(list.count() == 2);
    CHECK(std::fabs(list.firepower() - 2.25) < 1e-9);
    list.attach(&buff);                 // the third: refresh only
    CHECK(list.count() == 2);
}

// A grouped type replaces the older effects of its group.
void test_group_replaces()
{
    AttachEffectType a = make_type("A", 100, 1, 0, 2.0);
    AttachEffectType b = make_type("B", 100, 1, 0, 3.0);
    AttachEffectType other = make_type("Other", 100, 1, 1, 5.0);
    AttachEffectList list;
    list.attach(&a);
    list.attach(&other);
    CHECK(list.count() == 2);
    list.attach(&b);
    CHECK(list.count() == 2);          // A gone, B in
    CHECK(list.at(0).type == &other);
    CHECK(list.at(1).type == &b);
    CHECK(std::fabs(list.firepower() - 15.0) < 1e-9);
}

// Durations fall each frame; the expired go; an unlimited one stays.
void test_update_expires()
{
    AttachEffectType short_buff = make_type("Short", 2, 1, -1, 2.0);
    AttachEffectType forever = make_type("Forever", -1, 1, -1, 3.0);
    AttachEffectList list;
    list.attach(&short_buff);
    list.attach(&forever);
    list.update();
    CHECK(list.count() == 2);
    list.update();
    CHECK(list.count() == 1);
    CHECK(list.at(0).type == &forever);
    CHECK(std::fabs(list.firepower() - 3.0) < 1e-9);
    for (int i = 0; i < 100; ++i) list.update();
    CHECK(list.count() == 1);          // no limit: never expires
    list.clear();
    CHECK(list.count() == 0);
}

// A type's own effects can be dropped without touching other attached ones (a
// type conversion, PLANTOMODS M1).
void test_remove_type()
{
    AttachEffectType own = make_type("Own", 100, 2, -1, 2.0);
    AttachEffectType other = make_type("Other", 100, 1, -1, 3.0);
    AttachEffectList list;
    list.attach(&own);
    list.attach(&own);
    list.attach(&other);
    CHECK(list.remove_type(&own) == 2);
    CHECK(list.count() == 1 && list.at(0).type == &other);
    CHECK(list.remove_type(&own) == 0);
}

// Each multiplier is its own product.
void test_multipliers()
{
    AttachEffectType a = make_type("A", 10, 1, -1, 1.5, 0.5, 2.0);
    AttachEffectType b = make_type("B", 10, 1, -1, 2.0, 2.0, 0.5);
    AttachEffectList list;
    list.attach(&a);
    list.attach(&b);
    CHECK(std::fabs(list.firepower() - 3.0) < 1e-9);
    CHECK(std::fabs(list.armor() - 1.0) < 1e-9);
    CHECK(std::fabs(list.speed() - 1.0) < 1e-9);
}

// The animation names an effect list asks for: once each, in stack order.
void test_animations()
{
    AttachEffectType buff = make_type("Buff", 100, 2, -1);
    buff.animation = "Ring";
    AttachEffectType glow = make_type("Glow", 100, 1, -1);
    glow.animation = "Ring";
    AttachEffectType quiet = make_type("Quiet", 100, 1, -1);
    AttachEffectList list;
    CHECK(effect_animations(list).empty());
    list.attach(&buff);
    CHECK(effect_animations(list) == std::vector<std::string>{"Ring"});
    list.attach(&glow);   // the same name: one anim
    CHECK(effect_animations(list).size() == 1);
    list.attach(&quiet);  // no Animation=
    CHECK(effect_animations(list).size() == 1);

    // CumulativeAnimations: the entry for the stack count, the last one repeats.
    AttachEffectType stack = make_type("Stack", 100, 3, -1);
    stack.cumulative_animations = {"Ring1", "Ring2"};
    AttachEffectList growing;
    growing.attach(&stack);
    CHECK(effect_animations(growing) == std::vector<std::string>{"Ring1"});
    growing.attach(&stack);
    CHECK(effect_animations(growing) == std::vector<std::string>{"Ring2"});
    growing.attach(&stack);
    CHECK(effect_animations(growing) == std::vector<std::string>{"Ring2"});
}

// DiscardOn=: the condition bits decide from the techno snapshot.
void test_discard_conditions()
{
    AttachEffectType moving = make_type("Moving", 100, 1, -1);
    moving.discard_on = parse_discard_conditions("Move, Ammo, Health, Mission, LandType, Sequence, InRange, Firing, ReceivedDamage");
    moving.discard_ammo_minimum = 0;
    moving.discard_ammo_maximum = 5;
    moving.discard_health_below = 0.5;
    moving.discard_health_above = 0.25;
    moving.discard_missions = {"Guard"};
    moving.discard_ai_missions = {"Sleep"};
    moving.discard_land_types = {"Water"};
    moving.discard_sequences = {"Shovel"};
    moving.discard_firing_count = 2;
    moving.discard_received_damage_count = 3;

    DiscardContext quiet;
    quiet.ammo = 9;                         // outside the ammo window
    quiet.health_ratio = 1.0;
    quiet.mission = "Move";
    quiet.land_type = "Clear";
    CHECK(!should_discard(moving, quiet));

    DiscardContext moving_now = quiet;
    moving_now.moving = true;
    CHECK(should_discard(moving, moving_now));

    DiscardContext harvesting = quiet;
    harvesting.harvesting = true;
    CHECK(!should_discard(moving, harvesting));   // Harvesting is not one of the bits

    DiscardContext low_ammo = quiet;
    low_ammo.ammo = 3;
    CHECK(should_discard(moving, low_ammo));

    DiscardContext hurt = quiet;
    hurt.health_ratio = 0.4;
    CHECK(should_discard(moving, hurt));

    DiscardContext wet = quiet;
    wet.land_type = "Water";
    CHECK(should_discard(moving, wet));

    DiscardContext mission = quiet;
    mission.mission = "Guard";
    CHECK(should_discard(moving, mission));
    mission.controlled_by_human = false;
    mission.mission = "Sleep";
    CHECK(should_discard(moving, mission));

    DiscardContext digging = quiet;
    digging.is_infantry = true;
    digging.sequence = "Shovel";
    CHECK(should_discard(moving, digging));

    DiscardContext close = quiet;
    close.has_target = true;
    close.distance = 10;
    close.weapon_range = 20;
    CHECK(should_discard(moving, close));

    // Attaching and discarding through the list drops the matching effect.
    AttachEffectList list;
    list.attach(&moving);
    CHECK(list.discard(quiet) == 0);
    CHECK(list.count() == 1);
    DiscardContext leave;
    leave.moving = true;
    CHECK(list.discard(leave) == 1);
    CHECK(list.count() == 0);
}

// A Cumulative type caps at Cumulative.MaxCount and refreshes the shortest entry.
void test_cumulative()
{
    AttachEffectType stack = make_type("Stack", 100, 1, -1);
    stack.cumulative = true;
    stack.cumulative_max_count = 3;
    stack.cumulative_animations = {"A1", "A2", "A3"};
    AttachEffectList list;
    list.attach(&stack, 10);
    list.attach(&stack, 50);
    list.attach(&stack, 90);
    CHECK(list.count() == 3);
    CHECK(list.count(&stack) == 3);
    list.attach(&stack, 200);                 // the cap: refresh the shortest (10)
    CHECK(list.count() == 3);
    CHECK(list.at(0).remaining == 200);

    AttachEffectType grouped = stack;
    grouped.cumulative_animations_count_increment = 2;
    CHECK(cumulative_animation(grouped, 1) == "A1");
    CHECK(cumulative_animation(grouped, 2) == "A2");
    CHECK(cumulative_animation(grouped, 3) == "A2");
    CHECK(cumulative_animation(grouped, 9) == "A3"); // the last repeats
}

// Powered effects go offline (and stop multiplying) without power.
void test_powered_online()
{
    AttachEffectType buff = make_type("Buff", 100, 1, -1, 2.0);
    buff.powered = true;
    AttachEffectType always = make_type("Always", 100, 1, -1, 3.0);
    AttachEffectList list;
    list.attach(&buff);
    list.attach(&always);
    CHECK(std::fabs(list.firepower() - 6.0) < 1e-9);
    list.set_online(false);
    CHECK(std::fabs(list.firepower() - 3.0) < 1e-9);
    list.set_online(true);
    CHECK(std::fabs(list.firepower() - 6.0) < 1e-9);
}

// AffectTypes/IgnoreTypes filter attachment (IgnoreTypes wins).
void test_applies_to()
{
    AttachEffectType type = make_type("Filtered", 100, 1, -1);
    CHECK(effect_applies_to(type, "MTNK"));
    type.affect_types = {"MTNK", "HTNK"};
    CHECK(effect_applies_to(type, "mtnk"));
    CHECK(!effect_applies_to(type, "SREF"));
    type.ignore_types = {"MTNK"};
    CHECK(!effect_applies_to(type, "MTNK"));
}

// Lifecycle flags and the expire weapon trigger.
void test_lifecycle_flags()
{
    AttachEffectType type = make_type("Flags", 100, 1, -1);
    type.weapon_range_multiplier = 2.0;
    type.weapon_range_extra = 50.0;
    type.crit_multiplier = 1.5;
    type.crit_extra_chance = 0.25;
    type.unkillable = true;
    type.cloakable = true;
    type.penetrates_iron_curtain = true;
    AttachEffectList list;
    list.attach(&type);
    CHECK(std::fabs(list.weapon_range_multiplier() - 2.0) < 1e-9);
    CHECK(std::fabs(list.weapon_range_extra() - 50.0) < 1e-9);
    CHECK(std::fabs(list.crit_multiplier() - 1.5) < 1e-9);
    CHECK(std::fabs(list.crit_extra_chance() - 0.25) < 1e-9);
    CHECK(list.unkillable() && list.cloakable());
    CHECK(penetrates_invulnerability(type, false));
    CHECK(penetrates_invulnerability(type, true));   // force shield falls back
    CHECK(expire_weapon_fires(type, ExpireWeaponCondition_Expire));
    CHECK(!expire_weapon_fires(type, ExpireWeaponCondition_Remove));
    type.cumulative = true;
    type.expire_weapon_trigger_on = ExpireWeaponCondition_All;
    CHECK(!expire_weapon_fires(type, ExpireWeaponCondition_Expire, true, 2));
    CHECK(expire_weapon_fires(type, ExpireWeaponCondition_Expire, true, 1));
}

void test_discard_on_entry()
{
    AttachEffectType entry = make_type("Entry", -1, 1, -1);
    entry.discard_on_entry = true;
    AttachEffectType persistent = make_type("Persistent", -1, 1, -1);
    AttachEffectList list;
    list.attach(&entry);
    list.attach(&persistent);
    CHECK(list.discard_on_entry() == 1);
    CHECK(list.count() == 1 && list.count(&persistent) == 1);
}

// A DiscardOn=Firing/ReceivedDamage effect goes when its counters reach the limits.
void test_discard_counters()
{
    AttachEffectType type = make_type("Counter", 100, 1, -1);
    type.discard_on = parse_discard_conditions("Firing, ReceivedDamage");
    type.discard_firing_count = 2;
    type.discard_received_damage_count = 1;
    AttachedEffect effect{&type, 100};
    DiscardContext context;
    CHECK(!should_discard(type, context, &effect));
    effect.firing_count = 2;
    CHECK(should_discard(type, context, &effect));
    effect.firing_count = 0;
    effect.received_damage_count = 1;
    CHECK(should_discard(type, context, &effect));
}

}  // namespace

int main()
{
    test_stacking();
    test_group_replaces();
    test_update_expires();
    test_remove_type();
    test_multipliers();
    test_animations();
    test_discard_conditions();
    test_cumulative();
    test_powered_online();
    test_applies_to();
    test_lifecycle_flags();
    test_discard_on_entry();
    test_discard_counters();
    if (failures) {
        std::fprintf(stderr, "attach effect: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("attach effect: all checks passed\n");
    return 0;
}
