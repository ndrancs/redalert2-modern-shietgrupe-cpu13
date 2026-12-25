// SPDX-License-Identifier: GPL-3.0-or-later
// Pure, host-testable helpers for generic Ares extended WeaponCount (>18),
// TurretWeapon bounds safety, and Gattling WeaponStages bounds safety.
#pragma once

namespace yr_mod_weapons {

static const int kInlineWeapons = 18;
static const int kMaxExtendedWeapons = 512;
static const int kMaxGattlingStages = 6;

inline int clamp_weapon_count(int count)
{
    if (count < 0) return 0;
    if (count > kMaxExtendedWeapons) return kMaxExtendedWeapons;
    return count;
}

inline int clamp_turret_count(int count)
{
    if (count < 0) return 0;
    if (count > kMaxExtendedWeapons) return kMaxExtendedWeapons;
    return count;
}

inline int clamp_weapon_stages(int stages)
{
    if (stages < 0) return 0;
    if (stages > kMaxGattlingStages) return kMaxGattlingStages;
    return stages;
}

inline bool is_inline_slot(int index)
{
    return index >= 0 && index < kInlineWeapons;
}

inline bool is_overflow_slot(int index)
{
    return index >= kInlineWeapons && index < kMaxExtendedWeapons;
}

inline int overflow_offset(int index)
{
    return index - kInlineWeapons;
}

inline int next_overflow_capacity(int current_cap, int needed)
{
    if (needed <= current_cap) return current_cap;
    int cap = current_cap > 0 ? current_cap : 16;
    while (cap < needed) cap *= 2;
    int max_overflow = kMaxExtendedWeapons - kInlineWeapons;
    if (cap > max_overflow) cap = max_overflow;
    return cap;
}

inline int effective_weapon_limit(int weapon_count)
{
    int clamped = clamp_weapon_count(weapon_count);
    return clamped > kInlineWeapons ? clamped : kInlineWeapons;
}

}  // namespace yr_mod_weapons
