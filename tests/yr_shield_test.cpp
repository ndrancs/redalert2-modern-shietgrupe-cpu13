// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_shield.hpp (the shield model). CI runs it.
#include "../yr/glue/yr_shield.hpp"

#include <climits>
#include <cstdio>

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

ShieldType make_type(int strength, double armor, int respawn, bool heal = false)
{
    ShieldType type;
    type.name = "Test";
    type.strength = strength;
    type.armor = armor;
    type.respawn = respawn;
    type.self_heal = heal;
    return type;
}

// A hit that does not break the shield passes nothing through.
void test_absorb() {
    ShieldType type = make_type(100, 1.0, 0);
    Shield shield;
    shield.set(&type);
    CHECK(shield.current == 100);
    CHECK(shield.absorb(30) == 0);
    CHECK(shield.current == 70);
    CHECK(shield.absorb(70) == 0);
    CHECK(shield.current == 0 && !shield.active());
}

// A hit that breaks it passes the rest, and the respawn timer starts.
void test_break_and_respawn()
{
    ShieldType type = make_type(50, 1.0, 3);
    Shield shield;
    shield.set(&type);
    CHECK(shield.absorb(80) == 30);
    CHECK(shield.current == 0 && shield.cooldown == 3);
    shield.update();
    shield.update();
    CHECK(shield.current == 0);
    shield.update();
    CHECK(shield.current == 50 && shield.active());
}

// Armor scales the damage both going in and coming out.
void test_armor()
{
    ShieldType tough = make_type(100, 0.5, 0);
    Shield shield;
    shield.set(&tough);
    CHECK(shield.absorb(40) == 0);
    CHECK(shield.current == 80);      // 40 * 0.5 taken
    CHECK(shield.absorb(200) == 40);   // 200 * 0.5 = 100 taken, 80 absorbed, 20 left over / 0.5
    CHECK(shield.current == 0);
}

// A self-healing shield gains a point a frame.
void test_self_heal()
{
    ShieldType type = make_type(10, 1.0, 0, true);
    Shield shield;
    shield.set(&type);
    shield.absorb(4);
    CHECK(shield.current == 6);
    shield.update();
    CHECK(shield.current == 7);
}

// No type: the damage is the techno's.
void test_none()
{
    Shield shield;
    CHECK(shield.absorb(25) == 25);
    shield.update();
    CHECK(shield.current == 0);
}

// InitialStrength sets the starting points (clamped to Strength).
void test_initial_strength()
{
    ShieldType type = make_type(100, 1.0, 0);
    type.initial_strength = 40;
    Shield shield;
    shield.set(&type);
    CHECK(shield.current == 40);
    type.initial_strength = 500;
    shield.set(&type);
    CHECK(shield.current == 100);
}

// Powered shields go offline without power: no absorption, no regen.
void test_powered()
{
    ShieldType type = make_type(100, 1.0, 0);
    type.powered = true;
    type.self_heal_amount = 0.01;         // 1% of 100
    Shield shield;
    shield.set(&type);
    shield.absorb(30);
    CHECK(shield.current == 70);
    shield.update_online(false);
    CHECK(shield.absorb(20) == 20);       // passes through
    CHECK(shield.current == 70);
    shield.update();
    CHECK(shield.current == 70);         // no self-heal offline
    shield.update_online(true);
    shield.update();
    CHECK(shield.current == 71);
}

// The pip condition follows ConditionYellow/Red, per type or the engine's.
void test_conditions()
{
    ShieldType type = make_type(100, 1.0, 0);
    Shield shield;
    shield.set(&type);
    CHECK(shield.condition(0.5, 0.25) == ShieldCondition::Green);
    shield.absorb(40);                   // 60 left
    CHECK(shield.condition(0.5, 0.25) == ShieldCondition::Green);
    shield.absorb(20);                   // 40 left
    CHECK(shield.condition(0.5, 0.25) == ShieldCondition::Yellow);
    shield.absorb(30);                   // 10 left
    CHECK(shield.condition(0.5, 0.25) == ShieldCondition::Red);
    type.condition_yellow = 0.9;
    type.condition_red = 0.8;
    CHECK(shield.condition(0.5, 0.25) == ShieldCondition::Red);
}

// ReceivedDamage.Minimum/Maximum clamp the hp the shield loses.
void test_received_damage_clamp()
{
    ShieldType type = make_type(100, 1.0, 0);
    type.received_damage_max = 10;
    Shield shield;
    shield.set(&type);
    CHECK(shield.absorb(50) == 0);
    CHECK(shield.current == 90);         // only 10 hp removed
    type.received_damage_max = INT_MAX;
    type.received_damage_min = 20;
    shield.set(&type);
    CHECK(shield.absorb(5) == 0);
    CHECK(shield.current == 80);         // at least 20 hp removed
}

// SelfHealing and Respawn are percentages when in -1..1.
void test_percentage_heal_and_respawn()
{
    ShieldType type = make_type(100, 1.0, 2);
    type.self_heal_amount = 0.1;          // 10% of 100
    Shield shield;
    shield.set(&type);
    shield.absorb(50);
    shield.update();
    CHECK(shield.current == 60);
    shield.break_shield();
    type.respawn_amount = 0.5;            // comes back at half strength
    shield.update();
    shield.update();
    CHECK(shield.current == 50);
}

// The bar query: filled pips, frame, empty pips and hiding.
void test_bar()
{
    ShieldType type = make_type(100, 1.0, 0);
    type.pip_frame[0] = 1;
    type.pip_frame[1] = 2;
    type.pip_frame[2] = 3;
    type.pip_frame_building[0] = 1;
    type.pip_frame_building_empty = 9;
    type.bracket_delta = 4;
    Shield shield;
    shield.set(&type);
    shield.absorb(45);                   // 55 left
    ShieldBar bar = shield_bar(shield, 10, true, 0.5, 0.25);
    CHECK(!bar.hidden);
    CHECK(bar.total == 6);               // round(0.55 * 10)
    CHECK(bar.empty == 4);
    CHECK(bar.frame == 1);
    CHECK(bar.empty_frame == 9);
    CHECK(bar.bracket_delta == 4);
    CHECK(bar.condition == ShieldCondition::Green);
    shield.break_shield();
    type.pips_hide_if_no_strength = true;
    CHECK(shield_bar(shield, 10, false, 0.5, 0.25).hidden);
}

// AllowTransfer defaults to yes only for self-owned shields.
void test_transfer()
{
    ShieldType type = make_type(100, 1.0, 0);
    CHECK(shield_transfer_allowed(type, false, false));
    CHECK(!shield_transfer_allowed(type, true, false));
    type.allow_transfer = 1;
    CHECK(shield_transfer_allowed(type, true, false));
    type.allow_transfer_convert = 0;
    CHECK(!shield_transfer_allowed(type, false, true));
}

}  // namespace

int main()
{
    test_absorb();
    test_break_and_respawn();
    test_armor();
    test_self_heal();
    test_none();
    test_initial_strength();
    test_powered();
    test_conditions();
    test_received_damage_clamp();
    test_percentage_heal_and_respawn();
    test_bar();
    test_transfer();
    if (failures) {
        std::fprintf(stderr, "shield: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("shield: all checks passed\n");
    return 0;
}
