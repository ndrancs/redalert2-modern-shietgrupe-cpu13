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

    std::puts("yr_mod_sides_helpers_test: all checks passed");
    return 0;
}
