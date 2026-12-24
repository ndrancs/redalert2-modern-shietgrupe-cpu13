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

}  // namespace yr_mod_sides
