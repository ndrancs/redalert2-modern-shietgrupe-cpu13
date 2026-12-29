// SPDX-License-Identifier: GPL-3.0-or-later
// Pure, host-testable helpers for generic Ares [GenericPrerequisites] and
// [General] Prerequisite<Group> / Prerequisite<Group>Alternate key formatting
// and comma-list tokenizing.
// Clean-room implementation from public docs / VERA20K-ANDROID specs.
#pragma once

#include <cstddef>
#include <cstdio>
#include <cstring>

namespace yr_mod_prereq {

inline char to_lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline char to_upper_ascii(char c)
{
    return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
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

// Ares canonicalizes group suffix with an uppercase ASCII initial and
// lowercase remainder: e.g. "custom" -> "Custom", "PROC" -> "Proc".
inline void format_group_suffix(const char *group_name, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!group_name || !*group_name) return;
    size_t pos = 0;
    for (size_t i = 0; group_name[i] != '\0' && pos + 1 < cap; ++i) {
        out[pos++] = (i == 0) ? to_upper_ascii(group_name[i]) : to_lower_ascii(group_name[i]);
    }
    out[pos] = '\0';
}

inline void format_general_key(const char *group_name, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    char suffix[64];
    format_group_suffix(group_name, suffix, sizeof(suffix));
    std::snprintf(out, cap, "Prerequisite%s", suffix);
}

inline void format_general_alt_key(const char *group_name, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    char suffix[64];
    format_group_suffix(group_name, suffix, sizeof(suffix));
    std::snprintf(out, cap, "Prerequisite%sAlternate", suffix);
}

// Extracts <Group> from a [General] key like "PrerequisiteRhitnkupg" or
// "PrerequisiteGatupgAlternate". Returns false for non-matching keys, keys
// containing '.' (per-type Ares tags), or empty suffixes.
inline bool extract_general_prereq_group(const char *key, char *out, size_t cap)
{
    if (!key || !out || cap == 0) return false;
    out[0] = '\0';
    if (std::strchr(key, '.') != NULL) return false;
    static const char kPrefix[] = "prerequisite";
    static const size_t kPrefixLen = 12;
    for (size_t i = 0; i < kPrefixLen; ++i) {
        if (key[i] == '\0' || to_lower_ascii(key[i]) != kPrefix[i]) return false;
    }
    const char *rest = key + kPrefixLen;
    size_t len = std::strlen(rest);
    if (len == 0) return false;
    static const char kAlt[] = "alternate";
    static const size_t kAltLen = 9;
    if (len >= kAltLen) {
        bool is_alt = true;
        for (size_t i = 0; i < kAltLen; ++i) {
            if (to_lower_ascii(rest[len - kAltLen + i]) != kAlt[i]) {
                is_alt = false;
                break;
            }
        }
        if (is_alt) len -= kAltLen;
    }
    if (len == 0) return false;
    if (len >= cap) len = cap - 1;
    std::memcpy(out, rest, len);
    out[len] = '\0';
    return true;
}

// Splits a comma-separated list into trimmed non-empty tokens stored in a
// fixed 2D C array (no heap or STL). Returns number of tokens written.
template <size_t TokenCap>
inline int split_comma_tokens(const char *csv, char out[][TokenCap], int max_tokens)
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

}  // namespace yr_mod_prereq
