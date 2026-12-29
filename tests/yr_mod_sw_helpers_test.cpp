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
    assert(parse_custom_sw_kind("HunterSeeker") == SW_KIND_HUNTER_SEEKER);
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

    // Deliver.Owner
    assert(parse_deliver_owner("invoker") == 0);
    assert(parse_deliver_owner("Neutral") == 1);
    assert(parse_deliver_owner(" Special ") == 2);
    assert(parse_deliver_owner("CIVILIAN") == 3);
    assert(parse_deliver_owner("") == 0);

    // SW.Range parsing & elliptical range check
    double rx = 0.0, ry = 0.0;
    assert(sw_range_from_string("5", &rx, &ry) && rx == 5.0 && ry == 5.0);
    assert(sw_range_from_string("6, 3", &rx, &ry) && rx == 6.0 && ry == 3.0);
    assert(!sw_range_from_string("", &rx, &ry));
    assert(sw_in_range(3, 4, 5.0, 5.0));
    assert(!sw_in_range(4, 4, 5.0, 5.0));
    assert(sw_in_range(6, 0, 6.0, 3.0));
    assert(!sw_in_range(0, 4, 6.0, 3.0));

    // SW gates
    assert(sw_passes_gates(false, false, false, false, false, false));
    assert(!sw_passes_gates(true, false, false, false, false, false));
    assert(sw_passes_gates(true, true, false, false, false, false));
    assert(!sw_passes_gates(true, true, true, false, false, false));
    assert(!sw_passes_gates(false, false, false, true, false, false));
    assert(sw_passes_gates(false, false, false, true, true, false));
    assert(!sw_passes_gates(false, false, false, true, true, true));

    // Extended full gates (AllowPlayer/AllowAI, SW.Shots, SW.Designators)
    assert(sw_passes_full_gates(true, true, false, -1, 0, false, false, false, false, false, false, false, false));
    assert(!sw_passes_full_gates(true, false, true, -1, 0, false, false, false, false, false, false, false, false));
    assert(!sw_passes_full_gates(false, true, false, -1, 0, false, false, false, false, false, false, false, false));
    assert(sw_passes_full_gates(false, false, true, 1, 0, false, false, false, false, false, false, false, false));
    assert(!sw_passes_full_gates(false, false, true, 1, 1, false, false, false, false, false, false, false, false));
    assert(!sw_passes_full_gates(true, true, true, -1, 0, false, false, false, false, false, false, true, false));
    assert(sw_passes_full_gates(true, true, true, -1, 0, false, false, false, false, false, false, true, true));

    // Deferment elapsed check
    assert(sw_deferment_elapsed(10, 10, 0));
    assert(sw_deferment_elapsed(10, 50, -1));
    assert(!sw_deferment_elapsed(49, 10, 40));
    assert(sw_deferment_elapsed(50, 10, 40));
    assert(sw_deferment_elapsed(100, 10, 40));

    // Wave 45 (B32): DropPod, action fallback, CSV ints, AffectedHouse mask, TabIndex, CameoPriority
    assert(parse_custom_sw_kind("DropPod") == SW_KIND_DROP_POD);
    assert(parse_action_fallback("Custom", SW_KIND_NONE, true, true));
    assert(!parse_action_fallback("Custom", SW_KIND_NONE, false, true));
    assert(!parse_action_fallback("Custom", SW_KIND_NONE, true, false));
    assert(!parse_action_fallback("None", SW_KIND_BATTERY, true, true));
    assert(parse_action_fallback("", SW_KIND_DROP_POD, true, true));

    int ints[4] = {0};
    int ni = parse_csv_ints("1, 20, -3 ; ignored", ints, 4);
    assert(ni == 3 && ints[0] == 1 && ints[1] == 20 && ints[2] == -3);
    assert(parse_csv_ints("", ints, 4) == 0);

    assert(parse_affected_house_mask("Owner") == 1u);
    assert(parse_affected_house_mask("Team") == 3u);
    assert(parse_affected_house_mask("All") == 15u);
    assert(parse_affected_house_mask("Allies, Neutral") == (2u | 8u));
    assert(parse_affected_house_mask("None") == 0u);

    assert(clamp_tab_index(-2) == 0);
    assert(clamp_tab_index(2) == 2);
    assert(clamp_tab_index(9) == 3);

    assert(cameo_priority_compare(10, 5) < 0);
    assert(cameo_priority_compare(5, 10) > 0);
    assert(cameo_priority_compare(7, 7) == 0);

    // Wave 46 (B33): EMPulse, immediate fire, Text.* overrides (NOSTR:), LimboDelivery.RollChances
    assert(parse_custom_sw_kind("EMPulse") == SW_KIND_EMPULSE);
    assert(parse_ai_targeting_self("Self"));
    assert(parse_ai_targeting_self(" notarget "));
    assert(!parse_ai_targeting_self("Nuke"));
    assert(should_fire_immediately(true, true, false, SW_KIND_NONE));
    assert(should_fire_immediately(false, false, false, SW_KIND_NONE));
    assert(should_fire_immediately(false, true, true, SW_KIND_NONE));
    assert(should_fire_immediately(false, true, false, SW_KIND_BATTERY));
    assert(!should_fire_immediately(false, true, false, SW_KIND_GENERIC_WARHEAD));

    char tkey[48];
    bool is_nostr = false, is_empty = false;
    parse_text_override("NOSTR:", tkey, sizeof(tkey), &is_nostr, &is_empty);
    assert(is_nostr && is_empty && tkey[0] == '\0');
    parse_text_override("nostr:Repair", tkey, sizeof(tkey), &is_nostr, &is_empty);
    assert(is_nostr && !is_empty && std::strcmp(tkey, "Repair") == 0);
    parse_text_override(" NAME:DEPLOY ", tkey, sizeof(tkey), &is_nostr, &is_empty);
    assert(!is_nostr && !is_empty && std::strcmp(tkey, "NAME:DEPLOY") == 0);
    parse_text_override("   ", tkey, sizeof(tkey), &is_nostr, &is_empty);
    assert(!is_nostr && is_empty);

    int rc[4] = {0};
    assert(parse_roll_chances("100%, 50%, 0.25, 150%", rc, 4) == 4);
    assert(rc[0] == 100 && rc[1] == 50 && rc[2] == 25 && rc[3] == 100);
    assert(roll_chance_succeeds(100, 99));
    assert(!roll_chance_succeeds(0, 0));
    assert(roll_chance_succeeds(50, 49));
    assert(!roll_chance_succeeds(50, 50));

    std::puts("yr_mod_sw_helpers_test: all checks passed");
    return 0;
}
