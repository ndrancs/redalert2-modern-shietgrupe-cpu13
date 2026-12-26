// SPDX-License-Identifier: GPL-3.0-or-later
// Pure, host-testable helpers for generic Ares country presentation:
// File.Flag, MenuText.Status, ListIndex, File.LoadScreen, File.LoadScreenPAL,
// LoadScreenText.*, and PCX loadscreen detection.
// Clean-room implementation from public docs / VERA20K-ANDROID / 0BSD specs.
#pragma once

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace yr_mod_country {

inline char to_lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline bool is_space_ascii(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

inline bool equals_ignore_case(const char *a, const char *b)
{
    if (!a || !b) return false;
    while (*a && *b) {
        if (to_lower_ascii(*a) != to_lower_ascii(*b)) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

inline void copy_trimmed(const char *src, char *dst, size_t cap)
{
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    const char *begin = src;
    const char *end = src + std::strlen(src);
    while (begin < end && is_space_ascii(*begin)) ++begin;
    while (end > begin && is_space_ascii(*(end - 1))) --end;
    size_t len = static_cast<size_t>(end - begin);
    if (len >= cap) len = cap - 1;
    if (len > 0) std::memcpy(dst, begin, len);
    dst[len] = '\0';
}

inline void lowercase_copy(const char *src, char *dst, size_t cap)
{
    if (!dst || cap == 0) return;
    copy_trimmed(src, dst, cap);
    for (size_t i = 0; dst[i] != '\0'; ++i) {
        dst[i] = to_lower_ascii(dst[i]);
    }
}

inline bool is_none_value(const char *s)
{
    if (!s) return true;
    char tmp[64];
    lowercase_copy(s, tmp, sizeof(tmp));
    return tmp[0] == '\0' || std::strcmp(tmp, "none") == 0 || std::strcmp(tmp, "<none>") == 0;
}

inline bool ends_with_pcx(const char *name)
{
    if (!name) return false;
    size_t len = std::strlen(name);
    if (len < 4) return false;
    return to_lower_ascii(name[len - 4]) == '.' &&
           to_lower_ascii(name[len - 3]) == 'p' &&
           to_lower_ascii(name[len - 2]) == 'c' &&
           to_lower_ascii(name[len - 1]) == 'x';
}

inline int split_csv_tokens(const char *csv, char (*out)[48], int max_out)
{
    if (!csv || !out || max_out <= 0) return 0;
    int count = 0;
    const char *p = csv;
    while (*p && count < max_out) {
        while (*p && (is_space_ascii(*p) || *p == ',')) ++p;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != ',') ++p;
        const char *end = p;
        while (end > start && is_space_ascii(*(end - 1))) --end;
        size_t len = static_cast<size_t>(end - start);
        if (len > 0) {
            if (len >= 48) len = 47;
            std::memcpy(out[count], start, len);
            out[count][len] = '\0';
            ++count;
        }
    }
    return count;
}

// Formats an Ares File.LoadScreen pattern: if the first %s / %S placeholder is
// present it is replaced with suffix (e.g. "800" or "640"); otherwise pattern
// is copied verbatim.
inline void format_loadscreen(const char *pattern, const char *suffix, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!pattern || !*pattern) return;
    const char *suf = (suffix && *suffix) ? suffix : "800";
    size_t pos = 0;
    bool replaced = false;
    for (size_t i = 0; pattern[i] != '\0' && pos + 1 < cap; ++i) {
        if (!replaced && pattern[i] == '%' &&
            (pattern[i + 1] == 's' || pattern[i + 1] == 'S')) {
            for (size_t j = 0; suf[j] != '\0' && pos + 1 < cap; ++j) {
                out[pos++] = suf[j];
            }
            ++i;
            replaced = true;
        } else {
            out[pos++] = pattern[i];
        }
    }
    out[pos] = '\0';
}

struct DropdownEntry {
    int house;
    int list_index;
};

inline int compare_dropdown_entry(const void *pa, const void *pb)
{
    const DropdownEntry *a = static_cast<const DropdownEntry *>(pa);
    const DropdownEntry *b = static_cast<const DropdownEntry *>(pb);
    if (a->list_index != b->list_index) {
        return (a->list_index < b->list_index) ? -1 : 1;
    }
    if (a->house != b->house) {
        return (a->house < b->house) ? -1 : 1;
    }
    return 0;
}

struct StockDefaults {
    const char *flag;
    const char *status_key;
    const char *load_screen;
    const char *load_screen_pal;
};

inline StockDefaults stock_defaults(int country)
{
    static const StockDefaults kStock[10] = {
        {"usai.pcx", "STT:PlayerSideAmerica",     "ls%susa.shp",  "mplsu.pal"},
        {"japi.pcx", "STT:PlayerSideKorea",       "ls%skorea.shp","mplsk.pal"},
        {"frai.pcx", "STT:PlayerSideFrance",      "ls%sfran.shp", "mplsf.pal"},
        {"geri.pcx", "STT:PlayerSideGermany",     "ls%sgerm.shp", "mplsg.pal"},
        {"gbri.pcx", "STT:PlayerSideBritain",     "ls%sbrit.shp", "mplsuk.pal"},
        {"lbyi.pcx", "STT:PlayerSideLibya",       "ls%sliby.shp", "mplsl.pal"},
        {"irqi.pcx", "STT:PlayerSideIraq",        "ls%siraq.shp", "mplsi.pal"},
        {"cubi.pcx", "STT:PlayerSideCuba",        "ls%scuba.shp", "mplsc.pal"},
        {"rusi.pcx", "STT:PlayerSideRussia",      "ls%sruss.shp", "mplsr.pal"},
        {"yrii.pcx", "STT:PlayerSideYuriCountry", "ls%syuri.shp", "mplsy.pal"},
    };
    if (country >= 0 && country < 10) {
        return kStock[country];
    }
    StockDefaults unknown = {"rani.pcx", "GUI:Unknown", "ls%sobs.shp", "mplsobs.pal"};
    return unknown;
}

}  // namespace yr_mod_country
