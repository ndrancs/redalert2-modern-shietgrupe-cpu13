// SPDX-License-Identifier: GPL-3.0-or-later
// A mod's game mode merged into a skirmish or multiplayer map (lane C16; not original behaviour): Read_Scenario_INI
// 0x00686730 (yr/fixups.json) reads the file Yr_Mod_Scenario names. The map is read through the game's own file
// class (a loose file or one inside a MIX) and handed to the port (port/src/mod_game_mode.cpp), which merges the
// mod launcher's game mode and option INIs over it into spawnmap.ini in the write folder, as a mod's CnCNet client
// does before it starts the game. A campaign mission, a game without a mod, or a mod without game modes reads its
// map as it is.
#include "always.h"
#include "ccfile.h"
#include "globals.h"
#include "session.h"
#include "netshare.h"

#include <stdio.h>
#include <stdlib.h>

extern "C" bool ra2port_game_modes_active(void);
extern "C" const char *ra2port_scenario_overlay(const char *name, const char *data, int size, int skirmish);

char const *Yr_Mod_Scenario(char const *fname)
{
    if (fname == NULL || Session.Type == GAME_NORMAL || !ra2port_game_modes_active()) return fname;
    CCFileClass file(fname);
    if (!file.Is_Available()) return fname;
    int size = file.Size();
    if (size <= 0) return fname;
    char *data = (char *)malloc((size_t)size);
    if (data == NULL) return fname;
    int got = file.Read(data, size);
    file.Close();
    char const *merged = got > 0 ? ra2port_scenario_overlay(fname, data, got, Session.Type == GAME_SKIRMISH) : NULL;
    free(data);
    return merged ? merged : fname;
}

// The mod's maps in the skirmish and multiplayer list (lane C16; not original behaviour), at the end of
// Read_Scenario_Descriptions 0x00699980 (yr/fixups.json). With a mod running: a listed map the game cannot read is
// dropped (a mod's maps MIX that replaces the stock one leaves the stock
// MISSIONSMD.PKT naming maps it lacks: the first of them stopped a skirmish with "unable to read scenario"), then
// the maps of the mod's CnCNet client (port/src/mod_game_mode.cpp ra2port_mod_map) are added. A mod whose client
// has a maps list gets only those maps (the game's own list is dropped first, as its client offers only its own);
// each read as a .yrm is (its [Basic] game modes, name and players; the maps list's description wins).
extern "C" bool ra2port_mod_map(int index, char *file, int file_size, char *description, int desc_size, int *min_players,
                                int *max_players);
extern "C" const char *ra2port_mod_dir_c(void);
void __fastcall Read_Map_Header(char const *filename, wchar_t *description, char *digest, char *game_modes, bool *official,
                                int *min_players, int *max_players);

namespace {
char const *Base_Name(char const *path)
{
    char const *base = path;
    for (char const *p = path; *p; ++p) if (*p == '\\' || *p == '/') base = p + 1;
    return base;
}

void norm_map_key_gm(char const *in, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!in) return;
    size_t n = 0;
    for (size_t i = 0; in[i] && n + 1 < cap; ++i) {
        char c = in[i];
        if (c == '\\') c = '/';
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        out[n++] = c;
    }
    out[n] = '\0';
    if (n >= 4 && strcmp(out + n - 4, ".map") == 0) out[n - 4] = '\0';
}

bool read_skirmish_target_map(char *out, size_t cap)
{
    out[0] = '\0';
    char const *path = getenv("RA2_NATIVE_SKIRMISH_LAUNCH");
    if (!path || !*path) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char line[512];
    bool found = false;
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = line;
        char *v = eq + 1;
        while (*k == ' ' || *k == '\t') ++k;
        size_t kl = strlen(k);
        while (kl > 0 && (k[kl - 1] == ' ' || k[kl - 1] == '\t' || k[kl - 1] == '\r' || k[kl - 1] == '\n')) k[--kl] = '\0';
        if (stricmp(k, "map") == 0) {
            while (*v == ' ' || *v == '\t') ++v;
            size_t vl = strlen(v);
            while (vl > 0 && (v[vl - 1] == ' ' || v[vl - 1] == '\t' || v[vl - 1] == '\r' || v[vl - 1] == '\n')) v[--vl] = '\0';
            if (vl > 0) {
                strncpy(out, v, cap - 1);
                out[cap - 1] = '\0';
                found = true;
            }
            break;
        }
    }
    fclose(f);
    return found;
}
}

void Yr_Mod_Add_Maps(DynamicVectorClass<MultiMission *> &scenarios)
{
    if (ra2port_mod_dir_c() == NULL) return;
    // Fast-path: direct campaign launch does not need the multiplayer map list at all.
    char const *camp_env = getenv("RA2_NATIVE_CAMPAIGN_LAUNCH");
    if (camp_env && *camp_env) {
        fprintf(stderr, "mod: direct campaign launch: skipping client multiplayer map scan\n");
        return;
    }
    // Fast-path: direct skirmish launch only needs its target map instead of scanning 400+ .map headers.
    char target_map[260];
    bool has_target = read_skirmish_target_map(target_map, sizeof(target_map));
    if (has_target) {
        char want_norm[260], want_base[128];
        norm_map_key_gm(target_map, want_norm, sizeof(want_norm));
        norm_map_key_gm(Base_Name(target_map), want_base, sizeof(want_base));
        char file[260], text[128];
        int match_idx = -1, min_p = 2, max_p = 8;
        int base_match = -1, b_min = 2, b_max = 8;
        char b_file[260], b_text[128];
        b_file[0] = b_text[0] = '\0';
        for (int index = 0; ; ++index) {
            int mn = 2, mx = 8;
            if (!ra2port_mod_map(index, file, sizeof(file), text, sizeof(text), &mn, &mx)) break;
            char cand_norm[260], cand_base[128];
            norm_map_key_gm(file, cand_norm, sizeof(cand_norm));
            if (strcmp(cand_norm, want_norm) == 0) {
                match_idx = index; min_p = mn; max_p = mx;
                break;
            }
            if (Base_Name(target_map) == target_map) {
                norm_map_key_gm(Base_Name(file), cand_base, sizeof(cand_base));
                if (cand_base[0] && strcmp(cand_base, want_base) == 0) {
                    base_match = base_match == -1 ? index : -2; b_min = mn; b_max = mx;
                    strncpy(b_file, file, sizeof(b_file) - 1); b_file[sizeof(b_file) - 1] = '\0';
                    strncpy(b_text, text, sizeof(b_text) - 1); b_text[sizeof(b_text) - 1] = '\0';
                }
            }
        }
        if (match_idx >= 0 || base_match >= 0) {
            char const *use_file = (match_idx >= 0) ? file : b_file;
            char const *use_text = (match_idx >= 0) ? text : b_text;
            int use_min = (match_idx >= 0) ? min_p : b_min;
            int use_max = (match_idx >= 0) ? max_p : b_max;
            for (int i = 0; i < scenarios.Count(); ++i) delete scenarios[i];
            scenarios.Clear();
            wchar_t description[64];
            char digest[32] = "No Digest", modes[256] = "";
            bool official = false;
            int map_min = use_min, map_max = use_max;
            description[0] = L'\0';
            Read_Map_Header(use_file, description, digest, modes, &official, &map_min, &map_max);
            if (use_text[0] != '\0') {
                size_t n = 0;
                for (; use_text[n] != '\0' && n + 1 < sizeof(description) / sizeof(description[0]); ++n)
                    description[n] = (wchar_t)(unsigned char)use_text[n];
                description[n] = L'\0';
            }
            scenarios.Add(new MultiMission(use_file, description, digest, official, modes, use_min, use_max));
            fprintf(stderr, "mod: fast-path skirmish launch: loaded single map %s\n", use_file);
            return;
        }
    }
    // A mod with a client maps list offers only the client's maps, as its client does: the game's own list (its
    // MISSIONSMD.PKT, .yro and .yrm maps, which such mods often leave pointing at maps they replaced) is dropped.
    {
        char probe_file[260], probe_text[16];
        int probe_min = 0, probe_max = 0;
        if (ra2port_mod_map(0, probe_file, sizeof(probe_file), probe_text, sizeof(probe_text), &probe_min, &probe_max)) {
            int count = scenarios.Count();
            for (int i = 0; i < count; ++i) delete scenarios[i];
            scenarios.Clear();
            if (count) fprintf(stderr, "mod: the game's %d listed maps left out: the mod's client maps list is used instead\n", count);
        }
    }
    int dropped = 0;
    for (int i = scenarios.Count() - 1; i >= 0; --i) {
        MultiMission *m = scenarios[i];
        if (m == NULL) continue;
        char const *name = m->Get_Filename();
        if (name == NULL || *name == '\0' || !stricmp(name, "RandMap.Sed")) continue;
        if (CCFileClass(name).Is_Available()) continue;
        if (dropped < 8) fprintf(stderr, "mod: map %s is listed but missing: left out of the map list\n", name);
        ++dropped;
        scenarios.Delete_Index(i);
        delete m;
    }
    if (dropped) fprintf(stderr, "mod: %d listed maps missing, left out\n", dropped);
    int added = 0;
    char file[260], text[128];
    for (int index = 0; ; ++index) {
        int min_players = 2, max_players = 8;
        if (!ra2port_mod_map(index, file, sizeof(file), text, sizeof(text), &min_players, &max_players)) break;
        bool dup = false;
        for (int i = 0; i < scenarios.Count() && !dup; ++i)
            if (scenarios[i] && !stricmp(scenarios[i]->Get_Filename(), file)) dup = true;
        if (dup) continue;
        wchar_t description[64];
        char digest[32] = "No Digest", modes[256] = "";
        bool official = false;
        int map_min = min_players, map_max = max_players;
        description[0] = L'\0';
        Read_Map_Header(file, description, digest, modes, &official, &map_min, &map_max);
        if (text[0] != '\0') {
            size_t n = 0;
            for (; text[n] != '\0' && n + 1 < sizeof(description) / sizeof(description[0]); ++n) description[n] = (wchar_t)(unsigned char)text[n];
            description[n] = L'\0';
        }
        if (description[0] == L'\0') {
            size_t n = 0;
            char const *base = Base_Name(file);
            for (; base[n] != '\0' && n + 1 < sizeof(description) / sizeof(description[0]); ++n) description[n] = (wchar_t)(unsigned char)base[n];
            description[n] = L'\0';
        }
        scenarios.Add(new MultiMission(file, description, digest, official, modes, min_players, max_players));
        ++added;
    }
    if (added) fprintf(stderr, "mod: %d client maps added to the map list (%d in all)\n", added, scenarios.Count());
}

// The network game setup screens (the host's and the guest's; lane C16, not original behaviour): a mod's game mode
// is merged on each computer from its own choice (Options > Enhancements > Mod settings), never sent to the other
// players, so different choices make the game go out of sync. When the screen opens with a mod whose maps are merged
// (ra2port_game_modes_active) a notice in its message list says which mode this computer uses and that every
// player must choose the same. From Options_Dialog_Proc's and the guest screen's set-up (yr/fixups.json,
// DisplayGameopts(window, 1)); once per screen.
extern "C" const char *ra2port_game_mode_summary(void);

void Yr_Mod_Lobby_Notice(HWND window)
{
    static HWND noted = NULL;
    if (window == NULL || window == noted) return;
    if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH || !ra2port_game_modes_active()) return;
    noted = window;
    char text[512];
    snprintf(text, sizeof(text),
             "Mod game mode on this computer: %s.\nEach player's own choice is used: all must choose the same\n"
             "(Options > Enhancements > Mod), or the game goes out of sync.",
             ra2port_game_mode_summary());
    wchar_t wide[512];
    size_t n = 0;
    for (; text[n] != '\0' && n + 1 < sizeof(wide) / sizeof(wide[0]); ++n) wide[n] = (wchar_t)(unsigned char)text[n];
    wide[n] = L'\0';
    HWND list = GetDlgItem(window, 0x53F);
    if (list != NULL) _DrawMessage(-1, wide, list);
    fprintf(stderr, "mod: lobby notice: %s\n", text);
}
