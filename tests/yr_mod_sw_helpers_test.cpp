// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <climits>
#include <cstdio>
#include "../yr/glue/yr_mod_sw_helpers.hpp"

int main()
{
    using namespace yr_mod_sw;

    // Optional bool
    assert(parse_optional_bool("yes") == 1);
    assert(parse_optional_bool(" True ") == 1);
    assert(parse_optional_bool("no") == 0);
    assert(parse_optional_bool("0") == 0);
    assert(parse_optional_bool("") == -1);
    assert(parse_optional_bool("invalid") == -1);

    // Clear token
    assert(is_clear_token("none"));
    assert(is_clear_token(" <NONE> "));
    assert(!is_clear_token("EVA_Ready"));

    // Custom SW kind
    assert(parse_custom_sw_kind("GenericWarhead") == SW_KIND_GENERIC_WARHEAD);
    assert(parse_custom_sw_kind("  unitdelivery ") == SW_KIND_UNIT_DELIVERY);
    assert(parse_custom_sw_kind("Battery") == SW_KIND_BATTERY);
    assert(parse_custom_sw_kind("Protect") == SW_KIND_PROTECT);
    assert(parse_custom_sw_kind("SonarPulse") == SW_KIND_SONAR_PULSE);
    assert(parse_custom_sw_kind("MultiMissile") == SW_KIND_NONE);
    assert(parse_custom_sw_kind("") == SW_KIND_NONE);

    // Money.Amount affordability
    assert(can_afford(1000, 0));
    assert(can_afford(0, 0));
    assert(!can_afford(-1, 0));
    assert(can_afford(-500, 100));   // reward allowed even when negative
    assert(can_afford(500, -500));
    assert(!can_afford(499, -500));
    assert(!can_afford(-10, -1));
    assert(!can_afford(INT_MAX, INT_MIN));  // INT_MIN safely unaffordable
    assert(fee_cost(500) == 0);
    assert(fee_cost(0) == 0);
    assert(fee_cost(-500) == 500);
    assert(fee_cost(INT_MIN) == static_cast<int64_t>(INT_MAX) + 1);

    std::puts("yr_mod_sw_helpers_test: all checks passed");
    return 0;
}
