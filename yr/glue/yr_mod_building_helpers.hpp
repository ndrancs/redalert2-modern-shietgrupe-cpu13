// SPDX-License-Identifier: GPL-3.0-or-later
// Pure, host-testable helpers for generic Ares building & anim extensions:
// - Foundation=Custom parsing (Foundation.X/Y, Foundation.N, FoundationOutline.*)
// - Perimeter outline fallback for custom foundations
// - CustomPalette= theater token (~~~) substitution
#pragma once

#include <cstdlib>
#include <cstring>

namespace yr_mod_building {

inline char to_lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline bool is_space_ascii(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

inline void copy_trimmed(const char *src, char *dst, size_t cap)
{
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    if (!src) return;
    const char *b = src;
    const char *e = src + std::strlen(src);
    while (b < e && is_space_ascii(*b)) ++b;
    while (e > b && is_space_ascii(*(e - 1))) --e;
    size_t len = static_cast<size_t>(e - b);
    if (len >= cap) len = cap - 1;
    for (size_t i = 0; i < len; ++i) dst[i] = b[i];
    dst[len] = '\0';
}

inline bool is_custom_foundation_token(const char *s)
{
    if (!s) return false;
    char tmp[32];
    copy_trimmed(s, tmp, sizeof(tmp));
    for (size_t i = 0; tmp[i]; ++i) tmp[i] = to_lower_ascii(tmp[i]);
    return std::strcmp(tmp, "custom") == 0;
}

// Parses a "<W>x<H>" foundation token (case-insensitive 'x'), rejecting "0x0"
// and malformed strings. Clamps valid dimensions to [1..32].
inline bool parse_wxh_foundation(const char *s, int &w, int &h)
{
    if (!s) return false;
    const char *p = s;
    while (is_space_ascii(*p)) ++p;
    if (*p < '0' || *p > '9') return false;

    char *end1 = NULL;
    long vw = std::strtol(p, &end1, 10);
    if (end1 == p) return false;
    p = end1;
    while (is_space_ascii(*p)) ++p;
    if (to_lower_ascii(*p) != 'x') return false;
    ++p;
    while (is_space_ascii(*p)) ++p;
    if (*p < '0' || *p > '9') return false;

    char *end2 = NULL;
    long vh = std::strtol(p, &end2, 10);
    if (end2 == p) return false;
    p = end2;
    while (is_space_ascii(*p)) ++p;
    if (*p != '\0') return false;

    if (vw <= 0 || vh <= 0) return false;
    w = clamp_foundation_dim(static_cast<int>(vw));
    h = clamp_foundation_dim(static_cast<int>(vh));
    return true;
}

// Returns true if (w, h) matches one of the 20 non-zero rectangular stock
// foundations in CCINIClass::_foundations[] (ccini.cpp).
inline bool is_stock_foundation_dims(int w, int h)
{
    static const int kStock[][2] = {
        {1, 1}, {2, 1}, {1, 2}, {2, 2}, {2, 3}, {3, 2}, {3, 3}, {3, 5},
        {4, 2}, {1, 3}, {3, 1}, {4, 3}, {1, 4}, {1, 5}, {2, 6}, {2, 5},
        {5, 3}, {4, 4}, {3, 4}, {6, 4}
    };
    for (size_t i = 0; i < sizeof(kStock) / sizeof(kStock[0]); ++i) {
        if (kStock[i][0] == w && kStock[i][1] == h) return true;
    }
    return false;
}

inline bool is_clear_token(const char *s)
{
    if (!s) return false;
    char tmp[32];
    copy_trimmed(s, tmp, sizeof(tmp));
    for (size_t i = 0; tmp[i]; ++i) tmp[i] = to_lower_ascii(tmp[i]);
    return std::strcmp(tmp, "none") == 0 || std::strcmp(tmp, "<none>") == 0;
}

inline int parse_optional_bool(const char *s)
{
    if (!s) return -1;
    char tmp[32];
    copy_trimmed(s, tmp, sizeof(tmp));
    if (!tmp[0]) return -1;
    for (size_t i = 0; tmp[i]; ++i) tmp[i] = to_lower_ascii(tmp[i]);
    if (std::strcmp(tmp, "yes") == 0 || std::strcmp(tmp, "true") == 0 ||
        std::strcmp(tmp, "1") == 0 || std::strcmp(tmp, "on") == 0) {
        return 1;
    }
    if (std::strcmp(tmp, "no") == 0 || std::strcmp(tmp, "false") == 0 ||
        std::strcmp(tmp, "0") == 0 || std::strcmp(tmp, "off") == 0 ||
        std::strcmp(tmp, "none") == 0) {
        return 0;
    }
    return -1;
}

inline int clamp_foundation_dim(int v)
{
    if (v < 1) return 1;
    if (v > 32) return 32;
    return v;
}

// Parses "x,y" with optional whitespace around numbers and comma.
// Returns false if missing, malformed, or containing trailing garbage.
inline bool parse_cell_pair(const char *s, int &x, int &y)
{
    if (!s) return false;
    const char *p = s;
    while (is_space_ascii(*p)) ++p;
    if (!*p) return false;

    char *end1 = NULL;
    long vx = std::strtol(p, &end1, 10);
    if (end1 == p) return false;
    p = end1;
    while (is_space_ascii(*p)) ++p;
    if (*p != ',') return false;
    ++p;
    while (is_space_ascii(*p)) ++p;
    if (!*p) return false;

    char *end2 = NULL;
    long vy = std::strtol(p, &end2, 10);
    if (end2 == p) return false;
    p = end2;
    while (is_space_ascii(*p)) ++p;
    if (*p != '\0') return false;

    if (vx < -32767 || vx > 32766 || vy < -32767 || vy > 32766) return false;
    x = static_cast<int>(vx);
    y = static_cast<int>(vy);
    return true;
}

inline int generate_default_rect_cells(int w, int h, int *out_x, int *out_y, int max_out)
{
    if (!out_x || !out_y || max_out <= 0) return 0;
    w = clamp_foundation_dim(w);
    h = clamp_foundation_dim(h);
    int n = 0;
    for (int y = 0; y < h && n < max_out; ++y) {
        for (int x = 0; x < w && n < max_out; ++x) {
            out_x[n] = x;
            out_y[n] = y;
            ++n;
        }
    }
    return n;
}

inline bool contains_cell(int const *xs, int const *ys, int count, int tx, int ty)
{
    for (int i = 0; i < count; ++i) {
        if (xs[i] == tx && ys[i] == ty) return true;
    }
    return false;
}

// Computes the unique 8-neighbor perimeter cells surrounding (occ_x, occ_y)
// that are not themselves in the occupied set.
inline int generate_perimeter_outline(int const *occ_x, int const *occ_y, int occ_count,
                                      int *out_x, int *out_y, int max_out)
{
    if (!occ_x || !occ_y || !out_x || !out_y || occ_count <= 0 || max_out <= 0) return 0;
    int n = 0;
    for (int i = 0; i < occ_count; ++i) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dy == 0) continue;
                int nx = occ_x[i] + dx;
                int ny = occ_y[i] + dy;
                if (contains_cell(occ_x, occ_y, occ_count, nx, ny)) continue;
                if (contains_cell(out_x, out_y, n, nx, ny)) continue;
                if (n >= max_out) return n;
                out_x[n] = nx;
                out_y[n] = ny;
                ++n;
            }
        }
    }
    return n;
}

// Replaces the first "~~~" substring in raw with theater_ext (e.g. "TEM", "SNO", "URB").
// Copies trimmed input unchanged if no "~~~" is present. Returns false if output is empty.
inline bool substitute_theater_token(const char *raw, const char *theater_ext, char *out, int out_cap)
{
    if (!out || out_cap <= 0) return false;
    out[0] = '\0';
    if (!raw) return false;

    char trimmed[128];
    copy_trimmed(raw, trimmed, sizeof(trimmed));
    if (!trimmed[0] || is_clear_token(trimmed)) return false;

    const char *tok = std::strstr(trimmed, "~~~");
    if (!tok) {
        size_t len = std::strlen(trimmed);
        if (len >= static_cast<size_t>(out_cap)) len = static_cast<size_t>(out_cap - 1);
        for (size_t i = 0; i < len; ++i) out[i] = trimmed[i];
        out[len] = '\0';
        return len > 0;
    }

    const char *ext = (theater_ext && theater_ext[0]) ? theater_ext : "TEM";
    int pos = 0;
    for (const char *p = trimmed; p < tok && pos < out_cap - 1; ++p) {
        out[pos++] = *p;
    }
    for (const char *p = ext; *p && pos < out_cap - 1; ++p) {
        out[pos++] = *p;
    }
    for (const char *p = tok + 3; *p && pos < out_cap - 1; ++p) {
        out[pos++] = *p;
    }
    out[pos] = '\0';
    return pos > 0;
}

}  // namespace yr_mod_building
