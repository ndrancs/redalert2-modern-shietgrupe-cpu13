// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <climits>
#include <cstdio>
#include "../yr/glue/yr_mod_combat_helpers.hpp"

int main()
{
    using namespace yr_mod_combat;

    // Optional bool parsing
    assert(parse_optional_bool("yes") == 1);
    assert(parse_optional_bool("  TRUE ") == 1);
    assert(parse_optional_bool("1") == 1);
    assert(parse_optional_bool("no") == 0);
    assert(parse_optional_bool("none") == 0);
    assert(parse_optional_bool("0") == 0);
    assert(parse_optional_bool("") == -1);
    assert(parse_optional_bool("maybe") == -1);

    // Ares EngineerAlwaysCaptureTech overrides the capture threshold only on
    // passive-house tech buildings; normal structures retain the configured threshold.
    assert(!engineer_should_damage_tech_building(true, true, 0.95, 0.5));
    assert(engineer_should_damage_tech_building(true, false, 0.95, 0.5));
    assert(!engineer_should_damage_tech_building(true, false, 0.4, 0.5));
    assert(!engineer_should_damage_tech_building(false, false, 0.95, 0.5));

    // Clear token
    assert(is_clear_token("none"));
    assert(is_clear_token(" <NONE>\t"));
    assert(!is_clear_token("EMPULSE"));

    // EMP lock arithmetic
    assert(emp_compute_new_lock(0, 100, -1, 1.0) == 100);
    assert(emp_compute_new_lock(50, 100, -1, 1.0) == 150);
    assert(emp_compute_new_lock(50, 100, 120, 1.0) == 120);
    assert(emp_compute_new_lock(200, 100, 120, 1.0) == 200);
    assert(emp_compute_new_lock(0, 100, -1, 0.5) == 50);
    assert(emp_compute_new_lock(80, -30, -1, 2.0) == 50);
    assert(emp_compute_new_lock(20, -50, -1, 1.0) == 0);
    assert(emp_compute_new_lock(20, -10, 0, 1.0) == 0);
    assert(emp_compute_new_lock(INT_MAX - 5, 100, -1, 1.0) == INT_MAX);

    // EMP threshold
    assert(emp_exceeds_threshold(2, -1, true, false, false));
    assert(!emp_exceeds_threshold(1, -1, true, false, false));
    assert(!emp_exceeds_threshold(50, -1, true, true, false));
    assert(!emp_exceeds_threshold(50, -1, false, false, false));
    assert(!emp_exceeds_threshold(50, 0, true, false, false));
    assert(emp_exceeds_threshold(61, 60, false, false, false));
    assert(!emp_exceeds_threshold(60, 60, false, false, false));

    // Building EMP proneness
    assert(!emp_is_building_prone(true, 0, true, 100, true, true, true, true, true, true, true, true));
    assert(!emp_is_building_prone(false, 1, true, 100, true, false, false, false, false, false, false, false));
    assert(emp_is_building_prone(false, 0, false, 0, false, false, false, false, false, false, false, false));
    assert(emp_is_building_prone(false, -1, true, 50, false, false, false, false, false, false, false, false));
    assert(!emp_is_building_prone(false, -1, true, 0, false, false, false, false, false, false, false, false));
    assert(emp_is_building_prone(false, -1, false, 0, false, false, false, false, false, false, false, true));

    // KeepAlive defaults
    assert(keep_alive_effective(-1, true, false, false));
    assert(!keep_alive_effective(-1, true, true, false));
    assert(!keep_alive_effective(-1, true, false, true));
    assert(!keep_alive_effective(-1, false, false, false));
    assert(keep_alive_effective(1, false, true, true));
    assert(!keep_alive_effective(0, true, false, false));

    // Convert strength scaling
    assert(scale_strength_on_convert(100, 200, 400) == 200);
    assert(scale_strength_on_convert(1, 500, 100) == 1);
    assert(scale_strength_on_convert(300, 300, 150) == 150);
    assert(is_water_land_type(5, 5, 6, false));
    assert(is_water_land_type(6, 5, 6, false));
    assert(!is_water_land_type(5, 5, 6, true));
    assert(!is_water_land_type(1, 5, 6, false));

    // SpyEffect stolen money
    assert(compute_stolen_money(10000, 0.25, 2000) == 2000);
    assert(compute_stolen_money(4000, 0.25, 2000) == 1000);
    assert(compute_stolen_money(10000, 0.0, 1500) == 1500);
    assert(compute_stolen_money(500, 0.0, 1500) == 500);
    assert(compute_stolen_money(-100, 0.5, 1000) == 0);
    assert(compute_stolen_money(1000, 0.0, 0) == 0);

    // Bounty calculation
    assert(compute_bounty_value(false, 500, true, 1000) == 0);
    assert(compute_bounty_value(true, 500, true, 1000) == 500);
    assert(compute_bounty_value(true, -50, true, 1000) == 0);
    assert(compute_bounty_value(true, 0, false, 1200) == 600);
    assert(compute_bounty_value(true, 0, false, 0) == 0);

    // Berserk ROF
    assert(apply_berserk_rof(60, false, 0.5) == 60);
    assert(apply_berserk_rof(60, true, 0.5) == 30);
    assert(apply_berserk_rof(1, true, 0.1) == 1);
    assert(apply_berserk_rof(60, true, 0.0) == 60);

    // BuildTime overrides
    assert(compute_build_time(1000, 0, false, 0.0, false, 1.0, 900.0) == 900);
    assert(compute_build_time(1000, 500, true, 0.0, false, 1.0, 900.0) == 450);
    assert(compute_build_time(1000, 0, false, 0.5, true, 1.0, 900.0) == 450);
    assert(compute_build_time(1000, 2000, true, 0.5, true, 1.0, 900.0) == 900);

    // NoAmmoWeapon
    assert(select_no_ammo_weapon(0, 0, 1) == 1);
    assert(select_no_ammo_weapon(1, 0, 1) == -1);
    assert(select_no_ammo_weapon(2, 2, 1) == 1);
    assert(select_no_ammo_weapon(0, 0, -1) == -1);

    // Wave 47 (B34): [Weapon] Ammo= cost & dual-weapon zero-ammo firing
    assert(weapon_ammo_cost(-1) == 1);
    assert(weapon_ammo_cost(0) == 0);
    assert(weapon_ammo_cost(2) == 2);
    assert(can_fire_at_zero_ammo(1, 0, 1, 1));
    assert(!can_fire_at_zero_ammo(0, 0, 1, 1));
    assert(can_fire_at_zero_ammo(0, 1, 1, 1));
    assert(can_fire_at_zero_ammo(0, 1, -1, 0));
    assert(!can_fire_at_zero_ammo(0, 0, -1, 1));

    // SelfHealing
    assert(compute_self_heal(50, 100, 10, 1.0) == 60);
    assert(compute_self_heal(95, 100, 10, 1.0) == 100);
    assert(compute_self_heal(40, 100, 20, 0.5) == 50);
    assert(compute_self_heal(60, 100, 20, 0.5) == 60);
    assert(compute_self_heal(0, 100, 10, 1.0) == 0);
    assert(compute_self_heal(50, 100, 0, 1.0) == 50);

    // CloakHeight / airborne self-cloak
    assert(can_cloak_at_height(500, true, false, 120));
    assert(can_cloak_at_height(120, false, true, 120));
    assert(!can_cloak_at_height(121, false, true, 120));
    assert(can_cloak_at_height(0, false, false, 120));
    assert(!can_cloak_at_height(10, false, false, 120));

    // Cloakable.Stages
    assert(effective_cloak_stages(3, 5) == 3);

    // SelfHealing.CombatDelay / VeteranMax / EliteMax
    assert(self_heal_delay_elapsed(100, -1, 50));
    assert(self_heal_delay_elapsed(100, 99, 0));
    assert(!self_heal_delay_elapsed(100, 60, 50));
    assert(self_heal_delay_elapsed(110, 60, 50));
    assert(self_heal_max_for_vet(0, 0.5, 0.75, 1.0) == 0.5);
    assert(self_heal_max_for_vet(1, 0.5, 0.75, 1.0) == 0.75);
    assert(self_heal_max_for_vet(2, 0.5, 0.75, 1.0) == 1.0);
    assert(self_heal_max_for_vet(2, 0.5, -1.0, -1.0) == 0.5);

    // IronCurtain.Modifier
    assert(scale_iron_curtain_duration(450, 1.0) == 450);
    assert(scale_iron_curtain_duration(450, 0.5) == 225);
    assert(scale_iron_curtain_duration(450, 0.0) == 0);
    assert(scale_iron_curtain_duration(100, -0.5) == 0);

    // Wave 46 (B33): BuildTimeMultiplier
    assert(compute_build_time(1000, 0, false, 0.0, false, 1.0, 900.0, 0.5) == 450);
    assert(compute_build_time(1000, 1000, true, 0.5, true, 1.0, 900.0, 2.0) == 900);
    assert(apply_build_time_multiplier(900, 1.0) == 900);
    assert(apply_build_time_multiplier(900, 0.5) == 450);
    assert(apply_build_time_multiplier(10, 0.01) == 1);
    assert(apply_build_time_multiplier(900, 0.0) == 0);
    assert(effective_cloak_stages(0, 5) == 5);
    assert(effective_cloak_stages(-1, 5) == 5);
    assert(effective_cloak_stages(-1, 0) == 1);

    // Temp AttachEffect cloak countdown
    assert(tick_temp_cloak(-1) == -1);
    assert(tick_temp_cloak(0) == 0);
    assert(tick_temp_cloak(1) == 0);
    assert(tick_temp_cloak(10) == 9);

    std::puts("yr_mod_combat_helpers_test: all checks passed");
    return 0;
}
