// SPDX-License-Identifier: GPL-3.0-or-later
// Pure header-only helpers for generic mod multi-bag + loose/MIX .wav audio.
// No engine headers and no STL headers so both host tests and yr/glue/ can use it.
#pragma once

#include <stddef.h>
#include <stdio.h>

namespace yr_mod_audio {

static const int kMaxExtraBags = 32;
static const int kExtraBagStride = 0x10000;
static const int kExtraBagBase = 0x100000;
static const int kExtraBagEnd = kExtraBagBase + kMaxExtraBags * kExtraBagStride;  // 0x300000

static const int kMaxLooseWavs = 8192;
static const int kLooseWavBase = 0x300000;
static const int kLooseWavEnd = 0x400000;

inline char to_lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline bool is_extra_bag_index(int index)
{
    return index >= kExtraBagBase && index < kExtraBagEnd;
}

inline int encode_extra_bag_index(int bag_slot, int entry_index)
{
    if (bag_slot < 0 || bag_slot >= kMaxExtraBags ||
        entry_index < 0 || entry_index >= kExtraBagStride) {
        return -1;
    }
    return kExtraBagBase + (bag_slot << 16) + entry_index;
}

inline int decode_extra_bag_slot(int index)
{
    if (!is_extra_bag_index(index)) return -1;
    return (index - kExtraBagBase) >> 16;
}

inline int decode_extra_bag_entry(int index)
{
    if (!is_extra_bag_index(index)) return -1;
    return (index - kExtraBagBase) & 0xFFFF;
}

inline bool is_loose_wav_index(int index)
{
    return index >= kLooseWavBase && index < kLooseWavEnd;
}

inline int encode_loose_wav_index(int slot)
{
    if (slot < 0 || slot >= kMaxLooseWavs) return -1;
    return kLooseWavBase + slot;
}

inline int decode_loose_wav_slot(int index)
{
    if (!is_loose_wav_index(index)) return -1;
    int slot = index - kLooseWavBase;
    return (slot >= 0 && slot < kMaxLooseWavs) ? slot : -1;
}

inline bool ends_with_icase(const char *s, size_t len, const char *suffix)
{
    size_t slen = 0;
    while (suffix[slen] != '\0') ++slen;
    if (len < slen) return false;
    for (size_t i = 0; i < slen; ++i) {
        if (to_lower_ascii(s[len - slen + i]) != to_lower_ascii(suffix[i])) return false;
    }
    return true;
}

inline bool format_wav_filename(const char *sample, char *out, size_t cap)
{
    if (!out || cap == 0) return false;
    out[0] = '\0';
    if (!sample) return false;
    while (*sample == '$' || *sample == '#') ++sample;
    if (*sample == '\0') return false;

    size_t len = 0;
    while (sample[len] != '\0' && len + 1 < cap) {
        out[len] = sample[len];
        ++len;
    }
    if (sample[len] != '\0') {
        out[0] = '\0';
        return false;
    }
    if (!ends_with_icase(out, len, ".wav")) {
        if (len + 4 >= cap) {
            out[0] = '\0';
            return false;
        }
        out[len++] = '.';
        out[len++] = 'w';
        out[len++] = 'a';
        out[len++] = 'v';
    }
    out[len] = '\0';
    return true;
}

inline const char *path_basename(const char *filename)
{
    if (!filename) return "";
    const char *base = filename;
    for (const char *p = filename; *p != '\0'; ++p) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    return base;
}

inline bool equals_icase(const char *a, const char *b)
{
    if (!a || !b) return false;
    while (*a != '\0' && *b != '\0') {
        if (to_lower_ascii(*a) != to_lower_ascii(*b)) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

inline bool starts_with_icase(const char *s, const char *prefix)
{
    if (!s || !prefix) return false;
    while (*prefix != '\0') {
        if (to_lower_ascii(*s) != to_lower_ascii(*prefix)) return false;
        ++s;
        ++prefix;
    }
    return true;
}

inline bool is_mod_expansion_mix_name(const char *filename)
{
    const char *base = path_basename(filename);
    if (!*base) return false;
    return starts_with_icase(base, "expand") || equals_icase(base, "ares.mix");
}

inline bool format_numbered_bag_names(const char *prefix, int num,
                                      char *idx_out, size_t idx_cap,
                                      char *bag_out, size_t bag_cap)
{
    if (!prefix || !*prefix || !idx_out || idx_cap == 0 || !bag_out || bag_cap == 0) {
        return false;
    }
    int n1 = 0;
    int n2 = 0;
    if (num < 0) {
        n1 = snprintf(idx_out, idx_cap, "%s.IDX", prefix);
        n2 = snprintf(bag_out, bag_cap, "%s.BAG", prefix);
    } else if (num <= 99) {
        n1 = snprintf(idx_out, idx_cap, "%s%02d.IDX", prefix, num);
        n2 = snprintf(bag_out, bag_cap, "%s%02d.BAG", prefix, num);
    } else {
        idx_out[0] = '\0';
        bag_out[0] = '\0';
        return false;
    }
    if (n1 <= 0 || static_cast<size_t>(n1) >= idx_cap ||
        n2 <= 0 || static_cast<size_t>(n2) >= bag_cap) {
        idx_out[0] = '\0';
        bag_out[0] = '\0';
        return false;
    }
    return true;
}

}  // namespace yr_mod_audio
