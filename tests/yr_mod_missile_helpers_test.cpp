// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include "../yr/glue/yr_mod_missile_helpers.hpp"

int main()
{
    using namespace yr_mod_missile;

    // ROT clamp to prevent Dir256 wraparound
    assert(clamp_rot_dir256(-10) == 0);
    assert(clamp_rot_dir256(0) == 0);
    assert(clamp_rot_dir256(40) == 40);
    assert(clamp_rot_dir256(255) == 255);
    assert(clamp_rot_dir256(256) == 255);
    assert(clamp_rot_dir256(400) == 255);

    // Vertical raise state (CMisl-style launch)
    assert(should_use_vertical_raise(1, 1.0, 1.0));
    assert(should_use_vertical_raise(4, 0.99, 1.0));
    assert(!should_use_vertical_raise(0, 1.0, 1.0));
    assert(!should_use_vertical_raise(1, 0.0, 1.0));
    assert(!should_use_vertical_raise(1, 1.0, 0.5));

    // Trailer separation clamping
    assert(clamp_trailer_separation(0) == 3);
    assert(clamp_trailer_separation(-5) == 3);
    assert(clamp_trailer_separation(1) == 1);
    assert(clamp_trailer_separation(6) == 6);

    // Custom missile flag
    assert(is_custom_missile_enabled(1));
    assert(!is_custom_missile_enabled(0));
    assert(!is_custom_missile_enabled(-1));

    // Damage selection precedence
    assert(pick_missile_damage(false, true, 500, false, 0, true, 900, false, 0, 100) == 500);
    assert(pick_missile_damage(false, false, 0, false, 0, true, 900, false, 0, 100) == 900);
    assert(pick_missile_damage(false, false, 0, false, 0, false, 0, false, 0, 100) == 100);
    assert(pick_missile_damage(true, true, 500, true, 800, true, 900, true, 1200, 100) == 800);
    assert(pick_missile_damage(true, true, 500, false, 0, true, 900, true, 1200, 100) == 1200);
    assert(pick_missile_damage(true, true, 500, false, 0, true, 900, false, 0, 100) == 900);
    assert(pick_missile_damage(true, true, 500, false, 0, false, 0, false, 0, 100) == 500);
    assert(pick_missile_damage(true, false, 0, false, 0, false, 0, false, 0, 250) == 250);

    std::puts("yr_mod_missile_helpers_test: all checks passed");
    return 0;
}
