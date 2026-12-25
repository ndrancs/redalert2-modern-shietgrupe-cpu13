// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include "../yr/glue/yr_mod_weapons_helpers.hpp"

int main()
{
    using namespace yr_mod_weapons;

    // WeaponCount clamping (negative, vanilla, Ares high counts, ceiling)
    assert(clamp_weapon_count(-5) == 0);
    assert(clamp_weapon_count(0) == 0);
    assert(clamp_weapon_count(18) == 18);
    assert(clamp_weapon_count(84) == 84);
    assert(clamp_weapon_count(512) == 512);
    assert(clamp_weapon_count(9999) == 512);

    // TurretCount clamping
    assert(clamp_turret_count(-1) == 0);
    assert(clamp_turret_count(44) == 44);
    assert(clamp_turret_count(1000) == 512);

    // Gattling WeaponStages clamping (WeaponStage[6]/EliteStage[6])
    assert(clamp_weapon_stages(-2) == 0);
    assert(clamp_weapon_stages(0) == 0);
    assert(clamp_weapon_stages(3) == 3);
    assert(clamp_weapon_stages(6) == 6);
    assert(clamp_weapon_stages(12) == 6);

    // Inline vs overflow slot classification
    assert(!is_inline_slot(-1));
    assert(is_inline_slot(0));
    assert(is_inline_slot(17));
    assert(!is_inline_slot(18));

    assert(!is_overflow_slot(-1));
    assert(!is_overflow_slot(17));
    assert(is_overflow_slot(18));
    assert(is_overflow_slot(83));
    assert(is_overflow_slot(511));
    assert(!is_overflow_slot(512));

    assert(overflow_offset(18) == 0);
    assert(overflow_offset(83) == 65);

    // Overflow growth calculation
    assert(next_overflow_capacity(0, 1) == 16);
    assert(next_overflow_capacity(16, 16) == 16);
    assert(next_overflow_capacity(16, 17) == 32);
    assert(next_overflow_capacity(0, 66) == 128);
    assert(next_overflow_capacity(0, 494) == 494);

    // Effective Set_Current_Weapon upper bound
    assert(effective_weapon_limit(-1) == 18);
    assert(effective_weapon_limit(0) == 18);
    assert(effective_weapon_limit(12) == 18);
    assert(effective_weapon_limit(18) == 18);
    assert(effective_weapon_limit(84) == 84);
    assert(effective_weapon_limit(999) == 512);

    std::puts("yr_mod_weapons_helpers_test: all checks passed");
    return 0;
}
