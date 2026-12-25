// SPDX-License-Identifier: GPL-3.0-or-later
// Generic mod expansion MIX mounting, 2-letter alternate INI suffix
// auto-detection, Ares/Phobos INI syntax (`+`, `[Child]:[Base]`, duplicate key
// override), and recursive `[#include]` / `[$Include]` loading.
// Every hook is gated on ra2port_mod_active() so vanilla RA2/YR is unchanged.
// Uses pure C storage (no C++ STL headers) because yr_units_objs defines WIN32
// under NDK libc++, which pulls in locale_win32.h if <vector>/<set>/<string>
// are included.
#include "always.h"
#include "globals.h"
#include "_mixfile.h"
#include "_pk.h"
#include "ccfile.h"
#include "rawfile.h"
#include "mixfile.h"
#include "ini.h"
#include "ccini.h"
#include "yr_mod_ini_helpers.hpp"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" int ra2port_mod_active();
extern "C" const char *ra2port_mod_root();
extern "C" int ra2port_add_mod_rename(const char *from, const char *to);

namespace {

bool equals_ignore_case(const char *a, const char *b)
{
    if (!a || !b) return false;
    while (*a && *b) {
        if (yr_mod_ini::to_lower_ascii(*a) != yr_mod_ini::to_lower_ascii(*b)) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

void lower_trim_copy(const char *raw, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    if (!raw) { out[0] = '\0'; return; }
    yr_mod_ini::copy_trimmed(raw, raw + strlen(raw), out, cap);
    for (size_t i = 0; out[i] != '\0'; ++i) {
        out[i] = yr_mod_ini::to_lower_ascii(out[i]);
    }
}

struct ModMixEntry {
    int num;
    char name[64];
};

int compare_mix_entry(const void *pa, const void *pb)
{
    const ModMixEntry *a = static_cast<const ModMixEntry *>(pa);
    const ModMixEntry *b = static_cast<const ModMixEntry *>(pb);
    if (a->num != b->num) return (b->num - a->num);
    return strcmp(a->name, b->name);
}

bool contains_string(const char list[][256], int count, const char *needle)
{
    for (int i = 0; i < count; ++i) {
        if (strcmp(list[i], needle) == 0) return true;
    }
    return false;
}

bool contains_suffix(const char list[][3], int count, const char suf[3])
{
    for (int i = 0; i < count; ++i) {
        if (list[i][0] == suf[0] && list[i][1] == suf[1]) return true;
    }
    return false;
}

void collect_section_values(INIClass &ini, const char *section_name,
                            char out[][256], int *count, int max_count)
{
    INIClass::INISection *sec = ini.Find_Section(section_name);
    if (!sec) return;
    INIClass::INIEntry *entry = sec->EntryList.First();
    while (entry && entry->Is_Valid() && *count < max_count) {
        if (entry->Value && *entry->Value) {
            yr_mod_ini::copy_trimmed(entry->Value, entry->Value + strlen(entry->Value),
                                     out[*count], 256);
            if (out[*count][0] != '\0') ++(*count);
        }
        entry = entry->Next();
    }
}

}  // namespace

void Yr_Mod_Mount_Expansion_Mixes()
{
    if (!ra2port_mod_active()) return;
    const char *root = ra2port_mod_root();
    if (!root || !*root) return;

    DIR *dir = opendir(root);
    if (!dir) return;

    ModMixEntry mixes[128];
    int mix_count = 0;
    char extra_mixes[16][64];
    int extra_count = 0;
    char suffixes[32][3];
    int suffix_count = 0;

    while (struct dirent *ent = readdir(dir)) {
        const char *name = ent->d_name;
        if (!name || name[0] == '.') continue;
        char suffix[3] = {};
        int num = 0;
        if (yr_mod_ini::is_numbered_expansion_mix(name, suffix, &num)) {
            if (mix_count < 128) {
                mixes[mix_count].num = num;
                strncpy(mixes[mix_count].name, name, sizeof(mixes[mix_count].name) - 1);
                mixes[mix_count].name[sizeof(mixes[mix_count].name) - 1] = '\0';
                ++mix_count;
            }
            if (!contains_suffix(suffixes, suffix_count, suffix) && suffix_count < 32) {
                suffixes[suffix_count][0] = suffix[0];
                suffixes[suffix_count][1] = suffix[1];
                suffixes[suffix_count][2] = '\0';
                ++suffix_count;
            }
        } else if (equals_ignore_case(name, "ares.mix")) {
            if (extra_count < 16) {
                strncpy(extra_mixes[extra_count], name, sizeof(extra_mixes[extra_count]) - 1);
                extra_mixes[extra_count][sizeof(extra_mixes[extra_count]) - 1] = '\0';
                ++extra_count;
            }
        } else if (yr_mod_ini::is_rules_suffix_ini(name, suffix)) {
            if (!contains_suffix(suffixes, suffix_count, suffix) && suffix_count < 32) {
                suffixes[suffix_count][0] = suffix[0];
                suffixes[suffix_count][1] = suffix[1];
                suffixes[suffix_count][2] = '\0';
                ++suffix_count;
            }
        }
    }
    closedir(dir);

    if (mix_count > 1) qsort(mixes, static_cast<size_t>(mix_count), sizeof(ModMixEntry), compare_mix_entry);
    for (int i = 0; i < mix_count; ++i) {
        MFCD *m = new MFCD(mixes[i].name, &FastKey);
        if (m) {
            ExpandMix.Add(m);
            fprintf(stderr, "mod: mounted expansion archive %s\n", mixes[i].name);
        }
    }
    for (int i = 0; i < extra_count; ++i) {
        MFCD *m = new MFCD(extra_mixes[i], &FastKey);
        if (m) {
            ExpandMix.Add(m);
            fprintf(stderr, "mod: mounted extension archive %s\n", extra_mixes[i]);
        }
    }

    static const char *const kStems[] = {"RULES", "ART", "AI", "SOUND", "EVA", "THEME", "MPMODES"};
    for (int i = 0; i < suffix_count; ++i) {
        char c1 = suffixes[i][0];
        char c2 = suffixes[i][1];
        if (c1 >= 'a' && c1 <= 'z') c1 = static_cast<char>(c1 - 'a' + 'A');
        if (c2 >= 'a' && c2 <= 'z') c2 = static_cast<char>(c2 - 'a' + 'A');
        char up[3] = {c1, c2, '\0'};
        for (size_t s = 0; s < sizeof(kStems) / sizeof(kStems[0]); ++s) {
            char canon[64];
            char alt[64];
            snprintf(canon, sizeof(canon), "%sMD.INI", kStems[s]);
            snprintf(alt, sizeof(alt), "%s%s.INI", kStems[s], up);
            if (CCFileClass(alt).Is_Available(0)) {
                ra2port_add_mod_rename(canon, alt);
            }
        }
        char theme_mix[64];
        snprintf(theme_mix, sizeof(theme_mix), "THEME%s.MIX", up);
        if (RawFileClass(theme_mix).Is_Available()) {
            ra2port_add_mod_rename("THEMEMD.MIX", theme_mix);
        }
        static const char *const kArchivePairs[][2] = {
            {"AUDIOMD.BAG", "AUDIO%s.BAG"},
            {"AUDIO.BAG",   "AUDIO%s.BAG"},
            {"AUDIOMD.IDX", "AUDIO%s.IDX"},
            {"AUDIO.IDX",   "AUDIO%s.IDX"},
            {"AUDIOMD.MIX", "AUDIO%s.MIX"},
            {"LANGMD.MIX",  "LANG%s.MIX"},
        };
        for (size_t a = 0; a < sizeof(kArchivePairs) / sizeof(kArchivePairs[0]); ++a) {
            char alt_arch[64];
            snprintf(alt_arch, sizeof(alt_arch), kArchivePairs[a][1], up);
            if (RawFileClass(alt_arch).Is_Available() || CCFileClass(alt_arch).Is_Available(0)) {
                ra2port_add_mod_rename(kArchivePairs[a][0], alt_arch);
            }
        }
    }
}

void Yr_Mod_INI_Rewrite_Plus_Key(char *key, size_t cap)
{
    if (!ra2port_mod_active() || !key || strcmp(key, "+") != 0) return;
    static unsigned long counter = 0;
    yr_mod_ini::format_auto_key(counter++, key, cap);
}

void Yr_Mod_INI_Parse_Header(const char *line,
                             char *section_out, size_t sec_cap,
                             char *base_out, size_t base_cap)
{
    if (!ra2port_mod_active()) {
        if (base_out && base_cap > 0) base_out[0] = '\0';
        char tmp[512];
        strncpy(tmp, line ? line : "", sizeof(tmp) - 1);
        tmp[sizeof(tmp) - 1] = '\0';
        char *p = tmp;
        while (*p && yr_mod_ini::is_space_ascii(*p)) ++p;
        if (*p == '[') {
            char *close = strchr(p + 1, ']');
            if (close) *close = '\0';
            yr_mod_ini::copy_trimmed(p + 1, p + 1 + strlen(p + 1), section_out, sec_cap);
        } else if (section_out && sec_cap > 0) {
            section_out[0] = '\0';
        }
        return;
    }
    yr_mod_ini::parse_section_header(line, section_out, sec_cap, base_out, base_cap);
}

void Yr_Mod_INI_Copy_Base_Fresh(INIClass &ini, INIClass::INISection *dst, const char *base_name)
{
    if (!ra2port_mod_active() || !dst || !base_name || !*base_name) return;
    INIClass::INISection *src = ini.Find_Section(base_name);
    if (!src) return;
    INIClass::INIEntry *e = src->EntryList.First();
    while (e && e->Is_Valid()) {
        INIClass::INIEntry *copy = new INIClass::INIEntry(
            strdup(e->Entry), strdup(e->Value), NULL, NULL, 0, 0, 0);
        if (!copy) break;
        dst->EntryIndex.Add_Index(copy->Index_ID(), copy);
        dst->EntryList.Add_Tail(copy);
        e = e->Next();
    }
}

void Yr_Mod_INI_Copy_Base_Merge(INIClass &ini, const char *dst_section, const char *base_name)
{
    if (!ra2port_mod_active() || !dst_section || !*dst_section || !base_name || !*base_name) return;
    INIClass::INISection *src = ini.Find_Section(base_name);
    if (!src) return;
    INIClass::INIEntry *e = src->EntryList.First();
    while (e && e->Is_Valid()) {
        ini.Put_String(dst_section, e->Entry, e->Value);
        e = e->Next();
    }
}

int Yr_Mod_INI_Override_Existing(INIClass::INISection *secptr, const char *key, const char *val)
{
    if (!ra2port_mod_active() || !secptr || !key || !val) return 0;
    INIClass::INIEntry *existing = secptr->Find_Entry(key);
    if (!existing) return 0;
    free(existing->Value);
    existing->Value = strdup(val);
    return 1;
}

void Yr_Mod_INI_Process_Includes(CCINIClass &ini)
{
    if (!ra2port_mod_active()) return;
    static const int kMaxIncludes = 128;
    char visited[kMaxIncludes][256];
    int visited_count = 0;
    int loaded = 0;
    bool progress = true;
    while (progress && loaded < kMaxIncludes) {
        progress = false;
        char candidates[kMaxIncludes][256];
        int cand_count = 0;
        collect_section_values(ini, "#include", candidates, &cand_count, kMaxIncludes);
        collect_section_values(ini, "$Include", candidates, &cand_count, kMaxIncludes);
        for (int i = 0; i < cand_count; ++i) {
            char key[256];
            lower_trim_copy(candidates[i], key, sizeof(key));
            if (key[0] == '\0' || contains_string(visited, visited_count, key)) continue;
            if (visited_count < kMaxIncludes) {
                strncpy(visited[visited_count], key, 255);
                visited[visited_count][255] = '\0';
                ++visited_count;
            }
            if (++loaded > kMaxIncludes) break;
            CCFileClass inc_file(candidates[i]);
            if (inc_file.Is_Available(0)) {
                ini.INIClass::Load(inc_file, false);
                fprintf(stderr, "mod: included INI %s\n", candidates[i]);
                progress = true;
            }
        }
    }
}
