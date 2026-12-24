// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include <cstring>
#include "../yr/glue/yr_mod_cameo_helpers.hpp"

int main()
{
    char buf[64];
    yr_mod_cameo::normalize_pcx_name("  MyIcon_Test.PCX \t", buf, sizeof(buf));
    assert(std::strcmp(buf, "myicon_test.pcx") == 0);

    // Ares spec: none / <none> are literal attempted filenames.
    yr_mod_cameo::normalize_pcx_name("NONE", buf, sizeof(buf));
    assert(std::strcmp(buf, "none") == 0);
    yr_mod_cameo::normalize_pcx_name("<None>", buf, sizeof(buf));
    assert(std::strcmp(buf, "<none>") == 0);

    // Truncated to 31 bytes.
    yr_mod_cameo::normalize_pcx_name("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.PCX", buf, sizeof(buf));
    assert(std::strlen(buf) == 31);
    assert(buf[0] == 'a' && buf[30] == '4');

    // Selection order: promoted PCX > normal PCX > NULL.
    assert(std::strcmp(yr_mod_cameo::pick_cameo_pcx("n.pcx", "a.pcx", true), "a.pcx") == 0);
    assert(std::strcmp(yr_mod_cameo::pick_cameo_pcx("n.pcx", "a.pcx", false), "n.pcx") == 0);
    assert(std::strcmp(yr_mod_cameo::pick_cameo_pcx("n.pcx", "", true), "n.pcx") == 0);
    assert(yr_mod_cameo::pick_cameo_pcx("", "", false) == nullptr);

    // Clamping to 60x48 without stretching.
    int w = 0, h = 0;
    yr_mod_cameo::clamp_cameo_extent(64, 52, &w, &h);
    assert(w == 60 && h == 48);
    yr_mod_cameo::clamp_cameo_extent(30, 24, &w, &h);
    assert(w == 30 && h == 24);
    yr_mod_cameo::clamp_cameo_extent(-5, 10, &w, &h);
    assert(w == 0 && h == 10);

    std::puts("yr_mod_cameo_helpers_test: all checks passed");
    return 0;
}
