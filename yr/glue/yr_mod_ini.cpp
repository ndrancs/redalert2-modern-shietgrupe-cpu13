// SPDX-License-Identifier: GPL-3.0-or-later
// Generic mod expansion MIX mounting, 2-letter alternate INI suffix
// auto-detection, Ares/Phobos INI syntax (`+`, `[Child]:[Base]`, duplicate key
// override), and recursive `[#include]` / `[$Include]` loading.
// Every hook is gated on ra2port_mod_active() so vanilla RA2/YR is unchanged.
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
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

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

std::string lower_trim(const char *raw)
{
    if (!raw) return std::string();
    std::string s(raw);
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return std::string();
    size_t last = s.find_last_not_of(" \t\r\n");
    s = s.substr(first, last - first + 1);
    for (size_t i = 0; i < s.size(); ++i) s[i] = yr_mod_ini::to_lower_ascii(s[i]);
    return s;
}

std::string trim_copy(const char *raw)
{
    if (!raw) return std::string();
    std::string s(raw);
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return std::string();
    size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

void collect_section_values(INIClass &ini, const char *section_name, std::vector<std::string> &out)
{
    INIClass::INISection *sec = ini.Find_Section(section_name);
    if (!sec) return;
    INIClass::INIEntry *entry = sec->EntryList.First();
    while (entry && entry->Is_Valid()) {
        if (entry->Value && *entry->Value) out.push_back(trim_copy(entry->Value));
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

    struct MixEntry {
        int num;
        std::string name;
    };
    std::vector<MixEntry> mixes;
    std::vector<std::string> extra_mixes;
    std::set<std::string> suffixes;

    while (struct dirent *ent = readdir(dir)) {
        const char *name = ent->d_name;
        if (!name || name[0] == '.') continue;
        char suffix[3] = {};
        int num = 0;
        if (yr_mod_ini::is_numbered_expansion_mix(name, suffix, &num)) {
            mixes.push_back(MixEntry{num, name});
            suffixes.insert(std::string(suffix));
        } else if (equals_ignore_case(name, "ares.mix")) {
            extra_mixes.push_back(std::string(name));
        } else if (yr_mod_ini::is_rules_suffix_ini(name, suffix)) {
            suffixes.insert(std::string(suffix));
        }
    }
    closedir(dir);

    std::sort(mixes.begin(), mixes.end(), [](const MixEntry &a, const MixEntry &b) {
        if (a.num != b.num) return a.num > b.num;
        return a.name < b.name;
    });
    for (size_t i = 0; i < mixes.size(); ++i) {
        MFCD *m = new MFCD(mixes[i].name.c_str(), &FastKey);
        if (m) {
            ExpandMix.Add(m);
            fprintf(stderr, "mod: mounted expansion archive %s\n", mixes[i].name.c_str());
        }
    }
    for (size_t i = 0; i < extra_mixes.size(); ++i) {
        MFCD *m = new MFCD(extra_mixes[i].c_str(), &FastKey);
        if (m) {
            ExpandMix.Add(m);
            fprintf(stderr, "mod: mounted extension archive %s\n", extra_mixes[i].c_str());
        }
    }

    static const char *const kStems[] = {"RULES", "ART", "AI", "SOUND", "EVA", "THEME", "MPMODES"};
    for (std::set<std::string>::const_iterator it = suffixes.begin(); it != suffixes.end(); ++it) {
        char up[3] = {
            static_cast<char>(std::toupper(static_cast<unsigned char>((*it)[0]))),
            static_cast<char>(std::toupper(static_cast<unsigned char>((*it)[1]))),
            '\0'
        };
        for (size_t s = 0; s < sizeof(kStems) / sizeof(kStems[0]); ++s) {
            char canon[64];
            char alt[64];
            std::snprintf(canon, sizeof(canon), "%sMD.INI", kStems[s]);
            std::snprintf(alt, sizeof(alt), "%s%s.INI", kStems[s], up);
            if (CCFileClass(alt).Is_Available(0)) {
                ra2port_add_mod_rename(canon, alt);
            }
        }
        char theme_mix[64];
        std::snprintf(theme_mix, sizeof(theme_mix), "THEME%s.MIX", up);
        if (RawFileClass(theme_mix).Is_Available()) {
            ra2port_add_mod_rename("THEMEMD.MIX", theme_mix);
        }
    }
}

void Yr_Mod_INI_Rewrite_Plus_Key(char *key, size_t cap)
{
    if (!ra2port_mod_active() || !key || std::strcmp(key, "+") != 0) return;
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
        std::strncpy(tmp, line ? line : "", sizeof(tmp) - 1);
        tmp[sizeof(tmp) - 1] = '\0';
        char *p = tmp;
        while (*p && yr_mod_ini::is_space_ascii(*p)) ++p;
        if (*p == '[') {
            char *close = std::strchr(p + 1, ']');
            if (close) *close = '\0';
            yr_mod_ini::copy_trimmed(p + 1, p + 1 + std::strlen(p + 1), section_out, sec_cap);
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
    std::set<std::string> visited;
    int loaded = 0;
    bool progress = true;
    while (progress && loaded < 128) {
        progress = false;
        std::vector<std::string> candidates;
        collect_section_values(ini, "#include", candidates);
        collect_section_values(ini, "$Include", candidates);
        for (size_t i = 0; i < candidates.size(); ++i) {
            std::string key = lower_trim(candidates[i].c_str());
            if (key.empty() || !visited.insert(key).second) continue;
            if (++loaded > 128) break;
            CCFileClass inc_file(candidates[i].c_str());
            if (inc_file.Is_Available(0)) {
                ini.INIClass::Load(inc_file, false);
                fprintf(stderr, "mod: included INI %s\n", candidates[i].c_str());
                progress = true;
            }
        }
    }
}
