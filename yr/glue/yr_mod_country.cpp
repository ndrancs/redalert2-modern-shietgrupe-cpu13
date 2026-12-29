// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares country presentation: File.Flag, MenuText.Status, ListIndex,
// File.LoadScreen, File.LoadScreenPAL, LoadScreenText.*, ParentCountry copy,
// and PCX loadscreen blitting.
// Every entry point is gated on ra2port_mod_active() so vanilla RA2/YR is
// unchanged. Pure C storage (no C++ STL headers) because yr_units_objs defines
// WIN32 under NDK libc++.
#include "always.h"
#include "globals.h"
#include "houstype.h"
#include "house.h"
#include "unittype.h"
#include "infatype.h"
#include "ini.h"
#include "ccini.h"
#include "surface.h"
#include "rect.h"
#include "srfcache.h"
#include "scheme.h"
#include "yr_mod_country_helpers.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" int ra2port_mod_active();
extern "C" char const *ra2port_game_file_name(char const *name);

namespace {

static const int kMaxCountries = 64;

struct CountryPresentation {
    bool initialized;
    char flag[32];
    char status_key[64];
    char load_screen[32];
    char load_screen_pal[32];
    char load_name[64];
    char load_special_name[64];
    char load_brief[64];
    char load_color[48];
    char start_mp_types[256];
    int list_index;
    int random_weight;
    int ai_random_weight;
    int parent_index;
    bool has_flag;
    bool has_status;
    bool has_load_screen;
    bool has_load_screen_pal;
    bool has_load_name;
    bool has_load_special_name;
    bool has_load_brief;
    bool has_load_color;
    bool has_start_mp_types;
    bool has_list_index;
    bool has_random_weight;
    bool has_ai_random_weight;
};

CountryPresentation g_countries[kMaxCountries];

void ensure_initialized(int idx)
{
    if (idx < 0 || idx >= kMaxCountries) return;
    CountryPresentation &c = g_countries[idx];
    if (c.initialized) return;
    memset(&c, 0, sizeof(c));
    c.initialized = true;
    yr_mod_country::StockDefaults def = yr_mod_country::stock_defaults(idx);
    strncpy(c.flag, def.flag, sizeof(c.flag) - 1);
    strncpy(c.status_key, def.status_key, sizeof(c.status_key) - 1);
    strncpy(c.load_screen, def.load_screen, sizeof(c.load_screen) - 1);
    strncpy(c.load_screen_pal, def.load_screen_pal, sizeof(c.load_screen_pal) - 1);
    c.list_index = 100;
    c.random_weight = 1;
    c.ai_random_weight = 1;
    c.parent_index = -1;
}

bool read_nonempty_key(CCINIClass &ini, const char *section, const char *key,
                       char *out, size_t cap)
{
    char buf[128];
    buf[0] = '\0';
    if (!ini.Is_Present(section, key)) return false;
    ini.Get_String(section, key, "", buf, sizeof(buf));
    yr_mod_country::copy_trimmed(buf, out, cap);
    return true;
}

}  // namespace

void Yr_Mod_Country_Reset()
{
    memset(g_countries, 0, sizeof(g_countries));
}

int Yr_Mod_Country_Parent(int house_index)
{
    if (!ra2port_mod_active() || house_index < 0 || house_index >= kMaxCountries) return -1;
    if (!g_countries[house_index].initialized) return -1;
    return g_countries[house_index].parent_index;
}

void Yr_Mod_Country_Read_INI(HouseTypeClass *ht, CCINIClass &ini)
{
    if (!ra2port_mod_active() || !ht) return;
    int idx = static_cast<int>(ht->House);
    if (idx < 0 || idx >= kMaxCountries) return;

    ensure_initialized(idx);
    CountryPresentation &c = g_countries[idx];
    const char *section = ht->Name();
    if (!section || !*section) return;

    char val[128];
    if (read_nonempty_key(ini, section, "File.Flag", val, sizeof(val))) {
        if (val[0] != '\0') {
            if (yr_mod_country::is_none_value(val)) {
                c.flag[0] = '\0';
            } else {
                yr_mod_country::lowercase_copy(val, c.flag, sizeof(c.flag));
            }
            c.has_flag = true;
        }
    }
    if (read_nonempty_key(ini, section, "MenuText.Status", val, sizeof(val)) && val[0] != '\0') {
        strncpy(c.status_key, val, sizeof(c.status_key) - 1);
        c.status_key[sizeof(c.status_key) - 1] = '\0';
        c.has_status = true;
    }
    if (read_nonempty_key(ini, section, "File.LoadScreen", val, sizeof(val)) && val[0] != '\0') {
        yr_mod_country::lowercase_copy(val, c.load_screen, sizeof(c.load_screen));
        c.has_load_screen = true;
    }
    if (read_nonempty_key(ini, section, "File.LoadScreenPAL", val, sizeof(val)) && val[0] != '\0') {
        yr_mod_country::lowercase_copy(val, c.load_screen_pal, sizeof(c.load_screen_pal));
        c.has_load_screen_pal = true;
    }
    if (read_nonempty_key(ini, section, "LoadScreenText.Name", val, sizeof(val)) && val[0] != '\0') {
        strncpy(c.load_name, val, sizeof(c.load_name) - 1);
        c.load_name[sizeof(c.load_name) - 1] = '\0';
        c.has_load_name = true;
    }
    if (read_nonempty_key(ini, section, "LoadScreenText.SpecialName", val, sizeof(val)) && val[0] != '\0') {
        strncpy(c.load_special_name, val, sizeof(c.load_special_name) - 1);
        c.load_special_name[sizeof(c.load_special_name) - 1] = '\0';
        c.has_load_special_name = true;
    }
    if (read_nonempty_key(ini, section, "LoadScreenText.Brief", val, sizeof(val)) && val[0] != '\0') {
        strncpy(c.load_brief, val, sizeof(c.load_brief) - 1);
        c.load_brief[sizeof(c.load_brief) - 1] = '\0';
        c.has_load_brief = true;
    }
    if (read_nonempty_key(ini, section, "LoadScreenText.Color", val, sizeof(val)) && val[0] != '\0') {
        strncpy(c.load_color, val, sizeof(c.load_color) - 1);
        c.load_color[sizeof(c.load_color) - 1] = '\0';
        c.has_load_color = true;
    }
    if (ini.Is_Present(section, "StartInMultiplayer.Types")) {
        char sbuf[256];
        sbuf[0] = '\0';
        ini.Get_String(section, "StartInMultiplayer.Types", "", sbuf, sizeof(sbuf));
        yr_mod_country::copy_trimmed(sbuf, c.start_mp_types, sizeof(c.start_mp_types));
        c.has_start_mp_types = true;
    }

    // Inherit unset presentation fields from ParentCountry (per Ares rules).
    const char *parent_name = ht->ParentCountry;
    if (parent_name && *parent_name) {
        int pidx = static_cast<int>(HouseTypeClass::From_Name(parent_name));
        if (pidx >= 0 && pidx < kMaxCountries && pidx != idx) {
            c.parent_index = pidx;
            ensure_initialized(pidx);
            const CountryPresentation &p = g_countries[pidx];
            if (!c.has_flag) {
                memcpy(c.flag, p.flag, sizeof(c.flag));
                c.has_flag = p.has_flag;
            }
            if (!c.has_status) {
                memcpy(c.status_key, p.status_key, sizeof(c.status_key));
                c.has_status = p.has_status;
            }
            if (!c.has_load_screen) {
                memcpy(c.load_screen, p.load_screen, sizeof(c.load_screen));
                c.has_load_screen = p.has_load_screen;
            }
            if (!c.has_load_screen_pal) {
                memcpy(c.load_screen_pal, p.load_screen_pal, sizeof(c.load_screen_pal));
                c.has_load_screen_pal = p.has_load_screen_pal;
            }
            if (!c.has_load_name) {
                memcpy(c.load_name, p.load_name, sizeof(c.load_name));
                c.has_load_name = p.has_load_name;
            }
            if (!c.has_load_special_name) {
                memcpy(c.load_special_name, p.load_special_name, sizeof(c.load_special_name));
                c.has_load_special_name = p.has_load_special_name;
            }
            if (!c.has_load_brief) {
                memcpy(c.load_brief, p.load_brief, sizeof(c.load_brief));
                c.has_load_brief = p.has_load_brief;
            }
            if (!c.has_load_color) {
                memcpy(c.load_color, p.load_color, sizeof(c.load_color));
                c.has_load_color = p.has_load_color;
            }
            if (!c.has_start_mp_types) {
                memcpy(c.start_mp_types, p.start_mp_types, sizeof(c.start_mp_types));
                c.has_start_mp_types = p.has_start_mp_types;
            }
            if (!c.has_list_index) {
                c.list_index = p.list_index + 1;
            }
        }
    }

    if (ini.Is_Present(section, "ListIndex")) {
        c.list_index = ini.Get_Int(section, "ListIndex", c.list_index);
        c.has_list_index = true;
    }
    if (ini.Is_Present(section, "RandomSelectionWeight")) {
        c.random_weight = ini.Get_Int(section, "RandomSelectionWeight", c.random_weight);
        c.has_random_weight = true;
        if (!c.has_ai_random_weight) {
            c.ai_random_weight = c.random_weight;
        }
    }
    if (ini.Is_Present(section, "AIRandomSelectionWeight")) {
        c.ai_random_weight = ini.Get_Int(section, "AIRandomSelectionWeight", c.ai_random_weight);
        c.has_ai_random_weight = true;
    }
}

char const *Yr_Mod_Country_Flag_Name(int country)
{
    if (country >= 0 && country < kMaxCountries) {
        ensure_initialized(country);
        if (g_countries[country].flag[0] != '\0') {
            return g_countries[country].flag;
        }
    }
    return "rani.pcx";
}

char const *Yr_Mod_Country_Status_Key(int country)
{
    if (country >= 0 && country < kMaxCountries) {
        ensure_initialized(country);
        if (g_countries[country].status_key[0] != '\0') {
            return g_countries[country].status_key;
        }
    }
    return "GUI:Unknown";
}

int Yr_Mod_Country_List_Index(int country)
{
    if (country >= 0 && country < kMaxCountries) {
        ensure_initialized(country);
        return g_countries[country].list_index;
    }
    return 100;
}

void Yr_Mod_Country_LoadScreen(int country, char const *suffix, char *out, size_t cap)
{
    if (country >= 0 && country < kMaxCountries) {
        ensure_initialized(country);
        yr_mod_country::format_loadscreen(g_countries[country].load_screen, suffix, out, cap);
        return;
    }
    yr_mod_country::format_loadscreen("ls%sobs.shp", suffix, out, cap);
}

char const *Yr_Mod_Country_LoadScreen_PAL(int country)
{
    if (country >= 0 && country < kMaxCountries) {
        ensure_initialized(country);
        if (g_countries[country].load_screen_pal[0] != '\0') {
            return g_countries[country].load_screen_pal;
        }
    }
    return "mplsobs.pal";
}

char const *Yr_Mod_Country_Load_Text(int country, int which)
{
    if (country < 0 || country >= kMaxCountries) return NULL;
    ensure_initialized(country);
    const CountryPresentation &c = g_countries[country];
    if (which == 0) return c.load_name[0] ? c.load_name : NULL;
    if (which == 1) return c.load_special_name[0] ? c.load_special_name : NULL;
    if (which == 2) return c.load_brief[0] ? c.load_brief : NULL;
    return NULL;
}

int Yr_Mod_Country_Is_PCX(char const *name)
{
    return yr_mod_country::ends_with_pcx(name) ? 1 : 0;
}

ColorScheme *Yr_Mod_Country_Load_Color(int country)
{
    if (!ra2port_mod_active() || country < 0 || country >= kMaxCountries) return NULL;
    ensure_initialized(country);
    const CountryPresentation &c = g_countries[country];
    if (!c.has_load_color || !c.load_color[0] || yr_mod_country::is_none_value(c.load_color)) {
        return NULL;
    }
    return Fetch_Scheme_By_Name(c.load_color, 1);
}

static const int kMaxMissingPcx = 256;
static char g_missing_pcx[kMaxMissingPcx][64];
static int g_missing_pcx_count = 0;

int Yr_Mod_PCX_Is_Missing(char const *name)
{
    if (!name || !*name) return 1;
    char low[64];
    yr_mod_country::lowercase_copy(name, low, sizeof(low));
    for (int i = 0; i < g_missing_pcx_count; ++i) {
        if (strcmp(g_missing_pcx[i], low) == 0) return 1;
    }
    return 0;
}

void Yr_Mod_PCX_Mark_Missing(char const *name)
{
    if (!name || !*name || g_missing_pcx_count >= kMaxMissingPcx) return;
    char low[64];
    yr_mod_country::lowercase_copy(name, low, sizeof(low));
    for (int i = 0; i < g_missing_pcx_count; ++i) {
        if (strcmp(g_missing_pcx[i], low) == 0) return;
    }
    strncpy(g_missing_pcx[g_missing_pcx_count], low, sizeof(g_missing_pcx[0]) - 1);
    g_missing_pcx[g_missing_pcx_count][sizeof(g_missing_pcx[0]) - 1] = '\0';
    ++g_missing_pcx_count;
}

int Yr_Mod_Country_Blit_PCX(Surface *dst, char const *name, int x, int y)
{
    if (!ra2port_mod_active() || !dst || !name || !*name) return 0;
    Surface *pcx = SurfaceCache.GetSurface(name, NULL);
    if (!pcx) return 0;
    Rect src_rect = pcx->Get_Rect();
    int dst_w = dst->Get_Width();
    int dst_h = dst->Get_Height();
    if (src_rect.Width <= 0 || src_rect.Height <= 0 || dst_w <= 0 || dst_h <= 0) return 0;
    int draw_x = x;
    int draw_y = y;
    int draw_w = src_rect.Width;
    int draw_h = src_rect.Height;
    // Center if oversized or mismatched relative to target surface, clamped cleanly.
    if (draw_x + draw_w > dst_w || draw_y + draw_h > dst_h || draw_x < 0 || draw_y < 0) {
        draw_x = (dst_w - draw_w) / 2;
        draw_y = (dst_h - draw_h) / 2;
    }
    int src_x = 0, src_y = 0;
    if (draw_x < 0) { src_x = -draw_x; draw_w -= src_x; draw_x = 0; }
    if (draw_y < 0) { src_y = -draw_y; draw_h -= src_y; draw_y = 0; }
    if (draw_x + draw_w > dst_w) draw_w = dst_w - draw_x;
    if (draw_y + draw_h > dst_h) draw_h = dst_h - draw_y;
    if (draw_w <= 0 || draw_h <= 0) return 0;
    Rect clip_src(src_x, src_y, draw_w, draw_h);
    Rect dst_rect(draw_x, draw_y, draw_w, draw_h);
    dst->Blit_From(dst_rect, *pcx, clip_src, false, false);
    return 1;
}

int Yr_Mod_Country_Compare_Dropdown(void const *a, void const *b)
{
    return yr_mod_country::compare_dropdown_entry(a, b);
}

void Yr_Mod_Country_Sort_Dropdown(void *entries, int count)
{
    if (!entries || count <= 1) return;
    qsort(entries, static_cast<size_t>(count), sizeof(yr_mod_country::DropdownEntry),
          yr_mod_country::compare_dropdown_entry);
}

wchar_t const *Yr_Mod_Country_Fallback_UIName(int country)
{
    if (country >= 0 && country < HouseTypes.Count() && HouseTypes[country] && HouseTypes[country]->UIName) {
        return HouseTypes[country]->UIName;
    }
    return NULL;
}

int Yr_Mod_Active()
{
    return ra2port_mod_active();
}

char const *Yr_Mod_Game_File_Name(char const *name)
{
    return ra2port_game_file_name(name);
}

int Yr_Mod_Country_Populate_Start_Pool(HouseClass const *hptr,
                                       DynamicVectorClass<UnitTypeClass *> &units,
                                       DynamicVectorClass<InfantryTypeClass *> &infantry)
{
    if (!ra2port_mod_active() || !hptr || !hptr->Class) return 0;
    int idx = static_cast<int>(hptr->Class->House);
    if (idx < 0 || idx >= kMaxCountries) return 0;
    CountryPresentation const &c = g_countries[idx];
    if (!c.initialized || !c.has_start_mp_types) return 0;
    if (c.start_mp_types[0] == '\0' || yr_mod_country::is_none_value(c.start_mp_types)) return 0;

    char tokens[32][48];
    int n = yr_mod_country::split_csv_tokens(c.start_mp_types, tokens, 32);
    int added = 0;
    for (int t = 0; t < n; ++t) {
        if (tokens[t][0] == '\0') continue;
        bool matched = false;
        for (int u = 0; u < UnitTypes.Count(); ++u) {
            UnitTypeClass *ut = UnitTypes[u];
            if (ut && yr_mod_country::equals_ignore_case(ut->Name(), tokens[t])) {
                units.Add(ut);
                ++added;
                matched = true;
                break;
            }
        }
        if (matched) continue;
        for (int i = 0; i < InfantryTypes.Count(); ++i) {
            InfantryTypeClass *it = InfantryTypes[i];
            if (it && yr_mod_country::equals_ignore_case(it->Name(), tokens[t])) {
                infantry.Add(it);
                ++added;
                break;
            }
        }
    }
    return added > 0 ? 1 : 0;
}
