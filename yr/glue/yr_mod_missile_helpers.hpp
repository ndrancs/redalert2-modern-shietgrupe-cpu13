// SPDX-License-Identifier: GPL-3.0-or-later
// Pure, host-testable helpers for generic Ares custom missiles and projectile trajectories.
#pragma once

namespace yr_mod_missile {

// BulletClass::AI passes `rot` cast to Dir256 (0..255). High-ROT missiles
// (e.g. ROT=100 or ROT=180) multiplied by rotvar exceed 255 and wrap modulo 256
// to a tiny turn rate. Clamp to [0, 255] before casting.
inline int clamp_rot_dir256(int rot)
{
    if (rot <= 0) return 0;
    if (rot > 255) return 255;
    return rot;
}

// Ares Missile.RaiseRate vertical launch state: used when RaiseRate > 0 and
// the rocket starts and ends vertical (PitchInitial/PitchFinal >= 0.99).
inline bool should_use_vertical_raise(int raise_rate, double pitch_initial, double pitch_final)
{
    return raise_rate > 0 && pitch_initial >= 0.99 && pitch_final >= 0.99;
}

// Trailer separation in frames; must be >= 1 to avoid tight spam or negative timers.
inline int clamp_trailer_separation(int sep)
{
    return sep >= 1 ? sep : 3;
}

// Ares Missile.Custom= boolean helper (parse_optional_bool result).
inline bool is_custom_missile_enabled(int parsed_bool)
{
    return parsed_bool == 1;
}

// Pick effective missile damage: explicit Missile.Damage/EliteDamage wins;
// otherwise fall back to Weapon->Attack if Missile.Weapon/EliteWeapon is set;
// otherwise keep the struct fallback.
inline int pick_missile_damage(bool is_elite,
                               bool has_damage, int damage,
                               bool has_elite_damage, int elite_damage,
                               bool has_weapon, int weapon_attack,
                               bool has_elite_weapon, int elite_weapon_attack,
                               int fallback_damage)
{
    if (is_elite) {
        if (has_elite_damage) return elite_damage;
        if (has_elite_weapon) return elite_weapon_attack;
        if (has_weapon) return weapon_attack;
        if (has_damage) return damage;
        return fallback_damage;
    }
    if (has_damage) return damage;
    if (has_weapon) return weapon_attack;
    return fallback_damage;
}

}  // namespace yr_mod_missile
