// SPDX-License-Identifier: GPL-3.0-or-later
// Pure, host-testable helpers for generic mod expansion MIX discovery,
// alternate 2-letter INI suffix detection, and Ares/Phobos INI syntax
// (`+` auto-keys and `[Child]:[Base]` section inheritance).
// Clean-room implementation from public docs / 0BSD RA2AndroidPort-private.
#pragma once

#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace yr_mod_ini {

inline char to_lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline bool is_alpha_ascii(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

inline bool is_digit_ascii(char c)
{
    return c >= '0' && c <= '9';
}

inline bool is_space_ascii(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

inline void copy_trimmed(const char *begin, const char *end, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    while (begin < end && is_space_ascii(*begin)) ++begin;
    while (end > begin && is_space_ascii(*(end - 1))) --end;
    size_t len = static_cast<size_t>(end - begin);
    if (len >= cap) len = cap - 1;
    if (len > 0) std::memcpy(out, begin, len);
    out[len] = '\0';
}

// Parses `[Section]` or `[Child]:[Base]` (with optional whitespace around `:`
// and `[Base]`, stopping before any `;` comment). Returns true when a valid
// section header is parsed.
inline bool parse_section_header(const char *line,
                                 char *section_out, size_t sec_cap,
                                 char *base_out, size_t base_cap)
{
    if (section_out && sec_cap > 0) section_out[0] = '\0';
    if (base_out && base_cap > 0) base_out[0] = '\0';
    if (!line) return false;
    const char *p = line;
    while (*p && is_space_ascii(*p)) ++p;
    if (*p != '[') return false;
    const char *name_start = p + 1;
    const char *close = std::strchr(name_start, ']');
    if (!close) return false;
    copy_trimmed(name_start, close, section_out, sec_cap);
    if (section_out && sec_cap > 0 && section_out[0] == '\0') return false;

    const char *q = close + 1;
    while (*q && is_space_ascii(*q)) ++q;
    if (*q == ':' && base_out && base_cap > 0) {
        ++q;
        while (*q && is_space_ascii(*q)) ++q;
        if (*q == '[') {
            const char *base_start = q + 1;
            const char *base_close = base_start;
            while (*base_close && *base_close != ']' && *base_close != ';') ++base_close;
            if (*base_close == ']') {
                copy_trimmed(base_start, base_close, base_out, base_cap);
            }
        }
    }
    return true;
}

inline void format_auto_key(unsigned long counter, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    std::snprintf(out, cap, "var_%lu", counter);
}

// Matches `expand<xx><dd>.mix` (case-insensitive) where <xx> is two ASCII
// letters other than `md` (the stock YR expansion prefix) and <dd> is two digits.
inline bool is_numbered_expansion_mix(const char *filename, char suffix_out[3], int *num_out)
{
    if (!filename) return false;
    size_t len = std::strlen(filename);
    if (len != 14) return false;
    const char prefix[] = "expand";
    for (int i = 0; i < 6; ++i) {
        if (to_lower_ascii(filename[i]) != prefix[i]) return false;
    }
    if (!is_alpha_ascii(filename[6]) || !is_alpha_ascii(filename[7])) return false;
    char c1 = to_lower_ascii(filename[6]);
    char c2 = to_lower_ascii(filename[7]);
    if (c1 == 'm' && c2 == 'd') return false;
    if (!is_digit_ascii(filename[8]) || !is_digit_ascii(filename[9])) return false;
    if (filename[10] != '.' ||
        to_lower_ascii(filename[11]) != 'm' ||
        to_lower_ascii(filename[12]) != 'i' ||
        to_lower_ascii(filename[13]) != 'x') {
        return false;
    }
    if (suffix_out) {
        suffix_out[0] = c1;
        suffix_out[1] = c2;
        suffix_out[2] = '\0';
    }
    if (num_out) {
        *num_out = (filename[8] - '0') * 10 + (filename[9] - '0');
    }
    return true;
}

// Matches `rules<xx>.ini` (case-insensitive) where <xx> is two ASCII letters
// other than `md` (the stock YR rules filename).
inline bool is_rules_suffix_ini(const char *filename, char suffix_out[3])
{
    if (!filename) return false;
    size_t len = std::strlen(filename);
    if (len != 11) return false;
    const char prefix[] = "rules";
    for (int i = 0; i < 5; ++i) {
        if (to_lower_ascii(filename[i]) != prefix[i]) return false;
    }
    if (!is_alpha_ascii(filename[5]) || !is_alpha_ascii(filename[6])) return false;
    char c1 = to_lower_ascii(filename[5]);
    char c2 = to_lower_ascii(filename[6]);
    if (c1 == 'm' && c2 == 'd') return false;
    if (filename[7] != '.' ||
        to_lower_ascii(filename[8]) != 'i' ||
        to_lower_ascii(filename[9]) != 'n' ||
        to_lower_ascii(filename[10]) != 'i') {
        return false;
    }
    if (suffix_out) {
        suffix_out[0] = c1;
        suffix_out[1] = c2;
        suffix_out[2] = '\0';
    }
    return true;
}

}  // namespace yr_mod_ini
