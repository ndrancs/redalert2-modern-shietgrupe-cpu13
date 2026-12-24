// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include <cstring>
#include "../yr/glue/yr_mod_prereq_helpers.hpp"

int main()
{
    char key[64];
    yr_mod_prereq::format_general_key("custom", key, sizeof(key));
    assert(std::strcmp(key, "PrerequisiteCustom") == 0);
    yr_mod_prereq::format_general_alt_key("custom", key, sizeof(key));
    assert(std::strcmp(key, "PrerequisiteCustomAlternate") == 0);

    yr_mod_prereq::format_general_key("PROC", key, sizeof(key));
    assert(std::strcmp(key, "PrerequisiteProc") == 0);
    yr_mod_prereq::format_general_alt_key("FACTORY", key, sizeof(key));
    assert(std::strcmp(key, "PrerequisiteFactoryAlternate") == 0);

    yr_mod_prereq::format_general_alt_key("myGroup", key, sizeof(key));
    assert(std::strcmp(key, "PrerequisiteMygroupAlternate") == 0);

    char tokens[8][32];
    int n = yr_mod_prereq::split_comma_tokens(" GAPOWR , , NAPOWR\t, YAPOWR ", tokens, 8);
    assert(n == 3);
    assert(std::strcmp(tokens[0], "GAPOWR") == 0);
    assert(std::strcmp(tokens[1], "NAPOWR") == 0);
    assert(std::strcmp(tokens[2], "YAPOWR") == 0);

    n = yr_mod_prereq::split_comma_tokens("  , , ", tokens, 8);
    assert(n == 0);

    assert(yr_mod_prereq::equals_ignore_case("Radar", "RADAR"));
    assert(!yr_mod_prereq::equals_ignore_case("Radar", "Tech"));

    std::puts("yr_mod_prereq_helpers_test: all checks passed");
    return 0;
}
