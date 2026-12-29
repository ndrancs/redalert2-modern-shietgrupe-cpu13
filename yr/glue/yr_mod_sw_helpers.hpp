// SPDX-License-Identifier: GPL-3.0-or-later
// Pure, host-testable helpers for generic Ares superweapon extensions:
// - Money.Amount affordability & settlement (overflow-safe for INT_MIN)
// - Optional bool parsing
// - Custom SW Type= recognition (GenericWarhead, UnitDelivery, Battery, Protect, SonarPulse)
#pragma once

#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace yr_mod_sw {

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
    const char *b = src;
    const char *e = src + std::strlen(src);
    while (b < e && is_space_ascii(*b)) ++b;
    while (e > b && is_space_ascii(*(e - 1))) --e;
    size_t len = static_cast<size_t>(e - b);
    if (len >= cap) len = cap - 1;
    for (size_t i = 0; i < len; ++i) dst[i] = to_lower_ascii(b[i]);
    dst[len] = '\0';
}

inline bool is_clear_token(const char *s)
{
    char tmp[32];
    copy_trimmed_lower(s, tmp, sizeof(tmp));
    return std::strcmp(tmp, "none") == 0 || std::strcmp(tmp, "<none>") == 0;
}

inline int parse_optional_bool(const char *s)
{
    if (!s) return -1;
    char tmp[32];
    copy_trimmed_lower(s, tmp, sizeof(tmp));
    if (!tmp[0]) return -1;
    if (std::strcmp(tmp, "yes") == 0 || std::strcmp(tmp, "true") == 0 ||
        std::strcmp(tmp, "1") == 0 || std::strcmp(tmp, "on") == 0) {
        return 1;
    }
    if (std::strcmp(tmp, "no") == 0 || std::strcmp(tmp, "false") == 0 ||
        std::strcmp(tmp, "0") == 0 || std::strcmp(tmp, "off") == 0) {
        return 0;
    }
    return -1;
}

enum CustomSWKind {
    SW_KIND_NONE = 0,
    SW_KIND_GENERIC_WARHEAD = 1,
    SW_KIND_UNIT_DELIVERY = 2,
    SW_KIND_BATTERY = 3,
    SW_KIND_PROTECT = 4,
    SW_KIND_SONAR_PULSE = 5,
    SW_KIND_HUNTER_SEEKER = 6,
    SW_KIND_DROP_POD = 7,
    SW_KIND_EMPULSE = 8,
};

inline CustomSWKind parse_custom_sw_kind(const char *type_name)
{
    if (!type_name || !*type_name) return SW_KIND_NONE;
    char tmp[48];
    copy_trimmed_lower(type_name, tmp, sizeof(tmp));
    if (std::strcmp(tmp, "genericwarhead") == 0) return SW_KIND_GENERIC_WARHEAD;
    if (std::strcmp(tmp, "unitdelivery") == 0) return SW_KIND_UNIT_DELIVERY;
    if (std::strcmp(tmp, "battery") == 0) return SW_KIND_BATTERY;
    if (std::strcmp(tmp, "protect") == 0) return SW_KIND_PROTECT;
    if (std::strcmp(tmp, "sonarpulse") == 0) return SW_KIND_SONAR_PULSE;
    if (std::strcmp(tmp, "hunterseeker") == 0) return SW_KIND_HUNTER_SEEKER;
    if (std::strcmp(tmp, "droppod") == 0) return SW_KIND_DROP_POD;
    if (std::strcmp(tmp, "empulse") == 0) return SW_KIND_EMPULSE;
    return SW_KIND_NONE;
}

inline bool parse_ai_targeting_self(const char *s)
{
    if (!s || !*s) return false;
    char tmp[48];
    copy_trimmed_lower(s, tmp, sizeof(tmp));
    return std::strcmp(tmp, "self") == 0 || std::strcmp(tmp, "notarget") == 0;
}

inline bool should_fire_immediately(bool use_ai_targeting, bool requires_target,
                                    bool ai_target_self, int custom_kind)
{
    return use_ai_targeting || !requires_target || ai_target_self ||
           custom_kind == SW_KIND_BATTERY;
}

// Parses Ares Text.Ready=, Text.Preparing=, Text.Charging=, Text.Hold=.
// If value starts with "NOSTR:" (case-insensitive), is_nostr=true and out_key
// receives the literal suffix; an empty suffix (e.g. "NOSTR:") sets is_empty=true
// so the caller suppresses the label completely (returns NULL).
inline void parse_text_override(const char *raw, char *out_key, size_t cap,
                                bool *is_nostr, bool *is_empty)
{
    if (out_key && cap > 0) out_key[0] = '\0';
    if (is_nostr) *is_nostr = false;
    if (is_empty) *is_empty = true;
    if (!raw) return;
    const char *b = raw;
    const char *e = raw + std::strlen(raw);
    while (b < e && is_space_ascii(*b)) ++b;
    while (e > b && is_space_ascii(*(e - 1))) --e;
    size_t len = static_cast<size_t>(e - b);
    if (len == 0) return;

    bool nostr = false;
    if (len >= 6 &&
        to_lower_ascii(b[0]) == 'n' && to_lower_ascii(b[1]) == 'o' &&
        to_lower_ascii(b[2]) == 's' && to_lower_ascii(b[3]) == 't' &&
        to_lower_ascii(b[4]) == 'r' && b[5] == ':') {
        nostr = true;
        b += 6;
        len -= 6;
    }
    if (is_nostr) *is_nostr = nostr;
    if (is_empty) *is_empty = (len == 0);
    if (out_key && cap > 0 && len > 0) {
        if (len >= cap) len = cap - 1;
        std::memcpy(out_key, b, len);
        out_key[len] = '\0';
    }
}

// Parses Phobos LimboDelivery.RollChances= ("100%,50%" or "0.5,1.0") into integer [0..100].
inline int parse_roll_chances(const char *src, int *out_pct, int max_count)
{
    if (!src || !*src || !out_pct || max_count <= 0) return 0;
    int count = 0;
    const char *p = src;
    while (*p && count < max_count) {
        while (*p == ' ' || *p == '\t' || *p == ',') ++p;
        if (!*p || *p == ';') break;
        const char *start = p;
        bool has_pct = false;
        while (*p && *p != ',' && *p != ';') {
            if (*p == '%') has_pct = true;
            ++p;
        }
        double val = 0.0;
        if (std::sscanf(start, "%lf", &val) == 1) {
            int pct = 0;
            if (has_pct) {
                pct = static_cast<int>(val + (val >= 0.0 ? 0.5 : -0.5));
            } else if (val >= 0.0 && val <= 1.0) {
                pct = static_cast<int>(val * 100.0 + 0.5);
            } else {
                pct = static_cast<int>(val + (val >= 0.0 ? 0.5 : -0.5));
            }
            if (pct < 0) pct = 0;
            if (pct > 100) pct = 100;
            out_pct[count++] = pct;
        }
        if (*p == ';') break;
    }
    return count;
}

inline bool roll_chance_succeeds(int pct, int rand_0_99)
{
    if (pct >= 100) return true;
    if (pct <= 0) return false;
    return rand_0_99 < pct;
}

// Determines whether a custom mod superweapon should use a fallback targeting action
// (e.g. ACTION_PARA_DROP) when stock Action= lookup returned ACTION_NONE.
inline bool parse_action_fallback(const char *action_str, int custom_kind,
                                  bool manual_fire, bool requires_target)
{
    if (!manual_fire || !requires_target) return false;
    if (custom_kind == SW_KIND_BATTERY) return false;
    if (action_str && *action_str && !is_clear_token(action_str)) return true;
    return custom_kind != SW_KIND_NONE;
}

inline int parse_csv_ints(const char *src, int *out, int max_count)
{
    if (!src || !*src || !out || max_count <= 0) return 0;
    int count = 0;
    const char *p = src;
    while (*p && count < max_count) {
        while (*p == ' ' || *p == '\t' || *p == ',') ++p;
        if (!*p || *p == ';') break;
        int val = 0;
        if (std::sscanf(p, "%d", &val) == 1) {
            out[count++] = val;
        }
        while (*p && *p != ',' && *p != ';') ++p;
        if (*p == ';') break;
    }
    return count;
}

// Ares/Phobos AffectedHouse bitmask: Owner=1, Allies=2, Enemies=4, Neutral=8, Team=3, All=15.
inline unsigned parse_affected_house_mask(const char *src)
{
    if (!src || !*src) return 1u;
    unsigned mask = 0u;
    const char *p = src;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == ',') ++p;
        if (!*p || *p == ';') break;
        const char *start = p;
        while (*p && *p != ',' && *p != ';') ++p;
        const char *end = p;
        while (end > start && is_space_ascii(*(end - 1))) --end;
        char tok[32];
        size_t len = static_cast<size_t>(end - start);
        if (len >= sizeof(tok)) len = sizeof(tok) - 1;
        for (size_t i = 0; i < len; ++i) tok[i] = to_lower_ascii(start[i]);
        tok[len] = '\0';
        if (std::strcmp(tok, "owner") == 0 || std::strcmp(tok, "self") == 0) mask |= 1u;
        else if (std::strcmp(tok, "allies") == 0 || std::strcmp(tok, "ally") == 0) mask |= 2u;
        else if (std::strcmp(tok, "enemies") == 0 || std::strcmp(tok, "enemy") == 0) mask |= 4u;
        else if (std::strcmp(tok, "neutral") == 0) mask |= 8u;
        else if (std::strcmp(tok, "team") == 0) mask |= 3u;
        else if (std::strcmp(tok, "notallies") == 0) mask |= 5u;
        else if (std::strcmp(tok, "notowner") == 0) mask |= 6u;
        else if (std::strcmp(tok, "all") == 0) mask |= 15u;
        if (*p == ';') break;
    }
    return mask ? mask : 0u;
}

inline int clamp_tab_index(int tab)
{
    if (tab < 0) return 0;
    if (tab > 3) return 3;
    return tab;
}

// Higher CameoPriority sorts first; returns 0 on tie.
inline int cameo_priority_compare(int a_prio, int b_prio)
{
    if (a_prio == b_prio) return 0;
    return (a_prio > b_prio) ? -1 : 1;
}

// Ares Money.Amount affordability contract (ares-superweapon-money.md):
// - amount > 0: reward, always affordable even with negative wallet.
// - amount == 0: free, requires balance >= 0.
// - amount < 0: fee, requires balance >= -amount (safe against INT_MIN overflow).
inline bool can_afford(int available_credits, int money_amount)
{
    if (money_amount > 0) return true;
    if (money_amount == 0) return available_credits >= 0;
    if (available_credits < 0) return false;
    int64_t cost = -static_cast<int64_t>(money_amount);
    return static_cast<int64_t>(available_credits) >= cost;
}

// Safe positive fee magnitude (clamped to INT_MAX for display/legacy checks;
// callers should check can_afford() first so INT_MIN is rejected safely).
inline int64_t fee_cost(int money_amount)
{
    return money_amount < 0 ? -static_cast<int64_t>(money_amount) : 0;
}

// Ares Deliver.Owner values (ares-unit-delivery.md):
// 0 = invoker, 1 = Neutral, 2 = Special, 3 = Civilian.
inline int parse_deliver_owner(const char *s)
{
    if (!s || !*s) return 0;
    char tmp[32];
    copy_trimmed_lower(s, tmp, sizeof(tmp));
    if (std::strcmp(tmp, "neutral") == 0) return 1;
    if (std::strcmp(tmp, "special") == 0) return 2;
    if (std::strcmp(tmp, "civilian") == 0) return 3;
    return 0;
}

// Parses SW.Range=rx or SW.Range=rx,ry (double values). Returns true if parsed.
inline bool sw_range_from_string(const char *s, double *rx, double *ry)
{
    if (!s || !*s) return false;
    char tmp[64];
    copy_trimmed_lower(s, tmp, sizeof(tmp));
    if (!tmp[0]) return false;
    char *comma = std::strchr(tmp, ',');
    if (comma) *comma = '\0';
    double x = 0.0;
    if (std::sscanf(tmp, "%lf", &x) != 1) return false;
    double y = x;
    if (comma) {
        double tmp_y = 0.0;
        if (std::sscanf(comma + 1, "%lf", &tmp_y) == 1) y = tmp_y;
    }
    if (rx) *rx = x;
    if (ry) *ry = y;
    return true;
}

// Ares SW building and house gates (ares-superweapon-building-gates.md):
inline bool sw_passes_gates(bool has_aux, bool any_aux_owned, bool any_neg_owned,
                            bool has_req_houses, bool house_in_req, bool house_in_forbid)
{
    if (has_aux && !any_aux_owned) return false;
    if (any_neg_owned) return false;
    if (has_req_houses && !house_in_req) return false;
    if (house_in_forbid) return false;
    return true;
}

// Extended Ares SW gate check including AllowPlayer/AllowAI, SW.Shots, and SW.Designators.
inline bool sw_passes_full_gates(bool is_human, bool allow_player, bool allow_ai,
                                 int max_shots, int shots_fired,
                                 bool has_aux, bool any_aux_owned, bool any_neg_owned,
                                 bool has_req_houses, bool house_in_req, bool house_in_forbid,
                                 bool has_designators, bool any_designator_owned)
{
    if (is_human && !allow_player) return false;
    if (!is_human && !allow_ai) return false;
    if (max_shots > 0 && shots_fired >= max_shots) return false;
    if (!sw_passes_gates(has_aux, any_aux_owned, any_neg_owned,
                         has_req_houses, house_in_req, house_in_forbid)) {
        return false;
    }
    if (has_designators && !any_designator_owned) return false;
    return true;
}

// SW.Deferment wait check (frames since ReadyFrame; <= 0 means immediate).
inline bool sw_deferment_elapsed(int current_frame, int ready_frame, int deferment)
{
    if (deferment <= 0) return true;
    int64_t elapsed = static_cast<int64_t>(current_frame) - static_cast<int64_t>(ready_frame);
    return elapsed >= static_cast<int64_t>(deferment);
}

// Elliptical cell-distance test for SW.Range (rx, ry in cells).
inline bool sw_in_range(int dx, int dy, double rx, double ry)
{
    if (rx <= 0.0 && ry <= 0.0) return false;
    if (ry <= 0.0) ry = rx;
    if (rx <= 0.0) rx = ry;
    double nx = static_cast<double>(dx) / rx;
    double ny = static_cast<double>(dy) / ry;
    return (nx * nx + ny * ny) <= 1.0001;
}

}  // namespace yr_mod_sw
