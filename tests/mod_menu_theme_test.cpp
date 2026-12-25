// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include "../port/include/ra2port/mod_menu_theme.hpp"

int main()
{
    using namespace ra2port::mod_menu;

    const std::string rr_defs =
        "[Themes]\r\n"
        "0=Red-Resurrection,Theme_Default\\\r\n"
        "1=Mentalwave,Theme_Mental\\\r\n"
        "[Settings]\r\n"
        "LocalGame=RR\r\n";
    assert(parse_default_theme_folder(rr_defs) == "Theme_Default");

    const std::string mo_defs =
        "[Themes]\n"
        "0=Mental Omega,\n"
        "[Settings]\n"
        "LocalGame=MO\n";
    assert(parse_default_theme_folder(mo_defs).empty());

    const std::string traversal = "[Themes]\n0=Bad,..\\secret\\\n";
    assert(parse_default_theme_folder(traversal).empty());

    const std::string mm_ini =
        "[MainMenu]\nSize=1280,800\n"
        "[btnSkirmish]\nForeColor=255, 200, 32\n";
    unsigned char r = 0, g = 0, b = 0;
    assert(parse_menu_accent_rgb(mm_ini, r, g, b));
    assert(r == 255 && g == 200 && b == 32);

    auto rr_cands = candidate_bg_paths("Theme_Default\\");
    assert(rr_cands.size() == 4);
    assert(rr_cands[0] == "Resources/Theme_Default/MainMenu/mainmenubg.png");
    assert(rr_cands[1] == "Resources/Theme_Default/mainmenubg.png");
    assert(rr_cands[2] == "Resources/MainMenu/mainmenubg.png");
    assert(rr_cands[3] == "Resources/mainmenubg.png");

    auto mo_cands = candidate_bg_paths("");
    assert(mo_cands.size() == 2);
    assert(mo_cands[0] == "Resources/MainMenu/mainmenubg.png");

    auto load_themed = candidate_loading_paths("ThemeDefault/");
    assert(load_themed.size() == 5);
    assert(load_themed[0] == "Resources/ThemeDefault/loadingscreen.png");
    assert(load_themed[1] == "Resources/ThemeDefault/MainMenu/loadingscreen.png");
    assert(load_themed[2] == "Resources/loadingscreen.png");
    assert(load_themed[4] == "loadingscreen.png");

    auto load_plain = candidate_loading_paths("");
    assert(load_plain.size() == 3);
    assert(load_plain[0] == "Resources/loadingscreen.png");

    std::puts("mod_menu_theme_test: all checks passed");
    return 0;
}
