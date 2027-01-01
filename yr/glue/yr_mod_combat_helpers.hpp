// SPDX-License-Identifier: GPL-3.0-or-later
// Pure, host-testable helpers for generic Ares combat and rules extensions:
// - EMP duration/cap arithmetic and building proneness (ares-emp.md)
// - KeepAlive= house survival defaults (ares-house-survival.md)
// - Amphibious Convert.Water= / Convert.Land= strength scaling
// - Per-type promotion sound parsing (ares-promotion-sounds.md)
#pragma once

#include <climits>
#include <cstdint>
#include <cstring>

namespace yr_mod_combat {

// Ares MultiEngineer: passive-house tech buildings may ignore the engineer
// capture threshold when EngineerAlwaysCaptureTech is enabled.
inline bool engineer_should_damage_tech_building(bool is_tech, bool always_capture_tech,
                                                 double health_ratio, double capture_level)
{
    return is_tech && !always_capture_tech && health_ratio > capture_level;
}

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

inline bool is_clear_token(const char *s)
{
    if (!s) return false;
    char tmp[32];
    copy_trimmed(s, tmp, sizeof(tmp));
    for (size_t i = 0; tmp[i]; ++i) tmp[i] = to_lower_ascii(tmp[i]);
    return std::strcmp(tmp, "none") == 0 || std::strcmp(tmp, "<none>") == 0;
}

// Parses an optional boolean: returns 1 for true, 0 for false, -1 if unset/invalid.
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

// Ares EMP duration/cap computation (VERA20K-ANDROID/docs/en/ares-emp.md):
// - current_lock: live EMPLockRemaining (>= 0)
// - duration: warhead EMP.Duration (positive applies EMP, negative heals/reduces)
// - cap: warhead EMP.Cap (-1 = uncapped, 0 = special clamp, >0 = max/target lock)
// - modifier: target EMP.Modifier (scales positive durations only; default 1.0)
inline int emp_compute_new_lock(int current_lock, int duration, int cap, double modifier)
{
    if (current_lock < 0) current_lock = 0;
    if (duration == 0) return current_lock;

    int delta = duration;
    if (duration > 0) {
        if (modifier < 0.0) modifier = 0.0;
        double scaled = static_cast<double>(duration) * modifier;
        if (scaled >= static_cast<double>(INT_MAX)) delta = INT_MAX;
        else if (scaled <= 0.0) delta = 0;
        else delta = static_cast<int>(scaled);
    }

    int64_t next = 0;
    if (cap > 0) {
        if (delta > 0) {
            if (current_lock >= cap) {
                next = current_lock;
            } else {
                next = static_cast<int64_t>(current_lock) + delta;
                if (next > cap) next = cap;
            }
        } else {
            next = static_cast<int64_t>(current_lock) + delta;
            if (next < 0) next = 0;
        }
    } else if (cap == 0) {
        if (delta > 0) {
            next = static_cast<int64_t>(current_lock) + delta;
        } else {
            next = 0;
        }
    } else {
        // cap < 0: uncapped cumulative add (overflow-safe)
        next = static_cast<int64_t>(current_lock) + delta;
        if (next < 0) next = 0;
    }

    if (next > INT_MAX) return INT_MAX;
    if (next < 0) return 0;
    return static_cast<int>(next);
}

// Ares EMP.Threshold death test (VERA20K-ANDROID/docs/en/ares-emp.md):
// - threshold == -1 (default): destroys airborne victim when lock > 1
// - threshold > 0: destroys victim when lock > threshold
// - threshold == 0: never destroys via threshold
inline bool emp_exceeds_threshold(int new_lock, int threshold, bool is_in_air,
                                  bool has_parachute, bool is_crashing)
{
    if (new_lock <= 0) return false;
    if (threshold == 0) return false;
    if (threshold > 0) {
        return new_lock > threshold;
    }
    // threshold < 0 (default -1): only airborne, no parachute, not crashing.
    return is_in_air && !has_parachute && !is_crashing && new_lock > 1;
}

// Ares IsTypeEMPProne for buildings (ares-emp.md):
// InvisibleInGame is never prone. Explicit ImmuneToEMP=yes/no overrides.
inline bool emp_is_building_prone(bool is_invisible, int immune_override,
                                  bool is_powered, int drain, bool is_radar,
                                  bool is_spysat, bool has_superweapon,
                                  bool has_undeploys_into, bool powers_unit,
                                  bool is_sensor_array, bool is_laser_fence_post,
                                  bool is_gap_generator)
{
    if (is_invisible) return false;
    if (immune_override == 1) return false;
    if (immune_override == 0) return true;
    if (is_powered && drain > 0) return true;
    return is_radar || is_spysat || has_superweapon || has_undeploys_into ||
           powers_unit || is_sensor_array || is_laser_fence_post || is_gap_generator;
}

// Ares KeepAlive= default (ares-house-survival.md):
// Explicit override wins; otherwise Buildings that are neither Insignificant
// nor DontScore default to true, and all other classes default to false.
inline bool keep_alive_effective(int explicit_override, bool is_building,
                                 bool is_insignificant, bool dont_score)
{
    if (explicit_override == 1) return true;
    if (explicit_override == 0) return false;
    return is_building && !is_insignificant && !dont_score;
}

// Proportional strength scaling for Convert.Water= / Convert.Land=.
inline int scale_strength_on_convert(int cur_strength, int old_max, int new_max)
{
    if (new_max <= 0) return cur_strength > 0 ? cur_strength : 1;
    if (old_max <= 0 || cur_strength <= 0) return new_max;
    if (old_max == new_max) return cur_strength > new_max ? new_max : cur_strength;
    int64_t scaled = (static_cast<int64_t>(cur_strength) * new_max) / old_max;
    if (scaled < 1) scaled = 1;
    if (scaled > new_max) scaled = new_max;
    return static_cast<int>(scaled);
}

// Strict check for amphibious conversion tile (water/beach, not on bridge).
inline bool is_water_land_type(int land_type, int land_water, int land_beach, bool on_bridge)
{
    if (on_bridge) return false;
    return land_type == land_water || land_type == land_beach;
}

// Ares SpyEffect stolen money calculation (ares-infiltration.md):
// Uses percentage of victim's credits, capped by cap_amount when > 0.
inline int compute_stolen_money(int available_credits, double percent, int cap_amount)
{
    if (available_credits <= 0) return 0;
    if (percent <= 0.0 && cap_amount <= 0) return 0;
    int stolen = available_credits;
    if (percent > 0.0) {
        if (percent > 1.0) percent = 1.0;
        stolen = static_cast<int>(static_cast<double>(available_credits) * percent);
    }
    if (cap_amount > 0 && stolen > cap_amount) {
        stolen = cap_amount;
    }
    if (stolen < 0) stolen = 0;
    if (stolen > available_credits) stolen = available_credits;
    return stolen;
}

// Ares Bounty calculation: returns explicit value if set, else raw_cost / 2.
inline int compute_bounty_value(bool enabled, int explicit_val, bool has_explicit, int raw_cost)
{
    if (!enabled) return 0;
    if (has_explicit) return explicit_val > 0 ? explicit_val : 0;
    return raw_cost > 0 ? raw_cost / 2 : 0;
}

// Ares Berserk.ROFMultiplier / [CombatDamage] BerserkROFMultiplier:
inline int apply_berserk_rof(int rof, bool is_berzerk, double mult)
{
    if (!is_berzerk || rof <= 0) return rof;
    if (mult <= 0.0) return rof;
    int scaled = static_cast<int>(static_cast<double>(rof) * mult);
    return scaled < 1 ? 1 : scaled;
}

// Ares BuildTime.Cost / BuildTime.Speed / BuildTimeMultiplier override:
inline int compute_build_time(int raw_cost, int build_cost_override, bool has_cost_override,
                              double speed_override, bool has_speed_override,
                              double rules_bias, double ticks_per_minute,
                              double multiplier = 1.0)
{
    double cost = static_cast<double>(has_cost_override ? build_cost_override : raw_cost);
    double bias = has_speed_override ? speed_override : rules_bias;
    if (cost < 0.0) cost = 0.0;
    if (bias < 0.0) bias = 0.0;
    if (multiplier < 0.0) multiplier = 0.0;
    int ticks = static_cast<int>(cost * bias * multiplier * (ticks_per_minute / 1000.0));
    return ticks < 0 ? 0 : ticks;
}

// Applies BuildTimeMultiplier to an existing build time tick count, clamped >= 1 when > 0.
inline int apply_build_time_multiplier(int base_ticks, double multiplier)
{
    if (base_ticks <= 0 || multiplier == 1.0) return base_ticks;
    if (multiplier <= 0.0) return 0;
    double scaled = static_cast<double>(base_ticks) * multiplier;
    if (scaled < 1.0) return 1;
    if (scaled > static_cast<double>(INT_MAX)) return INT_MAX;
    return static_cast<int>(scaled);
}

// Ares NoAmmoWeapon / NoAmmoAmount selector:
inline int select_no_ammo_weapon(int ammo, int no_ammo_amount, int no_ammo_weapon)
{
    if (no_ammo_weapon >= 0 && ammo <= no_ammo_amount) return no_ammo_weapon;
    return -1;
}

// Ares [Weapon] Ammo= cost (default 1 when unset or negative).
inline int weapon_ammo_cost(int explicit_cost)
{
    return explicit_cost >= 0 ? explicit_cost : 1;
}

// Allows firing a weapon when unit Ammo == 0 if the weapon costs 0 ammo
// or matches the unit's NoAmmoWeapon index (e.g. dual-weapon upgrades).
inline bool can_fire_at_zero_ammo(int ammo, int weapon_index, int no_ammo_weapon, int ammo_cost)
{
    if (ammo != 0) return true;
    if (ammo_cost == 0) return true;
    return no_ammo_weapon >= 0 && no_ammo_weapon == weapon_index;
}

// Ares SelfHealing helper: clamps healed HP to [strength, floor(max_strength * cap_fraction)].
inline int compute_self_heal(int strength, int max_strength, int amount, double cap_fraction)
{
    if (strength <= 0 || max_strength <= 0 || amount <= 0) return strength;
    if (cap_fraction <= 0.0) return strength;
    if (cap_fraction > 1.0) cap_fraction = 1.0;
    int cap = static_cast<int>(static_cast<double>(max_strength) * cap_fraction);
    if (cap > max_strength) cap = max_strength;
    if (strength >= cap) return strength;
    int next = strength + amount;
    return next > cap ? cap : next;
}

// Ares CloakHeight / airborne self-cloak check (ares-cloak-power.md, 10043990):
// Self-cloakers (and AttachEffect cloak grants) bypass the ground restriction.
// Generator-cloaked units must be at or below CloakHeight (default HoverHeight).
inline bool can_cloak_at_height(int height_agl, bool self_cloak,
                                bool in_cloak_cell, int cloak_height)
{
    if (self_cloak) return true;
    if (in_cloak_cell) return height_agl <= cloak_height;
    return height_agl <= 0;
}

// Ares Cloakable.Stages= helper: falls back to [General]CloakingStages and clamps >= 1.
inline int effective_cloak_stages(int type_stages, int rules_stages)
{
    int s = type_stages > 0 ? type_stages : rules_stages;
    return s >= 1 ? s : 1;
}

// Temporary AttachEffect cloak countdown: -1 means permanent, 0 means expired/absent.
inline int tick_temp_cloak(int remaining)
{
    if (remaining < 0) return -1;
    if (remaining == 0) return 0;
    return remaining - 1;
}

// Ares SelfHealing.CombatDelay check: returns true if unit may heal on this frame.
inline bool self_heal_delay_elapsed(int current_frame, int last_damaged_frame, int combat_delay)
{
    if (combat_delay <= 0 || last_damaged_frame < 0) return true;
    return (static_cast<int64_t>(current_frame) - static_cast<int64_t>(last_damaged_frame)) >= combat_delay;
}

// Ares SelfHealing max cap selection based on veterancy level (0=rookie, 1=vet, 2=elite).
inline double self_heal_max_for_vet(int vet_level, double base_max, double vet_max, double elite_max)
{
    if (vet_level >= 2 && elite_max >= 0.0) return elite_max;
    if (vet_level >= 1 && vet_max >= 0.0) return vet_max;
    return base_max;
}

// Ares IronCurtain.Modifier= scaling (clamped non-negative, 0 disables IC).
inline int scale_iron_curtain_duration(int base_dur, double modifier)
{
    if (base_dur <= 0 || modifier <= 0.0) return 0;
    double scaled = static_cast<double>(base_dur) * modifier;
    if (scaled < 1.0) return 0;
    if (scaled > static_cast<double>(INT_MAX)) return INT_MAX;
    return static_cast<int>(scaled);
}

// Pure-C RGB triple parser ("R,G,B" with optional whitespace), clamped to 0..255.
inline bool parse_rgb_triple(const char *s, int *r, int *g, int *b)
{
    if (!s || !r || !g || !b) return false;
    int vals[3] = {0, 0, 0};
    const char *p = s;
    for (int i = 0; i < 3; ++i) {
        while (*p && (is_space_ascii(*p) || (i > 0 && *p == ','))) ++p;
        if (*p < '0' || *p > '9') return false;
        int v = 0;
        while (*p >= '0' && *p <= '9') {
            v = v * 10 + (*p - '0');
            if (v > 255) v = 255;
            ++p;
        }
        vals[i] = v;
    }
    *r = vals[0];
    *g = vals[1];
    *b = vals[2];
    return true;
}

// Splits a comma-separated list of tokens (e.g. DestroyAnim=A,B,C) into trimmed
// non-empty entries, stopping at max_items. Returns number of entries parsed.
inline int split_csv_tokens(const char *src, char out[][64], int max_items)
{
    if (!src || !out || max_items <= 0) return 0;
    int count = 0;
    const char *p = src;
    while (*p && count < max_items) {
        while (*p && (is_space_ascii(*p) || *p == ',')) ++p;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != ',') ++p;
        const char *end = p;
        while (end > start && is_space_ascii(*(end - 1))) --end;
        size_t len = static_cast<size_t>(end - start);
        if (len > 0) {
            if (len >= 64) len = 63;
            for (size_t i = 0; i < len; ++i) out[count][i] = start[i];
            out[count][len] = '\0';
            if (!is_clear_token(out[count])) ++count;
        }
    }
    return count;
}

}  // namespace yr_mod_combat
