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
    return SW_KIND_NONE;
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
