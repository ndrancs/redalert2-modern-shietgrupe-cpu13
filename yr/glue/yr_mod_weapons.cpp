// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares extended WeaponCount (>18) and TurretWeapon overflow storage.
// Keeps TechnoTypeClass layout unchanged (inline 0..17) while serving slots
// 18..511 from a dynamic side table so mods with WeaponCount > 18 (e.g.
// Mental Omega, Rise of the East) never smash the heap in TechnoTypeClass::Read_INI.
// Pure C storage (no C++ STL headers) because yr_units_objs defines WIN32
// under NDK libc++.
#include "always.h"
#include "techtype.h"
#include "yr_mod_weapons_helpers.hpp"

#include <stdlib.h>
#include <string.h>

namespace {

struct ExtendedWeaponsEntry {
    TechnoTypeClass const *type;
    int weapon_cap;
    YRWeaponDataStruct *weapons;
    YRWeaponDataStruct *elite_weapons;
    int turret_cap;
    int *turret_weapons;
};

ExtendedWeaponsEntry *g_entries = NULL;
int g_entry_count = 0;
int g_entry_cap = 0;

static const int kWpnHashSize = 1024;
static const int kWpnHashMask = kWpnHashSize - 1;
int g_wpn_hash[kWpnHashSize];  // 1-based index into g_entries, 0 = empty
bool g_wpn_hash_overflow = false;

static inline uint32_t wpn_ptr_hash(void const *p)
{
    uintptr_t v = (uintptr_t)p;
    v ^= v >> 16;
    return (uint32_t)((v >> 4) * 2654435761u);
}

void rebuild_wpn_hash()
{
    memset(g_wpn_hash, 0, sizeof(g_wpn_hash));
    g_wpn_hash_overflow = (g_entry_count > (kWpnHashSize / 2));
    if (g_wpn_hash_overflow) return;
    for (int i = 0; i < g_entry_count; ++i) {
        uint32_t idx = wpn_ptr_hash(g_entries[i].type) & kWpnHashMask;
        while (g_wpn_hash[idx] != 0) idx = (idx + 1u) & kWpnHashMask;
        g_wpn_hash[idx] = i + 1;
    }
}

// Zeroed fallback returned for out-of-range reads (Weapon == NULL).
YRWeaponDataStruct g_empty_weapon_const;
YRWeaponDataStruct g_empty_weapon_mut;

ExtendedWeaponsEntry *find_entry(TechnoTypeClass const *type)
{
    if (!type || g_entry_count == 0) return NULL;
    if (!g_wpn_hash_overflow) {
        uint32_t idx = wpn_ptr_hash(type) & kWpnHashMask;
        while (g_wpn_hash[idx] != 0) {
            int slot_i = g_wpn_hash[idx] - 1;
            if (g_entries[slot_i].type == type) return &g_entries[slot_i];
            idx = (idx + 1u) & kWpnHashMask;
        }
        return NULL;
    }
    for (int i = 0; i < g_entry_count; ++i) {
        if (g_entries[i].type == type) return &g_entries[i];
    }
    return NULL;
}

ExtendedWeaponsEntry *find_or_create_entry(TechnoTypeClass const *type)
{
    if (!type) return NULL;
    ExtendedWeaponsEntry *existing = find_entry(type);
    if (existing) return existing;

    if (g_entry_count >= g_entry_cap) {
        int new_cap = g_entry_cap > 0 ? g_entry_cap * 2 : 32;
        ExtendedWeaponsEntry *grown = static_cast<ExtendedWeaponsEntry *>(
            realloc(g_entries, static_cast<size_t>(new_cap) * sizeof(ExtendedWeaponsEntry)));
        if (!grown) return NULL;
        g_entries = grown;
        g_entry_cap = new_cap;
    }

    int slot_i = g_entry_count++;
    ExtendedWeaponsEntry *slot = &g_entries[slot_i];
    memset(slot, 0, sizeof(*slot));
    slot->type = type;
    if (g_entry_count > (kWpnHashSize / 2)) {
        g_wpn_hash_overflow = true;
    } else if (!g_wpn_hash_overflow) {
        uint32_t idx = wpn_ptr_hash(type) & kWpnHashMask;
        while (g_wpn_hash[idx] != 0) idx = (idx + 1u) & kWpnHashMask;
        g_wpn_hash[idx] = slot_i + 1;
    }
    return slot;
}

bool ensure_weapon_capacity(ExtendedWeaponsEntry *entry, int needed)
{
    if (!entry || needed <= 0) return false;
    if (needed <= entry->weapon_cap) return true;
    int new_cap = yr_mod_weapons::next_overflow_capacity(entry->weapon_cap, needed);
    if (new_cap < needed) return false;

    YRWeaponDataStruct *w = static_cast<YRWeaponDataStruct *>(
        realloc(entry->weapons, static_cast<size_t>(new_cap) * sizeof(YRWeaponDataStruct)));
    if (!w) return false;
    entry->weapons = w;

    YRWeaponDataStruct *ew = static_cast<YRWeaponDataStruct *>(
        realloc(entry->elite_weapons, static_cast<size_t>(new_cap) * sizeof(YRWeaponDataStruct)));
    if (!ew) return false;
    entry->elite_weapons = ew;

    int added = new_cap - entry->weapon_cap;
    memset(entry->weapons + entry->weapon_cap, 0, static_cast<size_t>(added) * sizeof(YRWeaponDataStruct));
    memset(entry->elite_weapons + entry->weapon_cap, 0, static_cast<size_t>(added) * sizeof(YRWeaponDataStruct));
    entry->weapon_cap = new_cap;
    return true;
}

bool ensure_turret_capacity(ExtendedWeaponsEntry *entry, int needed)
{
    if (!entry || needed <= 0) return false;
    if (needed <= entry->turret_cap) return true;
    int new_cap = yr_mod_weapons::next_overflow_capacity(entry->turret_cap, needed);
    if (new_cap < needed) return false;

    int *tw = static_cast<int *>(
        realloc(entry->turret_weapons, static_cast<size_t>(new_cap) * sizeof(int)));
    if (!tw) return false;
    entry->turret_weapons = tw;

    for (int i = entry->turret_cap; i < new_cap; ++i) {
        entry->turret_weapons[i] = -1;
    }
    entry->turret_cap = new_cap;
    return true;
}

}  // namespace

int Yr_Mod_Techno_Clamp_Weapon_Count(int count)
{
    return yr_mod_weapons::clamp_weapon_count(count);
}

int Yr_Mod_Techno_Clamp_Turret_Count(int count)
{
    return yr_mod_weapons::clamp_turret_count(count);
}

int Yr_Mod_Techno_Clamp_Weapon_Stages(int stages)
{
    return yr_mod_weapons::clamp_weapon_stages(stages);
}

int Yr_Mod_Techno_Effective_Weapon_Limit(int weapon_count)
{
    return yr_mod_weapons::effective_weapon_limit(weapon_count);
}

YRWeaponDataStruct *Yr_Mod_Techno_Overflow_Slot(TechnoTypeClass const *type, int index, bool elite)
{
    if (!type || !yr_mod_weapons::is_overflow_slot(index)) return NULL;
    int off = yr_mod_weapons::overflow_offset(index);
    ExtendedWeaponsEntry *entry = find_or_create_entry(type);
    if (!entry || !ensure_weapon_capacity(entry, off + 1)) return NULL;
    return elite ? &entry->elite_weapons[off] : &entry->weapons[off];
}

YRWeaponDataStruct const *Yr_Mod_Techno_Get_Overflow_Weapon(TechnoTypeClass const *type, int index)
{
    if (type && yr_mod_weapons::is_overflow_slot(index)) {
        int off = yr_mod_weapons::overflow_offset(index);
        ExtendedWeaponsEntry *entry = find_entry(type);
        if (entry && off < entry->weapon_cap) {
            return &entry->weapons[off];
        }
    }
    memset(&g_empty_weapon_const, 0, sizeof(g_empty_weapon_const));
    return &g_empty_weapon_const;
}

YRWeaponDataStruct *Yr_Mod_Techno_Get_Overflow_Elite_Weapon(TechnoTypeClass const *type, int index)
{
    if (type && yr_mod_weapons::is_overflow_slot(index)) {
        int off = yr_mod_weapons::overflow_offset(index);
        ExtendedWeaponsEntry *entry = find_entry(type);
        if (entry && off < entry->weapon_cap) {
            return &entry->elite_weapons[off];
        }
    }
    memset(&g_empty_weapon_mut, 0, sizeof(g_empty_weapon_mut));
    return &g_empty_weapon_mut;
}

void Yr_Mod_Techno_Clear_Extra_Weapons(TechnoTypeClass const *type)
{
    ExtendedWeaponsEntry *entry = find_entry(type);
    if (!entry) return;
    for (int i = 0; i < entry->weapon_cap; ++i) {
        entry->weapons[i].Weapon = NULL;
        entry->elite_weapons[i].Weapon = NULL;
    }
}

void Yr_Mod_Techno_Set_Overflow_Turret_Weapon(TechnoTypeClass const *type, int index, int weapon)
{
    if (!type || !yr_mod_weapons::is_overflow_slot(weapon)) return;
    int off = yr_mod_weapons::overflow_offset(weapon);
    ExtendedWeaponsEntry *entry = find_or_create_entry(type);
    if (!entry || !ensure_turret_capacity(entry, off + 1)) return;
    entry->turret_weapons[off] = index;
}

int Yr_Mod_Techno_Get_Overflow_Turret_Weapon(TechnoTypeClass const *type, int weapon)
{
    if (!type || !yr_mod_weapons::is_overflow_slot(weapon)) return -1;
    int off = yr_mod_weapons::overflow_offset(weapon);
    ExtendedWeaponsEntry *entry = find_entry(type);
    if (!entry || off >= entry->turret_cap) return -1;
    return entry->turret_weapons[off];
}

void Yr_Mod_Techno_Destroy_Weapons(TechnoTypeClass const *type)
{
    if (!type) return;
    for (int i = 0; i < g_entry_count; ++i) {
        if (g_entries[i].type == type) {
            free(g_entries[i].weapons);
            free(g_entries[i].elite_weapons);
            free(g_entries[i].turret_weapons);
            if (i + 1 < g_entry_count) {
                g_entries[i] = g_entries[g_entry_count - 1];
            }
            --g_entry_count;
            rebuild_wpn_hash();
            return;
        }
    }
}
