// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../yr/glue/yr_mod_country_helpers.hpp"

int main()
{
    assert(yr_mod_country::is_none_value(""));
    assert(yr_mod_country::is_none_value("   "));
    assert(yr_mod_country::is_none_value("none"));
    assert(yr_mod_country::is_none_value("NONE"));
    assert(yr_mod_country::is_none_value(" <None> "));
    assert(!yr_mod_country::is_none_value("usai.pcx"));

    char buf[64];
    yr_mod_country::lowercase_copy("  FOO_Flag.PCX \t", buf, sizeof(buf));
    assert(std::strcmp(buf, "foo_flag.pcx") == 0);

    assert(yr_mod_country::ends_with_pcx("ls800mod.pcx"));
    assert(yr_mod_country::ends_with_pcx("LS800MOD.PCX"));
    assert(!yr_mod_country::ends_with_pcx("ls800mod.shp"));
    assert(!yr_mod_country::ends_with_pcx("pcx"));

    yr_mod_country::format_loadscreen("ls%susa.shp", "800", buf, sizeof(buf));
    assert(std::strcmp(buf, "ls800usa.shp") == 0);
    yr_mod_country::format_loadscreen("ls%Smod.pcx", "640", buf, sizeof(buf));
    assert(std::strcmp(buf, "ls640mod.pcx") == 0);
    yr_mod_country::format_loadscreen("custom_static.pcx", "800", buf, sizeof(buf));
    assert(std::strcmp(buf, "custom_static.pcx") == 0);

    yr_mod_country::DropdownEntry entries[4] = {
        {10, 100},
        {3, 50},
        {2, 50},
        {12, 10},
    };
    std::qsort(entries, 4, sizeof(entries[0]), yr_mod_country::compare_dropdown_entry);
    assert(entries[0].house == 12 && entries[0].list_index == 10);
    assert(entries[1].house == 2 && entries[1].list_index == 50);
    assert(entries[2].house == 3 && entries[2].list_index == 50);
    assert(entries[3].house == 10 && entries[3].list_index == 100);

    yr_mod_country::StockDefaults usa = yr_mod_country::stock_defaults(0);
    assert(std::strcmp(usa.flag, "usai.pcx") == 0);
    assert(std::strcmp(usa.load_screen_pal, "mplsu.pal") == 0);
    yr_mod_country::StockDefaults unk = yr_mod_country::stock_defaults(15);
    assert(std::strcmp(unk.flag, "rani.pcx") == 0);
    assert(std::strcmp(unk.status_key, "GUI:Unknown") == 0);
    assert(std::strcmp(unk.load_screen, "ls%sobs.shp") == 0);
    assert(std::strcmp(unk.load_screen_pal, "mplsobs.pal") == 0);

    char toks[8][48];
    int n = yr_mod_country::split_csv_tokens(" AZNE1, AZNROK , , GATTNK, BMTNK ", toks, 8);
    assert(n == 4);
    assert(std::strcmp(toks[0], "AZNE1") == 0);
    assert(std::strcmp(toks[1], "AZNROK") == 0);
    assert(std::strcmp(toks[2], "GATTNK") == 0);
    assert(std::strcmp(toks[3], "BMTNK") == 0);
    assert(yr_mod_country::split_csv_tokens("", toks, 8) == 0);
    assert(yr_mod_country::split_csv_tokens(" , , ", toks, 8) == 0);

    std::puts("yr_mod_country_helpers_test: all checks passed");
    return 0;
}
