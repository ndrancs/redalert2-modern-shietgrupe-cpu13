// SPDX-License-Identifier: GPL-3.0-or-later
// Pure, host-testable helpers for generic Ares PCX sidebar icons:
// CameoPCX=, AltCameoPCX=, and SuperWeaponType SidebarPCX=.
// Clean-room implementation from VERA20K-ANDROID/docs/en/ares-pcx-cameos.md.
#pragma once

#include <cstddef>
#include <cstring>

namespace yr_mod_cameo {

inline char to_lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline bool is_space_ascii(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// Per Ares spec: a present name is trimmed, lowercased ASCII, and truncated
// to 31 bytes. `none` / `<none>` are treated as literal attempted filenames.
inline void normalize_pcx_name(const char *raw, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!raw) return;
    const char *begin = raw;
    const char *end = raw + std::strlen(raw);
    while (begin < end && is_space_ascii(*begin)) ++begin;
    while (end > begin && is_space_ascii(*(end - 1))) --end;
    size_t len = static_cast<size_t>(end - begin);
    size_t max_len = cap - 1;
    if (max_len > 31) max_len = 31;
    if (len > max_len) len = max_len;
    for (size_t i = 0; i < len; ++i) {
        out[i] = to_lower_ascii(begin[i]);
    }
    out[len] = '\0';
}

inline const char *pick_cameo_pcx(const char *normal_pcx, const char *alt_pcx, bool is_elite)
{
    if (is_elite && alt_pcx && *alt_pcx) return alt_pcx;
    if (normal_pcx && *normal_pcx) return normal_pcx;
    return nullptr;
}

inline void clamp_cameo_extent(int src_w, int src_h, int *out_w, int *out_h)
{
    int w = src_w < 0 ? 0 : (src_w > 60 ? 60 : src_w);
    int h = src_h < 0 ? 0 : (src_h > 48 ? 48 : src_h);
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}

}  // namespace yr_mod_cameo
