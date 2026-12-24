// SPDX-License-Identifier: GPL-3.0-or-later
// Pure, host-testable helpers for generic Ares extra-side defaults and
// country AI.PowerPlants= lists.
// Clean-room implementation from VERA20K-ANDROID/docs/en/ares-side-defaults.md
// and ares-country-powerplants.md.
#pragma once

#include <cstddef>
#include <cstring>

namespace yr_mod_sides {

inline char to_lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline bool is_space_ascii(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

inline void copy_trimmed_lower(const char *src, char *dst, size_t cap)
{
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    if (!src) return;
    const char *begin = src;
    const char *end = src + std::strlen(src);
    while (begin < end && is_space_ascii(*begin)) ++begin;
    while (end > begin && is_space_ascii(*(end - 1))) --end;
    size_t len = static_cast<size_t>(end - begin);
    if (len >= cap) len = cap - 1;
    for (size_t i = 0; i < len; ++i) {
        dst[i] = to_lower_ascii(begin[i]);
    }
    dst[len] = '\0';
}

inline bool is_clear_token(const char *s)
{
    char tmp[64];
    copy_trimmed_lower(s, tmp, sizeof(tmp));
    return std::strcmp(tmp, "none") == 0 || std::strcmp(tmp, "<none>") == 0;
}

inline bool is_default_token(const char *s)
{
    char tmp[64];
    copy_trimmed_lower(s, tmp, sizeof(tmp));
    return std::strcmp(tmp, "<default>") == 0;
}

template <size_t TokenCap>
inline int split_csv(const char *csv, char out[][TokenCap], int max_tokens)
{
    if (!csv || !out || max_tokens <= 0) return 0;
    int count = 0;
    const char *p = csv;
    while (*p != '\0' && count < max_tokens) {
        const char *comma = std::strchr(p, ',');
        const char *end = comma ? comma : (p + std::strlen(p));
        const char *b = p;
        const char *e = end;
        while (b < e && is_space_ascii(*b)) ++b;
        while (e > b && is_space_ascii(*(e - 1))) --e;
        size_t len = static_cast<size_t>(e - b);
        if (len > 0) {
            if (len >= TokenCap) len = TokenCap - 1;
            std::memcpy(out[count], b, len);
            out[count][len] = '\0';
            ++count;
        }
        if (!comma) break;
        p = comma + 1;
    }
    return count;
}

inline int parse_defense_counts(const char *csv, int out[3])
{
    if (!out) return 0;
    char tokens[4][24];
    int n = split_csv(csv, tokens, 3);
    for (int i = 0; i < n; ++i) {
        int val = 0;
        bool neg = false;
        const char *p = tokens[i];
        if (*p == '-') { neg = true; ++p; }
        else if (*p == '+') { ++p; }
        while (*p >= '0' && *p <= '9') {
            val = val * 10 + (*p - '0');
            ++p;
        }
        out[i] = neg ? -val : val;
    }
    return n;
}

inline int parse_int_csv(const char *csv, int *out, int max_count)
{
    if (!csv || !out || max_count <= 0) return 0;
    char tokens[32][24];
    int cap = max_count < 32 ? max_count : 32;
    int n = split_csv(csv, tokens, cap);
    for (int i = 0; i < n; ++i) {
        int val = 0;
        bool neg = false;
        const char *p = tokens[i];
        if (*p == '-') { neg = true; ++p; }
        else if (*p == '+') { ++p; }
        while (*p >= '0' && *p <= '9') {
            val = val * 10 + (*p - '0');
            ++p;
        }
        out[i] = neg ? -val : val;
    }
    return n;
}

// ASCII case-insensitive equality for EVA tags and INI names.
inline bool equals_icase(const char *a, const char *b)
{
    if (!a || !b) return false;
    while (*a && *b) {
        if (to_lower_ascii(*a) != to_lower_ascii(*b)) return false;
        ++a;
        ++b;
    }
    return *a == *b;
}

// Built-in EVAMD tag mapping matching VoxClass::GetFilename's slot convention:
// Allied -> 0 (Files[2]), Russian -> 1 (Files[1]), Yuri -> 2 (Files[0]).
// Returns -1 for custom tags registered via [EVATypes].
inline int builtin_eva_tag_index(const char *tag)
{
    if (!tag || !*tag) return -1;
    char tmp[32];
    copy_trimmed_lower(tag, tmp, sizeof(tmp));
    if (std::strcmp(tmp, "allied") == 0) return 0;
    if (std::strcmp(tmp, "russian") == 0) return 1;
    if (std::strcmp(tmp, "yuri") == 0) return 2;
    return -1;
}

// Copies an EVA WAV base filename (max 8 bytes + NUL, matching VoxClass::Files).
inline void copy_eva_filename(const char *src, char out[9])
{
    if (!out) return;
    out[0] = '\0';
    if (!src) return;
    size_t i = 0;
    while (src[i] && i < 8) {
        out[i] = src[i];
        ++i;
    }
    out[i] = '\0';
}

}  // namespace yr_mod_sides
