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

    auto lobby_themed = candidate_lobby_bg_paths("RotE Theme\\");
    assert(lobby_themed.size() == 8);
    assert(lobby_themed[0] == "Resources/RotE Theme/gamelobbybg.png");
    assert(lobby_themed[1] == "Resources/RotE Theme/MainMenu/gamelobbybg.png");
    assert(lobby_themed[2] == "Resources/RotE Theme/skirmishbg.png");
    assert(lobby_themed[3] == "Resources/RotE Theme/optionsbg.png");
    assert(lobby_themed[4] == "Resources/gamelobbybg.png");

    auto lobby_plain = candidate_lobby_bg_paths("");
    assert(lobby_plain.size() == 4);
    assert(lobby_plain[0] == "Resources/gamelobbybg.png");

    const unsigned char good_png[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    const unsigned char bad_png[8] = {0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 0x4A, 0x46};
    assert(is_valid_png_header(good_png, sizeof(good_png)));
    assert(!is_valid_png_header(good_png, 4));
    assert(!is_valid_png_header(bad_png, sizeof(bad_png)));
    assert(!is_valid_png_header(nullptr, 8));

    assert(starts_with_icase("MainMenuBG3.PNG", "mainmenubg"));
    assert(!starts_with_icase("menu.png", "mainmenubg"));
    assert(ends_with_icase("MainMenuBG3.PNG", ".png"));
    assert(!ends_with_icase("MainMenuBG3.jpg", ".png"));

    // MainMenu.ini button texture parsing (Wave 28): self-labeled PNG buttons vs blank frames.
    const std::string self_labeled_ini =
        "[btnNewCampaign]\n"
        ";Text=New Campaign\n"
        "IdleTexture=MainMenu/campaignbutton.png\n"
        "HoverTexture=MainMenu/campaignbutton_c.png\n"
        "[btnSkirmish]\n"
        "IdleTexture=MainMenu/skirmish.png\n"
        "HoverTexture=MainMenu/skirmish_c.png\n"
        "[btnOptions]\n"
        "IdleTexture=MainMenu/options.png\n"
        "HoverTexture=MainMenu/options_c.png\n"
        "[btnExit]\n"
        "IdleTexture=MainMenu/exitbutton.png\n"
        "HoverTexture=MainMenu/exitbutton_c.png\n";
    MenuButtonSpec specs[BTN_COUNT];
    parse_main_menu_buttons(self_labeled_ini, specs);
    assert(specs[BTN_CAMPAIGN].idle_rel == "MainMenu/campaignbutton.png");
    assert(specs[BTN_CAMPAIGN].hover_rel == "MainMenu/campaignbutton_c.png");
    assert(!specs[BTN_CAMPAIGN].has_explicit_text);
    assert(is_self_labeled_button_texture(specs[BTN_CAMPAIGN]));
    assert(is_self_labeled_button_texture(specs[BTN_SKIRMISH]));
    assert(is_self_labeled_button_texture(specs[BTN_OPTIONS]));
    assert(is_self_labeled_button_texture(specs[BTN_EXIT]));

    // Blank frame + explicit Text= must NOT be treated as self-labeled (preserves native labels).
    const std::string blank_frame_ini =
        "[btnSkirmish]\n"
        "Text=Skirmish\n"
        "IdleTexture=MainMenu/button.png\n"
        "HoverTexture=MainMenu/button_c.png\n"
        "[btnOptions]\n"
        "IdleTexture=MainMenu/button.png\n";
    MenuButtonSpec blank_specs[BTN_COUNT];
    parse_main_menu_buttons(blank_frame_ini, blank_specs);
    assert(blank_specs[BTN_SKIRMISH].has_explicit_text);
    assert(!is_self_labeled_button_texture(blank_specs[BTN_SKIRMISH]));
    assert(!is_self_labeled_button_texture(blank_specs[BTN_OPTIONS]));
    assert(is_generic_button_frame_name("MainMenu/Button.PNG"));
    assert(!is_generic_button_frame_name("MainMenu/skirmish.png"));

    // YR sidebar button ID -> CnCNet button kind mapping.
    assert(map_yr_button_to_menu_kind(0x683, true) == -1); // Single Player stays native
    assert(map_yr_button_to_menu_kind(0x7F5E, true) == -1); // Play RA2 toggle stays native
    assert(map_yr_button_to_menu_kind(0x684, true) == BTN_ONLINE);
    assert(map_yr_button_to_menu_kind(0x578, true) == BTN_LAN);
    assert(map_yr_button_to_menu_kind(0x686, true) == BTN_EXTRAS);
    assert(map_yr_button_to_menu_kind(0x55C, true) == BTN_OPTIONS);
    assert(map_yr_button_to_menu_kind(0x3EE, true) == BTN_EXIT);
    assert(map_yr_button_to_menu_kind(0x688, false) == BTN_CAMPAIGN);
    assert(map_yr_button_to_menu_kind(0x689, false) == BTN_LOAD_GAME);
    assert(map_yr_button_to_menu_kind(0x579, false) == BTN_SKIRMISH);
    assert(map_yr_button_to_menu_kind(0x686, false) == BTN_BACK);

    // Unsupported Main Menu buttons omitted on custom mod sidebar (Play Online, Network/LAN).
    assert(is_unsupported_main_menu_button(0x684, true));
    assert(is_unsupported_main_menu_button(0x578, true));
    assert(!is_unsupported_main_menu_button(0x683, true));
    assert(!is_unsupported_main_menu_button(0x55C, true));
    assert(!is_unsupported_main_menu_button(0x684, false));
    assert(!is_unsupported_main_menu_button(0x578, false));

    // Theme palette parsing: GlobalThemeSettings base + DTACnCNetClient RGBA override.
    unsigned char pr = 0, pg = 0, pb = 0;
    assert(parse_rgb_triplet("20, 25, 30, 255", pr, pg, pb));
    assert(pr == 20 && pg == 25 && pb == 30);
    assert(!parse_rgb_triplet("10, 20", pr, pg, pb));

    MenuPalette pal;
    const std::string global_ini =
        "[General]\n"
        "UILabelColor=0,185,0\n"
        "AltUIBackgroundColor=0,0,0\n"
        "PanelBorderColor=168,168,168\n"
        "WindowBorderColor=168,168,168\n";
    parse_theme_palette(global_ini, pal);
    assert(pal.label_g == 185 && pal.bg_r == 0 && pal.panel_border_r == 168 && pal.has_window_border);

    const std::string theme_ini =
        "[General]\n"
        "AltUIBackgroundColor=20,24,28,255\n"
        "WindowBorderColor=255,24,24\n"
        "UILabelColor=255,255,240\n";
    parse_theme_palette(theme_ini, pal);
    assert(pal.bg_r == 20 && pal.bg_g == 24 && pal.bg_b == 28);
    assert(pal.panel_border_r == 168); // preserved from global base
    assert(pal.window_border_r == 255 && pal.window_border_g == 24 && pal.window_border_b == 24);
    assert(pal.label_r == 255 && pal.label_g == 255 && pal.label_b == 240);

    std::puts("mod_menu_theme_test: all checks passed");
    return 0;
}
