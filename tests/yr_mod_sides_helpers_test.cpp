// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include <cstring>
#include "../yr/glue/yr_mod_sides_helpers.hpp"

int main()
{
    assert(yr_mod_sides::is_clear_token("none"));
    assert(yr_mod_sides::is_clear_token("  <NONE> "));
    assert(!yr_mod_sides::is_clear_token("<default>"));
    assert(!yr_mod_sides::is_clear_token("GAPOWR"));

    assert(yr_mod_sides::is_default_token("<default>"));
    assert(yr_mod_sides::is_default_token(" <DEFAULT>\t"));
    assert(!yr_mod_sides::is_default_token("none"));

    char tokens[8][32];
    int n = yr_mod_sides::split_csv(" GAPOWR , , NAPOWR\t, NANRCT ", tokens, 8);
    assert(n == 3);
    assert(std::strcmp(tokens[0], "GAPOWR") == 0);
    assert(std::strcmp(tokens[1], "NAPOWR") == 0);
    assert(std::strcmp(tokens[2], "NANRCT") == 0);

    int counts[3] = {0, 0, 0};
    assert(yr_mod_sides::parse_defense_counts("12, 8, 5", counts) == 3);
    assert(counts[0] == 12 && counts[1] == 8 && counts[2] == 5);
    assert(yr_mod_sides::parse_defense_counts("7", counts) == 1);
    assert(counts[0] == 7 && counts[1] == 8 && counts[2] == 5);

    int nums[8] = {0};
    assert(yr_mod_sides::parse_int_csv("3, 5, 2", nums, 8) == 3);
    assert(nums[0] == 3 && nums[1] == 5 && nums[2] == 2);

    assert(yr_mod_sides::equals_icase("Foehn", "FOEHN"));
    assert(!yr_mod_sides::equals_icase("Foehn", "Allied"));
    assert(yr_mod_sides::builtin_eva_tag_index("Allied") == 0);
    assert(yr_mod_sides::builtin_eva_tag_index("RUSSIAN") == 1);
    assert(yr_mod_sides::builtin_eva_tag_index("yuri") == 2);
    assert(yr_mod_sides::builtin_eva_tag_index("Foehn") == -1);

    char eva[9];
    yr_mod_sides::copy_eva_filename("ABCDEFGHIJK", eva);
    assert(std::strcmp(eva, "ABCDEFGH") == 0);
    yr_mod_sides::copy_eva_filename("CLFA", eva);
    assert(std::strcmp(eva, "CLFA") == 0);

    std::puts("yr_mod_sides_helpers_test: all checks passed");
    return 0;
}
