// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include <cstring>

#include "../yr/glue/yr_mod_ini_helpers.hpp"

int main()
{
    char sec[128], base[128];

    assert(yr_mod_ini::parse_section_header("[MTNK]", sec, sizeof(sec), base, sizeof(base)));
    assert(std::strcmp(sec, "MTNK") == 0);
    assert(base[0] == '\0');

    assert(yr_mod_ini::parse_section_header("  [TANK2] : [MTNK]  ; comment", sec, sizeof(sec), base, sizeof(base)));
    assert(std::strcmp(sec, "TANK2") == 0);
    assert(std::strcmp(base, "MTNK") == 0);

    assert(yr_mod_ini::parse_section_header("[A]:[B]", sec, sizeof(sec), base, sizeof(base)));
    assert(std::strcmp(sec, "A") == 0);
    assert(std::strcmp(base, "B") == 0);

    assert(yr_mod_ini::parse_section_header("[A] : ; [NO]", sec, sizeof(sec), base, sizeof(base)));
    assert(std::strcmp(sec, "A") == 0);
    assert(base[0] == '\0');

    assert(!yr_mod_ini::parse_section_header("; [Comment]", sec, sizeof(sec), base, sizeof(base)));
    assert(!yr_mod_ini::parse_section_header("[]", sec, sizeof(sec), base, sizeof(base)));

    char key[32];
    yr_mod_ini::format_auto_key(42, key, sizeof(key));
    assert(std::strcmp(key, "var_42") == 0);

    char suf[3];
    int num = -1;
    assert(yr_mod_ini::is_numbered_expansion_mix("expandmo99.mix", suf, &num));
    assert(std::strcmp(suf, "mo") == 0 && num == 99);
    assert(yr_mod_ini::is_numbered_expansion_mix("EXPANDRR01.MIX", suf, &num));
    assert(std::strcmp(suf, "rr") == 0 && num == 1);
    assert(!yr_mod_ini::is_numbered_expansion_mix("expandmd01.mix", suf, &num));
    assert(!yr_mod_ini::is_numbered_expansion_mix("expandmo1.mix", suf, &num));
    assert(!yr_mod_ini::is_numbered_expansion_mix("thememd.mix", suf, &num));

    assert(yr_mod_ini::is_rules_suffix_ini("rulesmo.ini", suf));
    assert(std::strcmp(suf, "mo") == 0);
    assert(yr_mod_ini::is_rules_suffix_ini("RULESXX.INI", suf));
    assert(std::strcmp(suf, "xx") == 0);
    assert(!yr_mod_ini::is_rules_suffix_ini("rulesmd.ini", suf));
    assert(!yr_mod_ini::is_rules_suffix_ini("rules.ini", suf));

    std::puts("yr_mod_ini_helpers_test: all checks passed");
    return 0;
}
