// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares combat and rules extensions:
// - EMP (EMP.Duration=, EMP.Cap=, EMP.Sparkles=, ImmuneToEMP=, EMP.Modifier=, EMP.Threshold=)
// - Amphibious Convert.Water= / Convert.Land=
// - House survival KeepAlive= & full BaseUnit scan
// - Per-type Promote.VeteranSound= / Promote.EliteSound=
// Pure C storage (no C++ STL headers) because yr_units_objs defines WIN32
// under NDK libc++.
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "ccini.h"
#include "_rules.h"
#include "rules.h"
#include "techno.h"
#include "techtype.h"
#include "warhead.h"
#include "_warhead.h"
#include "builtype.h"
#include "unittype.h"
#include "infatype.h"
#include "airctype.h"
#include "building.h"
#include "unit.h"
#include "infantry.h"
#include "aircraft.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "cell.h"
#include "map.h"
#include "scenario.h"
#include "anim.h"
#include "animtype.h"
#include "voc.h"
#include "vox.h"
#include "super.h"
#include "suprtype.h"
#include "weapon.h"
#include "yr_mod_combat_helpers.hpp"

#include <stdio.h>
#include <string.h>

extern "C" int ra2port_mod_active();
extern "C" int yr_ext_general_bool(char const *key, int fallback);
extern "C" void yr_ext_warhead_apply_ares_effects(void *, void const *);
extern double YR_Ext_Warhead_Multiplier(WarheadTypeClass const *, int);

namespace {

static const int kMaxWarheads = 2048;
static const int kMaxTypes = 4096;

struct WarheadEMPData {
    WarheadTypeClass const *wh;
    int duration;
    int cap;
    AnimTypeClass const *sparkles;
    bool has_sparkles;
    bool kill_driver;
    int ae_duration;
    int ae_cloakable;
    int ae_force_decloak;
    int flash_duration;
    AnimTypeClass const *pre_impact_anim;
};

struct TempCloakEntry {
    TechnoClass const *techno;
    int remaining;  // >0 ticking down, -1 permanent
};

static const int kMaxTempCloak = 512;

struct TypeCombatData {
    TechnoTypeClass const *type;
    int immune_emp;          // -1 unset, 0 false, 1 true
    double emp_modifier;     // default 1.0
    int emp_threshold;       // default -1
    AnimTypeClass const *emp_sparkles;
    bool has_emp_sparkles;
    int keep_alive;          // -1 unset, 0 false, 1 true
    bool is_gap_generator;
    bool has_powers_unit;
    TechnoTypeClass const *convert_water;
    TechnoTypeClass const *convert_land;
    int promote_vet_sound;   // -1 unset
    int promote_elite_sound; // -1 unset
    bool immune_psionics;
    bool immune_poison;
    bool bounty_enabled;
    bool bounty_has_value;
    int bounty_value;
    int no_ammo_amount;
    int no_ammo_weapon;
    double berserk_rof_mult;
    bool has_build_speed;
    double build_speed;
    bool has_build_cost;
    int build_cost;
    double build_time_mult;
    TechnoTypeClass const *promote_vet_type;
    TechnoTypeClass const *promote_elite_type;
    double academy_inf_vet;
    double academy_veh_vet;
    double academy_air_vet;
    double academy_bld_vet;
    int self_heal_amount;
    double self_heal_rate;
    double self_heal_max;
    int cloakable_allowed;   // -1 unset, 0 false, 1 true
    int cloakable_stages;    // -1 unset, >0 override
    int cloakable_powered;   // -1 unset, 0 false, 1 true
    int cloakable_deployed;  // -1 unset, 0 false, 1 true
    int ae_cloakable;        // -1 unset, 0 false, 1 true
    int ae_duration;
    int prism_max_support;   // -1 unset
    bool has_slam_sound;
    int slam_sound;          // -1 = none/silent
    bool has_cloak_sound;
    int cloak_sound;
    bool has_decloak_sound;
    int decloak_sound;
    bool has_reload_amount;
    int reload_amount;
    bool has_empty_reload_amount;
    int empty_reload_amount;
    bool no_manual_fire;
    int chronoshift_allow;   // -1 unset (true), 0 false, 1 true
    bool protected_driver;
    int vehicle_thief_allow; // -1 unset (true), 0 false, 1 true
    int self_heal_combat_delay;
    double self_heal_vet_max;
    double self_heal_elite_max;
    int iron_curtain_dur;
    double iron_curtain_mod;
    AnimTypeClass const *destroy_anims[8];
    int destroy_anim_count;
    bool destroy_anim_random;
    signed char can_passive_acquire; // -1 unset, 0 no, 1 yes
    signed char can_retaliate;       // -1 unset, 0 no, 1 yes
    bool hide_health_bar;            // HealthBar.Hide
    int auto_death_delay;            // AutoDeath.AfterDelay (>0)
    signed char auto_death_behavior; // 0=kill, 1=vanish, 2=sell
    TechnoTypeClass const *convert_deploy; // Convert.Deploy
    double uc_pass_through;          // UC.PassThrough (-1 unset, 0..1 fraction)
    TechnoTypeClass const *initial_payload_types[4];
    int initial_payload_nums[4];
    int initial_payload_count;
};

static inline uint32_t ptr_hash(void const *p)
{
    uintptr_t v = (uintptr_t)p;
    v ^= v >> 16;
    return (uint32_t)((v >> 4) * 2654435761u);
}

struct LastDamageEntry {
    TechnoClass const *techno;
    int frame;
};
static const int kLastDmgMask = 2047; // 2048 slots
LastDamageEntry g_last_dmg_hash[kLastDmgMask + 1];

void note_techno_damaged(TechnoClass const *techno, int frame)
{
    if (!techno) return;
    uint32_t base = ptr_hash(techno) & kLastDmgMask;
    int evict_idx = (int)base;
    int oldest_frame = g_last_dmg_hash[base].frame;
    for (int step = 0; step < 8; ++step) {
        int idx = (int)((base + (uint32_t)step) & kLastDmgMask);
        if (g_last_dmg_hash[idx].techno == techno || g_last_dmg_hash[idx].techno == NULL) {
            g_last_dmg_hash[idx].techno = techno;
            g_last_dmg_hash[idx].frame = frame;
            return;
        }
        if (g_last_dmg_hash[idx].frame < oldest_frame) {
            oldest_frame = g_last_dmg_hash[idx].frame;
            evict_idx = idx;
        }
    }
    g_last_dmg_hash[evict_idx].techno = techno;
    g_last_dmg_hash[evict_idx].frame = frame;
}

int get_techno_last_damaged(TechnoClass const *techno)
{
    if (!techno) return -1;
    uint32_t base = ptr_hash(techno) & kLastDmgMask;
    for (int step = 0; step < 8; ++step) {
        int idx = (int)((base + (uint32_t)step) & kLastDmgMask);
        if (g_last_dmg_hash[idx].techno == techno) return g_last_dmg_hash[idx].frame;
        if (g_last_dmg_hash[idx].techno == NULL) return -1;
    }
    return -1;
}

double g_berserk_rof_mult = 0.5;
bool g_has_decloak_sound = false;
int g_decloak_sound = -1;
bool g_has_cloak_height = false;
int g_cloak_height = 0;
TempCloakEntry g_temp_cloak[kMaxTempCloak];
int g_temp_cloak_count = 0;

struct BuildingSpyData {
    BuildingTypeClass const *type;
    bool custom;
    bool reset_radar;
    bool reset_sw;
    int power_outage;
    double stolen_money_pct;
    int stolen_money_amt;
    char sw_grant[32];
    bool sw_permanent;
    bool inf_vet;
    bool unit_vet;
};

static const int kMaxSpyBuildings = 256;
BuildingSpyData g_spy[kMaxSpyBuildings];
int g_spy_count = 0;

struct WeaponAmmoEntry {
    WeaponTypeClass const *weapon;
    int ammo_cost;
    bool has_rad_color;
    int rad_r, rad_g, rad_b;
    int rad_period;
    double rad_amp;
};

static const int kMaxWeaponAmmo = 2048;
static const int kWeaponAmmoHashMask = 4095;
WeaponAmmoEntry g_weapon_ammo[kMaxWeaponAmmo];
int g_weapon_ammo_hash[kWeaponAmmoHashMask + 1];  // 1-based index into g_weapon_ammo, 0 = empty
int g_weapon_ammo_count = 0;

BuildingSpyData *get_spy(BuildingTypeClass const *bt, bool create)
{
    if (!bt) return NULL;
    for (int i = 0; i < g_spy_count; ++i) {
        if (g_spy[i].type == bt) return &g_spy[i];
    }
    if (!create || g_spy_count >= kMaxSpyBuildings) return NULL;
    BuildingSpyData *slot = &g_spy[g_spy_count++];
    memset(slot, 0, sizeof(*slot));
    slot->type = bt;
    return slot;
}

WarheadEMPData g_wh_emp[kMaxWarheads];
int g_wh_emp_count = 0;
static const int kWhEmpHashMask = 4095; // 2x kMaxWarheads (2048)
int g_wh_emp_hash[kWhEmpHashMask + 1];  // 1-based index into g_wh_emp, 0 = empty

TypeCombatData g_type_combat[kMaxTypes];
int g_type_combat_count = 0;
static const int kTypeCombatHashMask = 8191; // 2x kMaxTypes (4096)
int g_type_combat_hash[kTypeCombatHashMask + 1]; // 1-based index into g_type_combat, 0 = empty

// O(1) case-insensitive FNV-1a lookup tables built once per rules load.
static const int kLookupHashSize = 8192;
static const int kLookupHashMask = kLookupHashSize - 1;
static int g_anim_name_hash[kLookupHashSize];
static int g_unit_name_hash[kLookupHashSize];
static int g_inf_name_hash[kLookupHashSize];
static bool g_name_hashes_ready = false;

static inline uint32_t str_hash_ci(char const *s)
{
    uint32_t h = 2166136261u;
    for (; s && *s; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

static void build_type_name_hashes()
{
    memset(g_anim_name_hash, 0, sizeof(g_anim_name_hash));
    memset(g_unit_name_hash, 0, sizeof(g_unit_name_hash));
    memset(g_inf_name_hash, 0, sizeof(g_inf_name_hash));
    if (AnimTypes.Count() < kLookupHashSize / 2) {
        for (int i = 0; i < AnimTypes.Count(); ++i) {
            if (!AnimTypes[i] || !AnimTypes[i]->Name()) continue;
            uint32_t idx = str_hash_ci(AnimTypes[i]->Name()) & kLookupHashMask;
            while (g_anim_name_hash[idx] != 0) idx = (idx + 1u) & kLookupHashMask;
            g_anim_name_hash[idx] = i + 1;
        }
    }
    if (UnitTypes.Count() < kLookupHashSize / 2) {
        for (int i = 0; i < UnitTypes.Count(); ++i) {
            if (!UnitTypes[i] || !UnitTypes[i]->Name()) continue;
            uint32_t idx = str_hash_ci(UnitTypes[i]->Name()) & kLookupHashMask;
            while (g_unit_name_hash[idx] != 0) idx = (idx + 1u) & kLookupHashMask;
            g_unit_name_hash[idx] = i + 1;
        }
    }
    if (InfantryTypes.Count() < kLookupHashSize / 2) {
        for (int i = 0; i < InfantryTypes.Count(); ++i) {
            if (!InfantryTypes[i] || !InfantryTypes[i]->Name()) continue;
            uint32_t idx = str_hash_ci(InfantryTypes[i]->Name()) & kLookupHashMask;
            while (g_inf_name_hash[idx] != 0) idx = (idx + 1u) & kLookupHashMask;
            g_inf_name_hash[idx] = i + 1;
        }
    }
    g_name_hashes_ready = true;
}

// Per-instance AutoDeath birth-frame hash table (cleared on load & techno destroy).
struct AutoDeathEntry {
    TechnoClass const *techno;
    int birth_frame;
};
static const int kAutoDeathHashSize = 2048;
static const int kAutoDeathHashMask = kAutoDeathHashSize - 1;
static AutoDeathEntry g_autodeath_hash[kAutoDeathHashSize];

static int autodeath_get_or_set_birth(TechnoClass const *techno, int frame)
{
    uint32_t base = ptr_hash(techno) & kAutoDeathHashMask;
    for (int step = 0; step < 16; ++step) {
        int idx = (int)((base + (uint32_t)step) & kAutoDeathHashMask);
        if (g_autodeath_hash[idx].techno == techno) return g_autodeath_hash[idx].birth_frame;
        if (g_autodeath_hash[idx].techno == NULL) {
            g_autodeath_hash[idx].techno = techno;
            g_autodeath_hash[idx].birth_frame = frame;
            return frame;
        }
    }
    return frame;
}

static void autodeath_erase(TechnoClass const *techno)
{
    if (!techno) return;
    uint32_t base = ptr_hash(techno) & kAutoDeathHashMask;
    for (int step = 0; step < 16; ++step) {
        int idx = (int)((base + (uint32_t)step) & kAutoDeathHashMask);
        if (g_autodeath_hash[idx].techno == techno) {
            g_autodeath_hash[idx].techno = NULL;
            g_autodeath_hash[idx].birth_frame = 0;
            return;
        }
    }
}

AnimTypeClass const *find_anim_type(char const *name)
{
    if (!name || !*name) return NULL;
    if (g_name_hashes_ready && AnimTypes.Count() < kLookupHashSize / 2) {
        uint32_t idx = str_hash_ci(name) & kLookupHashMask;
        while (g_anim_name_hash[idx] != 0) {
            int i = g_anim_name_hash[idx] - 1;
            if (AnimTypes[i] && stricmp(AnimTypes[i]->Name(), name) == 0) return AnimTypes[i];
            idx = (idx + 1u) & kLookupHashMask;
        }
        return NULL;
    }
    int idx = AnimTypeClass::From_Name(name);
    if (idx < 0 || idx >= AnimTypes.Count()) return NULL;
    return AnimTypes[idx];
}

UnitTypeClass const *find_unit_type(char const *name)
{
    if (!name || !*name) return NULL;
    if (g_name_hashes_ready && UnitTypes.Count() < kLookupHashSize / 2) {
        uint32_t idx = str_hash_ci(name) & kLookupHashMask;
        while (g_unit_name_hash[idx] != 0) {
            int i = g_unit_name_hash[idx] - 1;
            if (UnitTypes[i] && stricmp(UnitTypes[i]->Name(), name) == 0) return UnitTypes[i];
            idx = (idx + 1u) & kLookupHashMask;
        }
        return NULL;
    }
    for (int i = 0; i < UnitTypes.Count(); ++i) {
        if (UnitTypes[i] && stricmp(UnitTypes[i]->Name(), name) == 0) return UnitTypes[i];
    }
    return NULL;
}

InfantryTypeClass const *find_inf_type(char const *name)
{
    if (!name || !*name) return NULL;
    if (g_name_hashes_ready && InfantryTypes.Count() < kLookupHashSize / 2) {
        uint32_t idx = str_hash_ci(name) & kLookupHashMask;
        while (g_inf_name_hash[idx] != 0) {
            int i = g_inf_name_hash[idx] - 1;
            if (InfantryTypes[i] && stricmp(InfantryTypes[i]->Name(), name) == 0) return InfantryTypes[i];
            idx = (idx + 1u) & kLookupHashMask;
        }
        return NULL;
    }
    for (int i = 0; i < InfantryTypes.Count(); ++i) {
        if (InfantryTypes[i] && stricmp(InfantryTypes[i]->Name(), name) == 0) return InfantryTypes[i];
    }
    return NULL;
}

int find_sound_index(char const *name)
{
    if (!name || !*name) return -1;
    return VocClass::FindIndex(name);
}

WarheadEMPData *get_wh_emp(WarheadTypeClass const *wh, bool create)
{
    if (!wh) return NULL;
    uint32_t idx = ptr_hash(wh) & kWhEmpHashMask;
    while (g_wh_emp_hash[idx] != 0) {
        int slot_i = g_wh_emp_hash[idx] - 1;
        if (g_wh_emp[slot_i].wh == wh) return &g_wh_emp[slot_i];
        idx = (idx + 1u) & kWhEmpHashMask;
    }
    if (!create || g_wh_emp_count >= kMaxWarheads) return NULL;
    int slot_i = g_wh_emp_count++;
    g_wh_emp_hash[idx] = slot_i + 1;
    WarheadEMPData *slot = &g_wh_emp[slot_i];
    slot->wh = wh;
    slot->duration = 0;
    slot->cap = -1;
    slot->sparkles = NULL;
    slot->has_sparkles = false;
    slot->kill_driver = false;
    slot->ae_duration = 0;
    slot->ae_cloakable = -1;
    slot->ae_force_decloak = -1;
    return slot;
}

TypeCombatData *get_type_combat(TechnoTypeClass const *type, bool create)
{
    if (!type) return NULL;
    uint32_t idx = ptr_hash(type) & kTypeCombatHashMask;
    while (g_type_combat_hash[idx] != 0) {
        int slot_i = g_type_combat_hash[idx] - 1;
        if (g_type_combat[slot_i].type == type) return &g_type_combat[slot_i];
        idx = (idx + 1u) & kTypeCombatHashMask;
    }
    if (!create || g_type_combat_count >= kMaxTypes) return NULL;
    int slot_i = g_type_combat_count++;
    g_type_combat_hash[idx] = slot_i + 1;
    TypeCombatData *slot = &g_type_combat[slot_i];
    slot->type = type;
    slot->immune_emp = -1;
    slot->emp_modifier = 1.0;
    slot->emp_threshold = -1;
    slot->emp_sparkles = NULL;
    slot->has_emp_sparkles = false;
    slot->keep_alive = -1;
    slot->is_gap_generator = false;
    slot->has_powers_unit = false;
    slot->convert_water = NULL;
    slot->convert_land = NULL;
    slot->promote_vet_sound = -1;
    slot->promote_elite_sound = -1;
    slot->immune_psionics = false;
    slot->immune_poison = false;
    slot->bounty_enabled = false;
    slot->bounty_has_value = false;
    slot->bounty_value = 0;
    slot->no_ammo_amount = 0;
    slot->no_ammo_weapon = -1;
    slot->berserk_rof_mult = -1.0;
    slot->has_build_speed = false;
    slot->build_speed = 1.0;
    slot->has_build_cost = false;
    slot->build_cost = 0;
    slot->build_time_mult = 1.0;
    slot->promote_vet_type = NULL;
    slot->promote_elite_type = NULL;
    slot->academy_inf_vet = 0.0;
    slot->academy_veh_vet = 0.0;
    slot->academy_air_vet = 0.0;
    slot->academy_bld_vet = 0.0;
    slot->self_heal_amount = 0;
    slot->self_heal_rate = 0.0;
    slot->self_heal_max = 1.0;
    slot->cloakable_allowed = -1;
    slot->cloakable_stages = -1;
    slot->cloakable_powered = -1;
    slot->cloakable_deployed = -1;
    slot->ae_cloakable = -1;
    slot->ae_duration = 0;
    slot->prism_max_support = -1;
    slot->has_slam_sound = false;
    slot->slam_sound = -1;
    slot->has_cloak_sound = false;
    slot->cloak_sound = -1;
    slot->has_decloak_sound = false;
    slot->decloak_sound = -1;
    slot->has_reload_amount = false;
    slot->reload_amount = 1;
    slot->has_empty_reload_amount = false;
    slot->empty_reload_amount = 1;
    slot->no_manual_fire = false;
    slot->can_passive_acquire = -1;
    slot->can_retaliate = -1;
    slot->hide_health_bar = false;
    slot->auto_death_delay = 0;
    slot->auto_death_behavior = 0;
    slot->convert_deploy = NULL;
    slot->uc_pass_through = -1.0;
    for (int pi = 0; pi < 4; ++pi) {
        slot->initial_payload_types[pi] = NULL;
        slot->initial_payload_nums[pi] = 1;
    }
    slot->initial_payload_count = 0;
    slot->chronoshift_allow = -1;
    slot->protected_driver = false;
    slot->vehicle_thief_allow = -1;
    slot->self_heal_combat_delay = 0;
    slot->self_heal_vet_max = -1.0;
    slot->self_heal_elite_max = -1.0;
    slot->iron_curtain_dur = -1;
    slot->iron_curtain_mod = 1.0;
    for (int da = 0; da < 8; ++da) slot->destroy_anims[da] = NULL;
    slot->destroy_anim_count = 0;
    slot->destroy_anim_random = true;
    return slot;
}

static inline bool yr_sec_has(INIClass::INISection const *s, char const *key)
{
    return s != NULL && s->Find_Entry(key) != NULL;
}

void read_techno_entry(CCINIClass const &ini, TechnoTypeClass const *type, int kind)
{
    if (!type) return;
    char const *sec = type->Name();
    if (!sec || !*sec) return;
    INIClass::INISection const *sec_ptr = ini.Find_Section(sec);
    if (!sec_ptr) return;

    char buf[128];
    bool interesting = false;
    int immune_emp = -1;
    double emp_mod = 1.0;
    int emp_thr = -1;
    bool has_emp_mod = false;
    bool has_emp_thr = false;
    AnimTypeClass const *emp_spk = NULL;
    bool has_emp_spk = false;
    int keep_alive = -1;
    bool is_gap = false;
    bool has_powers = false;
    TechnoTypeClass const *cw = NULL;
    TechnoTypeClass const *cl = NULL;
    int pvet = -1;
    int pelite = -1;
    bool imm_psi = false;
    bool imm_poi = false;
    bool bounty_on = false;
    bool bounty_has_val = false;
    int bounty_val = 0;
    bool has_no_ammo_amt = false;
    int no_ammo_amt = 0;
    int no_ammo_wpn = -1;
    bool has_berserk_mult = false;
    double berserk_mult = -1.0;
    bool has_bspeed = false;
    double bspeed = 1.0;
    bool has_bcost = false;
    int bcost = 0;
    bool has_bt_mult = false;
    double bt_mult = 1.0;
    TechnoTypeClass const *pvet_type = NULL;
    TechnoTypeClass const *pelite_type = NULL;
    double acad_inf = 0.0, acad_veh = 0.0, acad_air = 0.0, acad_bld = 0.0;
    int sh_amt = 0;
    double sh_rate = 0.0;
    double sh_max = 1.0;
    int cloak_allow = -1;
    int cloak_stages = -1;
    int cloak_powered = -1;
    int cloak_deployed = -1;
    int ae_cloak = -1;
    int ae_dur = 0;
    bool has_ae_dur = false;
    int prism_max = -1;
    bool has_slam_snd = false;
    int slam_snd = -1;
    bool has_cloak_snd = false;
    int cloak_snd = -1;
    bool has_decloak_snd = false;
    int decloak_snd = -1;
    bool has_reload_amt = false;
    int reload_amt = 1;
    bool has_empty_reload_amt = false;
    int empty_reload_amt = 1;
    bool no_manual_fire = false;

    if (yr_sec_has(sec_ptr, "ImmuneToEMP")) {
        buf[0] = '\0';
        ini.Get_String(sec, "ImmuneToEMP", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) { immune_emp = b; interesting = true; }
    }
    if (yr_sec_has(sec_ptr, "EMP.Modifier")) {
        emp_mod = ini.Get_Float(sec, "EMP.Modifier", 1.0);
        has_emp_mod = true;
        interesting = true;
    }
    if (yr_sec_has(sec_ptr, "EMP.Threshold")) {
        buf[0] = '\0';
        ini.Get_String(sec, "EMP.Threshold", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b == 1) emp_thr = -1;
        else if (b == 0) emp_thr = 0;
        else emp_thr = ini.Get_Int(sec, "EMP.Threshold", -1);
        has_emp_thr = true;
        interesting = true;
    }
    if (yr_sec_has(sec_ptr, "EMP.Sparkles")) {
        buf[0] = '\0';
        ini.Get_String(sec, "EMP.Sparkles", "", buf, sizeof(buf));
        if (buf[0]) {
            if (yr_mod_combat::is_clear_token(buf)) {
                emp_spk = NULL;
                has_emp_spk = true;
                interesting = true;
            } else {
                AnimTypeClass const *a = find_anim_type(buf);
                if (a) {
                    emp_spk = a;
                    has_emp_spk = true;
                    interesting = true;
                }
            }
        }
    }
    if (yr_sec_has(sec_ptr, "KeepAlive")) {
        buf[0] = '\0';
        ini.Get_String(sec, "KeepAlive", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) { keep_alive = b; interesting = true; }
    }
    if (kind == 2) {
        if (yr_sec_has(sec_ptr, "GapGenerator") && ini.Get_Bool(sec, "GapGenerator", false)) {
            is_gap = true;
            interesting = true;
        }
        if (yr_sec_has(sec_ptr, "PowersUnit")) {
            buf[0] = '\0';
            ini.Get_String(sec, "PowersUnit", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                has_powers = true;
                interesting = true;
            }
        }
    }
    if (kind == 0 || kind == 1) {
        if (yr_sec_has(sec_ptr, "Convert.Water")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Convert.Water", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                cw = (kind == 1) ? (TechnoTypeClass const *)find_unit_type(buf)
                                 : (TechnoTypeClass const *)find_inf_type(buf);
                if (cw) interesting = true;
            }
        }
        if (yr_sec_has(sec_ptr, "Convert.Land")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Convert.Land", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                cl = (kind == 1) ? (TechnoTypeClass const *)find_unit_type(buf)
                                 : (TechnoTypeClass const *)find_inf_type(buf);
                if (cl) interesting = true;
            }
        }
    }
    if (yr_sec_has(sec_ptr, "Promote.VeteranSound")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Promote.VeteranSound", "", buf, sizeof(buf));
        if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
            pvet = find_sound_index(buf);
            if (pvet >= 0) interesting = true;
        }
    }
    if (yr_sec_has(sec_ptr, "Promote.EliteSound")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Promote.EliteSound", "", buf, sizeof(buf));
        if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
            pelite = find_sound_index(buf);
            if (pelite >= 0) interesting = true;
        }
    }
    if (yr_sec_has(sec_ptr, "ImmuneToPsionics")) {
        buf[0] = '\0';
        ini.Get_String(sec, "ImmuneToPsionics", "", buf, sizeof(buf));
        if (yr_mod_combat::parse_optional_bool(buf) == 1) { imm_psi = true; interesting = true; }
    }
    if (yr_sec_has(sec_ptr, "ImmuneToPoison")) {
        buf[0] = '\0';
        ini.Get_String(sec, "ImmuneToPoison", "", buf, sizeof(buf));
        if (yr_mod_combat::parse_optional_bool(buf) == 1) { imm_poi = true; interesting = true; }
    }
    if (yr_sec_has(sec_ptr, "Bounty")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Bounty", "", buf, sizeof(buf));
        if (yr_mod_combat::parse_optional_bool(buf) == 1) { bounty_on = true; interesting = true; }
    }
    if (yr_sec_has(sec_ptr, "Bounty.Value")) {
        bounty_val = ini.Get_Int(sec, "Bounty.Value", 0);
        bounty_has_val = true;
        interesting = true;
    }
    if (yr_sec_has(sec_ptr, "NoAmmoAmount")) {
        no_ammo_amt = ini.Get_Int(sec, "NoAmmoAmount", 0);
        has_no_ammo_amt = true;
        interesting = true;
    }
    if (yr_sec_has(sec_ptr, "NoAmmoWeapon")) {
        no_ammo_wpn = ini.Get_Int(sec, "NoAmmoWeapon", -1);
        if (no_ammo_wpn >= 0) interesting = true;
    }
    if (yr_sec_has(sec_ptr, "Berserk.ROFMultiplier")) {
        berserk_mult = ini.Get_Float(sec, "Berserk.ROFMultiplier", -1.0);
        has_berserk_mult = true;
        interesting = true;
    }
    if (yr_sec_has(sec_ptr, "BuildTime.Speed")) {
        bspeed = ini.Get_Float(sec, "BuildTime.Speed", 1.0);
        has_bspeed = true;
        interesting = true;
    }
    if (yr_sec_has(sec_ptr, "BuildTime.Cost")) {
        bcost = ini.Get_Int(sec, "BuildTime.Cost", 0);
        has_bcost = true;
        interesting = true;
    }
    if (yr_sec_has(sec_ptr, "BuildTimeMultiplier")) {
        bt_mult = ini.Get_Float(sec, "BuildTimeMultiplier", 1.0);
        has_bt_mult = true;
        interesting = true;
    }
    if (kind == 0 || kind == 1) {
        if (yr_sec_has(sec_ptr, "Promote.VeteranType")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Promote.VeteranType", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                pvet_type = (kind == 1) ? (TechnoTypeClass const *)find_unit_type(buf)
                                        : (TechnoTypeClass const *)find_inf_type(buf);
                if (pvet_type) interesting = true;
            }
        }
        if (yr_sec_has(sec_ptr, "Promote.EliteType")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Promote.EliteType", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                pelite_type = (kind == 1) ? (TechnoTypeClass const *)find_unit_type(buf)
                                          : (TechnoTypeClass const *)find_inf_type(buf);
                if (pelite_type) interesting = true;
            }
        }
    }
    if (kind == 2) {
        if (yr_sec_has(sec_ptr, "Academy.InfantryVeterancy")) {
            acad_inf = ini.Get_Float(sec, "Academy.InfantryVeterancy", 0.0);
            if (acad_inf > 0.0) interesting = true;
        }
        if (yr_sec_has(sec_ptr, "Academy.VehicleVeterancy")) {
            acad_veh = ini.Get_Float(sec, "Academy.VehicleVeterancy", 0.0);
            if (acad_veh > 0.0) interesting = true;
        }
        if (yr_sec_has(sec_ptr, "Academy.AircraftVeterancy")) {
            acad_air = ini.Get_Float(sec, "Academy.AircraftVeterancy", 0.0);
            if (acad_air > 0.0) interesting = true;
        }
        if (yr_sec_has(sec_ptr, "Academy.BuildingVeterancy")) {
            acad_bld = ini.Get_Float(sec, "Academy.BuildingVeterancy", 0.0);
            if (acad_bld > 0.0) interesting = true;
        }
        if (yr_sec_has(sec_ptr, "PrismForwarding.Targets")) {
            prism_max = ini.Get_Int(sec, "PrismForwarding.Targets", -1);
            if (prism_max >= 0) interesting = true;
        }
    }
    if (yr_sec_has(sec_ptr, "SelfHealing.Amount")) {
        sh_amt = ini.Get_Int(sec, "SelfHealing.Amount", 0);
        if (sh_amt > 0) interesting = true;
    }
    if (yr_sec_has(sec_ptr, "SelfHealing.Rate")) {
        sh_rate = ini.Get_Float(sec, "SelfHealing.Rate", 0.0);
        if (sh_rate > 0.0) interesting = true;
    }
    if (yr_sec_has(sec_ptr, "SelfHealing.Max")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SelfHealing.Max", "", buf, sizeof(buf));
        sh_max = ini.Get_Float(sec, "SelfHealing.Max", 1.0);
        if (strchr(buf, '%') && sh_max > 1.0) sh_max *= 0.01;
        interesting = true;
    }
    if (yr_sec_has(sec_ptr, "Cloakable.Allowed")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Cloakable.Allowed", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) { cloak_allow = b; interesting = true; }
    }
    if (yr_sec_has(sec_ptr, "Cloakable.Stages")) {
        int st = ini.Get_Int(sec, "Cloakable.Stages", -1);
        if (st > 0) { cloak_stages = st; interesting = true; }
    }
    if (yr_sec_has(sec_ptr, "Cloakable.Powered")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Cloakable.Powered", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) { cloak_powered = b; interesting = true; }
    }
    if (yr_sec_has(sec_ptr, "Cloakable.Deployed")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Cloakable.Deployed", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) { cloak_deployed = b; interesting = true; }
    }
    if (yr_sec_has(sec_ptr, "AttachEffect.Cloakable")) {
        buf[0] = '\0';
        ini.Get_String(sec, "AttachEffect.Cloakable", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) { ae_cloak = b; interesting = true; }
    }
    if (yr_sec_has(sec_ptr, "AttachEffect.Duration")) {
        ae_dur = ini.Get_Int(sec, "AttachEffect.Duration", 0);
        has_ae_dur = true;
        interesting = true;
    }
    if (kind == 2 && yr_sec_has(sec_ptr, "SlamSound")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SlamSound", "", buf, sizeof(buf));
        if (buf[0]) {
            if (yr_mod_combat::is_clear_token(buf)) {
                slam_snd = -1; has_slam_snd = true; interesting = true;
            } else {
                int s = find_sound_index(buf);
                if (s >= 0) { slam_snd = s; has_slam_snd = true; interesting = true; }
            }
        }
    }
    if (yr_sec_has(sec_ptr, "CloakSound")) {
        buf[0] = '\0';
        ini.Get_String(sec, "CloakSound", "", buf, sizeof(buf));
        if (buf[0]) {
            if (yr_mod_combat::is_clear_token(buf)) {
                cloak_snd = -1; has_cloak_snd = true; interesting = true;
            } else {
                int s = find_sound_index(buf);
                if (s >= 0) { cloak_snd = s; has_cloak_snd = true; interesting = true; }
            }
        }
    }
    if (yr_sec_has(sec_ptr, "DecloakSound")) {
        buf[0] = '\0';
        ini.Get_String(sec, "DecloakSound", "", buf, sizeof(buf));
        if (buf[0]) {
            if (yr_mod_combat::is_clear_token(buf)) {
                decloak_snd = -1; has_decloak_snd = true; interesting = true;
            } else {
                int s = find_sound_index(buf);
                if (s >= 0) { decloak_snd = s; has_decloak_snd = true; interesting = true; }
            }
        }
    }
    if (yr_sec_has(sec_ptr, "ReloadAmount")) {
        reload_amt = ini.Get_Int(sec, "ReloadAmount", 1);
        has_reload_amt = true;
        interesting = true;
    }
    if (yr_sec_has(sec_ptr, "EmptyReloadAmount")) {
        empty_reload_amt = ini.Get_Int(sec, "EmptyReloadAmount", 1);
        has_empty_reload_amt = true;
        interesting = true;
    }
    if (yr_sec_has(sec_ptr, "NoManualFire")) {
        buf[0] = '\0';
        ini.Get_String(sec, "NoManualFire", "", buf, sizeof(buf));
        if (yr_mod_combat::parse_optional_bool(buf) == 1) {
            no_manual_fire = true;
            interesting = true;
        }
    }
    int chrono_allow = -1;
    if (yr_sec_has(sec_ptr, "Chronoshift.Allow")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Chronoshift.Allow", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) { chrono_allow = b; interesting = true; }
    }
    bool prot_driver = false;
    if (yr_sec_has(sec_ptr, "ProtectedDriver")) {
        buf[0] = '\0';
        ini.Get_String(sec, "ProtectedDriver", "", buf, sizeof(buf));
        if (yr_mod_combat::parse_optional_bool(buf) == 1) {
            prot_driver = true;
            interesting = true;
        }
    }
    int vthief_allow = -1;
    if (yr_sec_has(sec_ptr, "VehicleThief.Allowed")) {
        buf[0] = '\0';
        ini.Get_String(sec, "VehicleThief.Allowed", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) { vthief_allow = b; interesting = true; }
    }
    int sh_delay = 0;
    if (yr_sec_has(sec_ptr, "SelfHealing.CombatDelay")) {
        sh_delay = ini.Get_Int(sec, "SelfHealing.CombatDelay", 0);
        if (sh_delay > 0) interesting = true;
    }
    double sh_vet_max = -1.0;
    if (yr_sec_has(sec_ptr, "SelfHealing.VeteranMax")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SelfHealing.VeteranMax", "", buf, sizeof(buf));
        sh_vet_max = ini.Get_Float(sec, "SelfHealing.VeteranMax", -1.0);
        if (strchr(buf, '%') && sh_vet_max > 1.0) sh_vet_max *= 0.01;
        if (sh_vet_max >= 0.0) interesting = true;
    }
    double sh_elite_max = -1.0;
    if (yr_sec_has(sec_ptr, "SelfHealing.EliteMax")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SelfHealing.EliteMax", "", buf, sizeof(buf));
        sh_elite_max = ini.Get_Float(sec, "SelfHealing.EliteMax", -1.0);
        if (strchr(buf, '%') && sh_elite_max > 1.0) sh_elite_max *= 0.01;
        if (sh_elite_max >= 0.0) interesting = true;
    }
    int ic_dur = -1;
    if (yr_sec_has(sec_ptr, "IronCurtain.Duration")) {
        ic_dur = ini.Get_Int(sec, "IronCurtain.Duration", -1);
        if (ic_dur >= 0) interesting = true;
    }
    double ic_mod = 1.0;
    bool has_ic_mod = false;
    if (yr_sec_has(sec_ptr, "IronCurtain.Modifier")) {
        buf[0] = '\0';
        ini.Get_String(sec, "IronCurtain.Modifier", "", buf, sizeof(buf));
        ic_mod = ini.Get_Float(sec, "IronCurtain.Modifier", 1.0);
        if (strchr(buf, '%') && ic_mod > 1.0) ic_mod *= 0.01;
        has_ic_mod = true;
        interesting = true;
    }
    AnimTypeClass const *destroy_anims[8];
    int destroy_anim_count = 0;
    bool destroy_anim_random = true;
    bool has_destroy_anim_random = false;
    if (kind != 2 && yr_sec_has(sec_ptr, "DestroyAnim")) {
        char dbuf[512];
        dbuf[0] = '\0';
        ini.Get_String(sec, "DestroyAnim", "", dbuf, sizeof(dbuf));
        char tokens[8][64];
        int ntok = yr_mod_combat::split_csv_tokens(dbuf, tokens, 8);
        for (int ti = 0; ti < ntok; ++ti) {
            AnimTypeClass const *a = find_anim_type(tokens[ti]);
            if (a && destroy_anim_count < 8) {
                destroy_anims[destroy_anim_count++] = a;
            }
        }
        if (destroy_anim_count > 0) interesting = true;
    }
    if (kind != 2 && yr_sec_has(sec_ptr, "DestroyAnim.Random")) {
        buf[0] = '\0';
        ini.Get_String(sec, "DestroyAnim.Random", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) {
            destroy_anim_random = (b != 0);
            has_destroy_anim_random = true;
            interesting = true;
        }
    }
    int can_pa = -1;
    if (yr_sec_has(sec_ptr, "CanPassiveAquire") || yr_sec_has(sec_ptr, "CanPassiveAcquire")) {
        char const *k = yr_sec_has(sec_ptr, "CanPassiveAquire") ? "CanPassiveAquire" : "CanPassiveAcquire";
        buf[0] = '\0';
        ini.Get_String(sec, k, "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) { can_pa = b; interesting = true; }
    }
    int can_ret = -1;
    if (yr_sec_has(sec_ptr, "CanRetaliate")) {
        buf[0] = '\0';
        ini.Get_String(sec, "CanRetaliate", "", buf, sizeof(buf));
        int b = yr_mod_combat::parse_optional_bool(buf);
        if (b >= 0) { can_ret = b; interesting = true; }
    }
    bool hide_hb = false;
    if (yr_sec_has(sec_ptr, "HealthBar.Hide")) {
        buf[0] = '\0';
        ini.Get_String(sec, "HealthBar.Hide", "", buf, sizeof(buf));
        if (yr_mod_combat::parse_optional_bool(buf) == 1) { hide_hb = true; interesting = true; }
    }
    int ad_delay = 0;
    signed char ad_behavior = 0;
    if (yr_sec_has(sec_ptr, "AutoDeath.AfterDelay")) {
        ad_delay = ini.Get_Int(sec, "AutoDeath.AfterDelay", 0);
        if (ad_delay > 0) interesting = true;
    }
    if (yr_sec_has(sec_ptr, "AutoDeath.Behavior")) {
        buf[0] = '\0';
        ini.Get_String(sec, "AutoDeath.Behavior", "", buf, sizeof(buf));
        if (stricmp(buf, "vanish") == 0) ad_behavior = 1;
        else if (stricmp(buf, "sell") == 0) ad_behavior = 2;
        else ad_behavior = 0;
    }
    TechnoTypeClass const *cdeploy = NULL;
    if ((kind == 0 || kind == 1) && yr_sec_has(sec_ptr, "Convert.Deploy")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Convert.Deploy", "", buf, sizeof(buf));
        if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
            cdeploy = (kind == 1) ? (TechnoTypeClass const *)find_unit_type(buf)
                                  : (TechnoTypeClass const *)find_inf_type(buf);
            if (cdeploy) interesting = true;
        }
    }
    double uc_pt = -1.0;
    if (kind == 2 && yr_sec_has(sec_ptr, "UC.PassThrough")) {
        buf[0] = '\0';
        ini.Get_String(sec, "UC.PassThrough", "", buf, sizeof(buf));
        double v = ini.Get_Float(sec, "UC.PassThrough", -1.0);
        if (strchr(buf, '%') && v > 1.0) v *= 0.01;
        if (v >= 0.0) { uc_pt = v > 1.0 ? 1.0 : v; interesting = true; }
    }
    TechnoTypeClass const *ip_types[4] = {NULL, NULL, NULL, NULL};
    int ip_nums[4] = {1, 1, 1, 1};
    int ip_count = 0;
    if (yr_sec_has(sec_ptr, "InitialPayload.Types")) {
        char pbuf[256];
        pbuf[0] = '\0';
        ini.Get_String(sec, "InitialPayload.Types", "", pbuf, sizeof(pbuf));
        char ptoks[4][64];
        int npt = yr_mod_combat::split_csv_tokens(pbuf, ptoks, 4);
        for (int ti = 0; ti < npt; ++ti) {
            TechnoTypeClass const *pt = (TechnoTypeClass const *)find_inf_type(ptoks[ti]);
            if (!pt) pt = (TechnoTypeClass const *)find_unit_type(ptoks[ti]);
            if (pt && ip_count < 4) ip_types[ip_count++] = pt;
        }
        if (ip_count > 0 && yr_sec_has(sec_ptr, "InitialPayload.Nums")) {
            char nbuf[128];
            nbuf[0] = '\0';
            ini.Get_String(sec, "InitialPayload.Nums", "", nbuf, sizeof(nbuf));
            char ntoks[4][64];
            int nnt = yr_mod_combat::split_csv_tokens(nbuf, ntoks, 4);
            for (int ti = 0; ti < nnt && ti < ip_count; ++ti) {
                int cnt = 0;
                if (sscanf(ntoks[ti], "%d", &cnt) == 1 && cnt > 0) ip_nums[ti] = cnt;
            }
        }
        if (ip_count > 0) interesting = true;
    }

    if (!interesting) return;
    TypeCombatData *slot = get_type_combat(type, true);
    if (!slot) return;
    if (immune_emp >= 0) slot->immune_emp = immune_emp;
    if (has_emp_mod) slot->emp_modifier = emp_mod;
    if (has_emp_thr) slot->emp_threshold = emp_thr;
    if (has_emp_spk) {
        slot->emp_sparkles = emp_spk;
        slot->has_emp_sparkles = true;
    }
    if (keep_alive >= 0) slot->keep_alive = keep_alive;
    if (is_gap) slot->is_gap_generator = true;
    if (has_powers) slot->has_powers_unit = true;
    if (cw) slot->convert_water = cw;
    if (cl) slot->convert_land = cl;
    if (pvet >= 0) slot->promote_vet_sound = pvet;
    if (pelite >= 0) slot->promote_elite_sound = pelite;
    if (imm_psi) slot->immune_psionics = true;
    if (imm_poi) slot->immune_poison = true;
    if (bounty_on) slot->bounty_enabled = true;
    if (bounty_has_val) { slot->bounty_has_value = true; slot->bounty_value = bounty_val; }
    if (has_no_ammo_amt) slot->no_ammo_amount = no_ammo_amt;
    if (no_ammo_wpn >= 0) slot->no_ammo_weapon = no_ammo_wpn;
    if (has_berserk_mult) slot->berserk_rof_mult = berserk_mult;
    if (has_bspeed) { slot->has_build_speed = true; slot->build_speed = bspeed; }
    if (has_bcost) { slot->has_build_cost = true; slot->build_cost = bcost; }
    if (has_bt_mult) { slot->build_time_mult = bt_mult; }
    if (pvet_type) slot->promote_vet_type = pvet_type;
    if (pelite_type) slot->promote_elite_type = pelite_type;
    if (acad_inf > 0.0) slot->academy_inf_vet = acad_inf;
    if (acad_veh > 0.0) slot->academy_veh_vet = acad_veh;
    if (acad_air > 0.0) slot->academy_air_vet = acad_air;
    if (acad_bld > 0.0) slot->academy_bld_vet = acad_bld;
    if (sh_amt > 0) slot->self_heal_amount = sh_amt;
    if (sh_rate > 0.0) slot->self_heal_rate = sh_rate;
    if (sh_max != 1.0) slot->self_heal_max = sh_max;
    if (cloak_allow >= 0) slot->cloakable_allowed = cloak_allow;
    if (cloak_stages > 0) slot->cloakable_stages = cloak_stages;
    if (cloak_powered >= 0) slot->cloakable_powered = cloak_powered;
    if (cloak_deployed >= 0) slot->cloakable_deployed = cloak_deployed;
    if (ae_cloak >= 0) slot->ae_cloakable = ae_cloak;
    if (has_ae_dur) slot->ae_duration = ae_dur;
    if (prism_max >= 0) slot->prism_max_support = prism_max;
    if (has_slam_snd) { slot->has_slam_sound = true; slot->slam_sound = slam_snd; }
    if (has_cloak_snd) { slot->has_cloak_sound = true; slot->cloak_sound = cloak_snd; }
    if (has_decloak_snd) { slot->has_decloak_sound = true; slot->decloak_sound = decloak_snd; }
    if (has_reload_amt) { slot->has_reload_amount = true; slot->reload_amount = reload_amt; }
    if (has_empty_reload_amt) { slot->has_empty_reload_amount = true; slot->empty_reload_amount = empty_reload_amt; }
    if (no_manual_fire) { slot->no_manual_fire = true; }
    if (chrono_allow >= 0) { slot->chronoshift_allow = chrono_allow; }
    if (prot_driver) { slot->protected_driver = true; }
    if (vthief_allow >= 0) { slot->vehicle_thief_allow = vthief_allow; }
    if (sh_delay > 0) { slot->self_heal_combat_delay = sh_delay; }
    if (sh_vet_max >= 0.0) { slot->self_heal_vet_max = sh_vet_max; }
    if (sh_elite_max >= 0.0) { slot->self_heal_elite_max = sh_elite_max; }
    if (ic_dur >= 0) { slot->iron_curtain_dur = ic_dur; }
    if (has_ic_mod) { slot->iron_curtain_mod = ic_mod; }
    if (destroy_anim_count > 0) {
        slot->destroy_anim_count = destroy_anim_count;
        for (int da = 0; da < destroy_anim_count; ++da) slot->destroy_anims[da] = destroy_anims[da];
    }
    if (has_destroy_anim_random) { slot->destroy_anim_random = destroy_anim_random; }
    if (can_pa >= 0) { slot->can_passive_acquire = (signed char)can_pa; }
    if (can_ret >= 0) { slot->can_retaliate = (signed char)can_ret; }
    if (hide_hb) { slot->hide_health_bar = true; }
    if (ad_delay > 0) { slot->auto_death_delay = ad_delay; slot->auto_death_behavior = ad_behavior; }
    if (cdeploy) { slot->convert_deploy = cdeploy; }
    if (uc_pt >= 0.0) { slot->uc_pass_through = uc_pt; }
    if (ip_count > 0) {
        slot->initial_payload_count = ip_count;
        for (int pi = 0; pi < ip_count; ++pi) {
            slot->initial_payload_types[pi] = ip_types[pi];
            slot->initial_payload_nums[pi] = ip_nums[pi];
        }
    }

    if (kind == 2 && yr_sec_has(sec_ptr, "SpyEffect.Custom")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SpyEffect.Custom", "", buf, sizeof(buf));
        if (yr_mod_combat::parse_optional_bool(buf) == 1) {
            BuildingSpyData *sd = get_spy((BuildingTypeClass const *)type, true);
            if (sd) {
                sd->custom = true;
                if (yr_sec_has(sec_ptr, "SpyEffect.ResetRadar")) {
                    buf[0] = '\0';
                    ini.Get_String(sec, "SpyEffect.ResetRadar", "", buf, sizeof(buf));
                    sd->reset_radar = (yr_mod_combat::parse_optional_bool(buf) == 1);
                }
                if (yr_sec_has(sec_ptr, "SpyEffect.ResetSuperweapons")) {
                    buf[0] = '\0';
                    ini.Get_String(sec, "SpyEffect.ResetSuperweapons", "", buf, sizeof(buf));
                    sd->reset_sw = (yr_mod_combat::parse_optional_bool(buf) == 1);
                }
                if (yr_sec_has(sec_ptr, "SpyEffect.PowerOutageDuration")) {
                    sd->power_outage = ini.Get_Int(sec, "SpyEffect.PowerOutageDuration", 0);
                }
                if (yr_sec_has(sec_ptr, "SpyEffect.StolenMoneyPercentage")) {
                    buf[0] = '\0';
                    ini.Get_String(sec, "SpyEffect.StolenMoneyPercentage", "", buf, sizeof(buf));
                    double pct = ini.Get_Float(sec, "SpyEffect.StolenMoneyPercentage", 0.0);
                    if (strchr(buf, '%') && pct > 1.0) pct *= 0.01;
                    sd->stolen_money_pct = pct;
                }
                if (yr_sec_has(sec_ptr, "SpyEffect.StolenMoneyAmount")) {
                    sd->stolen_money_amt = ini.Get_Int(sec, "SpyEffect.StolenMoneyAmount", 0);
                }
                if (yr_sec_has(sec_ptr, "SpyEffect.SuperWeapon")) {
                    buf[0] = '\0';
                    ini.Get_String(sec, "SpyEffect.SuperWeapon", "", buf, sizeof(buf));
                    if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                        strncpy(sd->sw_grant, buf, 31);
                        sd->sw_grant[31] = '\0';
                    }
                }
                if (yr_sec_has(sec_ptr, "SpyEffect.SuperWeaponPermanent")) {
                    buf[0] = '\0';
                    ini.Get_String(sec, "SpyEffect.SuperWeaponPermanent", "", buf, sizeof(buf));
                    sd->sw_permanent = (yr_mod_combat::parse_optional_bool(buf) == 1);
                }
                if (yr_sec_has(sec_ptr, "SpyEffect.InfantryVeterancy")) {
                    buf[0] = '\0';
                    ini.Get_String(sec, "SpyEffect.InfantryVeterancy", "", buf, sizeof(buf));
                    sd->inf_vet = (yr_mod_combat::parse_optional_bool(buf) == 1);
                }
                if (yr_sec_has(sec_ptr, "SpyEffect.UnitVeterancy") || yr_sec_has(sec_ptr, "SpyEffect.VehicleVeterancy")) {
                    buf[0] = '\0';
                    char const *vk = yr_sec_has(sec_ptr, "SpyEffect.UnitVeterancy") ? "SpyEffect.UnitVeterancy" : "SpyEffect.VehicleVeterancy";
                    ini.Get_String(sec, vk, "", buf, sizeof(buf));
                    sd->unit_vet = (yr_mod_combat::parse_optional_bool(buf) == 1);
                }
            }
        }
    }
}

bool is_emp_sparkle_type(AnimTypeClass const *type, TechnoClass *techno)
{
    if (!type) return false;
    if (Rule && type == Rule->EMPulseSparkles) return true;
    if (techno) {
        TypeCombatData *tc = get_type_combat(techno->Techno_Type_Class(), false);
        if (tc && tc->has_emp_sparkles && tc->emp_sparkles == type) return true;
    }
    for (int i = 0; i < g_wh_emp_count; ++i) {
        if (g_wh_emp[i].has_sparkles && g_wh_emp[i].sparkles == type) return true;
    }
    return false;
}

AnimTypeClass const *choose_emp_sparkle(WarheadEMPData const *whd, TypeCombatData const *tc)
{
    if (whd && whd->has_sparkles && whd->sparkles) return whd->sparkles;
    if (tc && tc->has_emp_sparkles) return tc->emp_sparkles;
    return Rule ? Rule->EMPulseSparkles : NULL;
}

bool techno_has_emp_sparkle(TechnoClass *techno)
{
    if (!techno) return false;
    for (int i = 0; i < Anims.Count(); ++i) {
        AnimClass *anim = Anims[i];
        if (anim && anim->OwnerObject == techno && is_emp_sparkle_type(anim->Type, techno)) {
            return true;
        }
    }
    return false;
}

bool type_keep_alive(TechnoTypeClass const *type, bool is_building)
{
    if (!type) return false;
    TypeCombatData *tc = get_type_combat(type, false);
    int ov = tc ? tc->keep_alive : -1;
    return yr_mod_combat::keep_alive_effective(ov, is_building, type->IsInsignificant, type->DontScore);
}

void remove_temp_cloak(TechnoClass const *techno)
{
    if (!techno || g_temp_cloak_count == 0) return;
    for (int i = 0; i < g_temp_cloak_count; ++i) {
        if (g_temp_cloak[i].techno == techno) {
            g_temp_cloak[i] = g_temp_cloak[--g_temp_cloak_count];
            return;
        }
    }
}

void set_temp_cloak(TechnoClass const *techno, int duration)
{
    if (!techno || duration == 0) return;
    for (int i = 0; i < g_temp_cloak_count; ++i) {
        if (g_temp_cloak[i].techno == techno) {
            if (g_temp_cloak[i].remaining < 0 || duration < 0) {
                g_temp_cloak[i].remaining = -1;
            } else if (duration > g_temp_cloak[i].remaining) {
                g_temp_cloak[i].remaining = duration;
            }
            return;
        }
    }
    if (g_temp_cloak_count < kMaxTempCloak) {
        g_temp_cloak[g_temp_cloak_count].techno = techno;
        g_temp_cloak[g_temp_cloak_count].remaining = duration < 0 ? -1 : duration;
        ++g_temp_cloak_count;
    }
}

bool has_temp_cloak(TechnoClass const *techno)
{
    if (!techno || g_temp_cloak_count == 0) return false;
    for (int i = 0; i < g_temp_cloak_count; ++i) {
        if (g_temp_cloak[i].techno == techno && g_temp_cloak[i].remaining != 0) {
            return true;
        }
    }
    return false;
}

}  // namespace

void Yr_Mod_Combat_Read_INI(CCINIClass const &ini)
{
    g_temp_cloak_count = 0;
    if (!ra2port_mod_active()) return;
    g_wh_emp_count = 0;
    memset(g_wh_emp_hash, 0, sizeof(g_wh_emp_hash));
    g_type_combat_count = 0;
    memset(g_type_combat_hash, 0, sizeof(g_type_combat_hash));
    memset(g_last_dmg_hash, 0, sizeof(g_last_dmg_hash));
    memset(g_autodeath_hash, 0, sizeof(g_autodeath_hash));
    build_type_name_hashes();
    g_weapon_ammo_count = 0;
    memset(g_weapon_ammo_hash, 0, sizeof(g_weapon_ammo_hash));
    g_spy_count = 0;
    g_has_cloak_height = false;
    g_cloak_height = 0;
    if (ini.Is_Present("General", "CloakHeight")) {
        g_has_cloak_height = true;
        g_cloak_height = ini.Get_Int("General", "CloakHeight", 0);
    }
    g_berserk_rof_mult = ini.Is_Present("CombatDamage", "BerserkROFMultiplier")
        ? ini.Get_Float("CombatDamage", "BerserkROFMultiplier", 0.5)
        : 0.5;
    g_has_decloak_sound = false;
    g_decloak_sound = -1;
    if (ini.Is_Present("AudioVisual", "DecloakSound")) {
        char dsbuf[128];
        dsbuf[0] = '\0';
        ini.Get_String("AudioVisual", "DecloakSound", "", dsbuf, sizeof(dsbuf));
        if (dsbuf[0]) {
            if (yr_mod_combat::is_clear_token(dsbuf)) {
                g_has_decloak_sound = true;
                g_decloak_sound = -1;
            } else {
                int s = find_sound_index(dsbuf);
                if (s >= 0) {
                    g_has_decloak_sound = true;
                    g_decloak_sound = s;
                }
            }
        }
    }

    char buf[128];
    for (int i = 0; i < Warheads.Count(); ++i) {
        WarheadTypeClass *wh = Warheads[i];
        if (!wh) continue;
        char const *sec = wh->Name();
        if (!sec || !*sec) continue;
        INIClass::INISection const *sec_ptr = ini.Find_Section(sec);
        if (!sec_ptr) continue;
        bool has_dur = yr_sec_has(sec_ptr, "EMP.Duration");
        bool has_cap = yr_sec_has(sec_ptr, "EMP.Cap");
        bool has_spk = yr_sec_has(sec_ptr, "EMP.Sparkles");
        bool has_kd = yr_sec_has(sec_ptr, "KillDriver");
        bool has_ae_dur = yr_sec_has(sec_ptr, "AttachEffect.Duration");
        bool has_ae_cloak = yr_sec_has(sec_ptr, "AttachEffect.Cloakable");
        bool has_ae_decloak = yr_sec_has(sec_ptr, "AttachEffect.ForceDecloak");
        bool has_flash_dur = yr_sec_has(sec_ptr, "Flash.Duration");
        bool has_pre_impact = yr_sec_has(sec_ptr, "PreImpactAnim");
        if (!has_dur && !has_cap && !has_spk && !has_kd &&
            !has_ae_dur && !has_ae_cloak && !has_ae_decloak &&
            !has_flash_dur && !has_pre_impact) continue;
        WarheadEMPData *slot = get_wh_emp(wh, true);
        if (!slot) break;
        if (has_dur) slot->duration = ini.Get_Int(sec, "EMP.Duration", 0);
        if (has_cap) slot->cap = ini.Get_Int(sec, "EMP.Cap", -1);
        if (has_flash_dur) slot->flash_duration = ini.Get_Int(sec, "Flash.Duration", 0);
        if (has_pre_impact) {
            buf[0] = '\0';
            ini.Get_String(sec, "PreImpactAnim", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                AnimTypeClass const *pa = find_anim_type(buf);
                if (pa) slot->pre_impact_anim = pa;
            }
        }
        if (has_kd) {
            buf[0] = '\0';
            ini.Get_String(sec, "KillDriver", "", buf, sizeof(buf));
            slot->kill_driver = (yr_mod_combat::parse_optional_bool(buf) == 1);
        }
        if (has_ae_dur) slot->ae_duration = ini.Get_Int(sec, "AttachEffect.Duration", 0);
        if (has_ae_cloak) {
            buf[0] = '\0';
            ini.Get_String(sec, "AttachEffect.Cloakable", "", buf, sizeof(buf));
            int b = yr_mod_combat::parse_optional_bool(buf);
            if (b >= 0) slot->ae_cloakable = b;
        }
        if (has_ae_decloak) {
            buf[0] = '\0';
            ini.Get_String(sec, "AttachEffect.ForceDecloak", "", buf, sizeof(buf));
            int b = yr_mod_combat::parse_optional_bool(buf);
            if (b >= 0) slot->ae_force_decloak = b;
        }
        if (has_spk) {
            buf[0] = '\0';
            ini.Get_String(sec, "EMP.Sparkles", "", buf, sizeof(buf));
            if (buf[0]) {
                if (yr_mod_combat::is_clear_token(buf)) {
                    slot->sparkles = NULL;
                    slot->has_sparkles = true;
                } else {
                    AnimTypeClass const *a = find_anim_type(buf);
                    if (a) {
                        slot->sparkles = a;
                        slot->has_sparkles = true;
                    }
                }
            }
        }
    }

    for (int i = 0; i < InfantryTypes.Count(); ++i) read_techno_entry(ini, InfantryTypes[i], 0);
    for (int i = 0; i < UnitTypes.Count(); ++i) read_techno_entry(ini, UnitTypes[i], 1);
    for (int i = 0; i < BuildingTypes.Count(); ++i) read_techno_entry(ini, BuildingTypes[i], 2);
    for (int i = 0; i < AircraftTypes.Count(); ++i) read_techno_entry(ini, AircraftTypes[i], 3);
}

void Yr_Mod_Combat_Apply_EMP(ObjectClass *obj, WarheadTypeClass const *wh,
                             TechnoClass *source, HouseClass *house)
{
    if (!ra2port_mod_active() || !obj || !wh) return;
    if (!obj->Is_Techno() || !obj->IsActive || obj->IsInLimbo || obj->Strength <= 0) return;

    TechnoClass *techno = (TechnoClass *)obj;
    if (techno->IsIronCurtained() || techno->IsBeingWarpedOut()) return;

    TechnoTypeClass const *type = techno->Techno_Type_Class();
    if (!type) return;

    double versus = YR_Ext_Warhead_Multiplier(wh, (int)type->Armor);
    if (versus < 0.001 && versus > -0.001) return;

    yr_ext_warhead_apply_ares_effects(techno, wh);

    WarheadEMPData *whd = get_wh_emp(wh, false);
    if (!whd) return;

    if (whd->ae_force_decloak == 1) {
        remove_temp_cloak(techno);
        techno->Do_Uncloak(true);
    } else if (whd->ae_cloakable == 1 && whd->ae_duration != 0) {
        extern int Yr_Mod_Techno_Cloak_Disallowed(TechnoClass const *);
        if (!Yr_Mod_Techno_Cloak_Disallowed(techno)) {
            set_temp_cloak(techno, whd->ae_duration);
        }
    }

    if (whd->duration == 0) return;

    TypeCombatData *tc = get_type_combat(type, false);
    int immune_ov = tc ? tc->immune_emp : -1;

    if (techno->Fetch_RTTI() == RTTI_BUILDING) {
        BuildingTypeClass const *bt = ((BuildingClass *)techno)->Class;
        if (!bt) return;
        bool prone = yr_mod_combat::emp_is_building_prone(
            bt->IsInvisibleInGame, immune_ov,
            bt->IsPowered, bt->Drain, bt->IsRadar, bt->SpySat,
            (int)bt->SuperWeapon != -1 || (int)bt->SuperWeapon2 != -1,
            bt->UndeploysInto != NULL,
            tc && tc->has_powers_unit,
            bt->IsSensorArray, bt->IsLaserFencePost,
            tc && tc->is_gap_generator);
        if (!prone) return;
    } else if (immune_ov == 1) {
        return;
    }

    int prev = (int)techno->EMPLockRemaining;
    double mod = tc ? tc->emp_modifier : 1.0;
    int next = yr_mod_combat::emp_compute_new_lock(prev, whd->duration, whd->cap, mod);
    if (next == prev) return;

    techno->EMPLockRemaining = (unsigned)next;

    bool is_air = techno->In_Air();
    if (prev == 0 && next > 0 && techno->Fetch_RTTI() == RTTI_AIRCRAFT && is_air) {
        if (Rule && Rule->C4Warhead) {
            int lethal = techno->Strength;
            techno->Take_Damage(lethal, 0, Rule->C4Warhead, source, true, true, house);
        }
        return;
    }

    int threshold = tc ? tc->emp_threshold : -1;
    if (next > 0 && yr_mod_combat::emp_exceeds_threshold(next, threshold, is_air, false, false)) {
        if (Rule && Rule->C4Warhead) {
            int lethal = techno->Strength;
            techno->Take_Damage(lethal, 0, Rule->C4Warhead, source, true, true, house);
        }
        return;
    }

    if (prev == 0 && next > 0) {
        techno->Deactivate();
        if (techno->Fetch_RTTI() == RTTI_BUILDING && techno->House) {
            techno->House->RecalcPower = true;
            techno->House->RecalcRadar = true;
        }
        AnimTypeClass const *sparkle = choose_emp_sparkle(whd, tc);
        if (sparkle && !techno_has_emp_sparkle(techno)) {
            AnimClass *anim = new AnimClass(sparkle, techno->Center_Coord(), 0, 1,
                                            ShapeFlags_Type(0x600), 0, false);
            if (anim) anim->Attach_To(techno);
        }
    } else if (prev > 0 && next == 0) {
        extern void Yr_Mod_Combat_EMP_Expired(TechnoClass *);
        Yr_Mod_Combat_EMP_Expired(techno);
    }
}

void Yr_Mod_Combat_EMP_Expired(TechnoClass *techno)
{
    if (!ra2port_mod_active() || !techno) return;
    if (techno->Deactivated) {
        techno->Reactivate();
    }
    if (techno->Fetch_RTTI() == RTTI_BUILDING && techno->House) {
        techno->House->RecalcPower = true;
        techno->House->RecalcRadar = true;
    }
    for (int i = 0; i < Anims.Count(); ++i) {
        AnimClass *anim = Anims[i];
        if (anim && anim->OwnerObject == techno && is_emp_sparkle_type(anim->Type, techno)) {
            anim->RemainingIterations = 0;
        }
    }
    if (techno->Is_Foot() && techno->House && !techno->House->Is_Human_Player()) {
        if (techno->Get_Mission() == MISSION_GUARD) {
            techno->QueueMission(MISSION_HUNT, false);
        }
    }
}

void Yr_Mod_Convert_Amphibious(TechnoClass *techno)
{
    if (!ra2port_mod_active() || !techno || g_type_combat_count == 0) return;
    if (!techno->IsActive || techno->IsInLimbo || techno->Strength <= 0 ||
        techno->IsBeingWarpedOut() || techno->In_Air()) return;

    RTTIType rtti = techno->Fetch_RTTI();
    if (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY) return;

    TechnoTypeClass const *cur = techno->Techno_Type_Class();
    TypeCombatData *tc = get_type_combat(cur, false);
    if (!tc || (!tc->convert_water && !tc->convert_land)) return;

    CellClass *cell = techno->Get_Cell_Ptr();
    if (!cell) return;
    bool on_water = yr_mod_combat::is_water_land_type(
        (int)cell->Land_Type(), (int)LAND_WATER, (int)LAND_BEACH, techno->IsOnBridge);

    TechnoTypeClass const *target = on_water ? tc->convert_water : tc->convert_land;
    if (!target || target == cur) return;

    if (rtti == RTTI_UNIT) {
        UnitClass *unit = (UnitClass *)techno;
        UnitTypeClass *next = (UnitTypeClass *)target;
        int old_max = cur->MaxStrength;
        unit->Class = next;
        unit->Strength = yr_mod_combat::scale_strength_on_convert(unit->Strength, old_max, next->MaxStrength);
        unit->EstimatedHealth = unit->Strength;
        unit->Mark(MARK_CHANGE);
    } else {
        InfantryClass *inf = (InfantryClass *)techno;
        InfantryTypeClass *next = (InfantryTypeClass *)target;
        int old_max = cur->MaxStrength;
        inf->Class = next;
        inf->Strength = yr_mod_combat::scale_strength_on_convert(inf->Strength, old_max, next->MaxStrength);
        inf->EstimatedHealth = inf->Strength;
        inf->Mark(MARK_CHANGE);
    }
}

int Yr_Mod_House_Is_Defeated(HouseClass const *house, int short_game)
{
    if (!house || !Rule) return 0;

    // 1. Check KeepAlive= across all owned active buildings/units/infantry/aircraft.
    for (int i = 0; i < house->Buildings.Count(); ++i) {
        BuildingClass const *b = house->Buildings[i];
        if (b && b->IsActive && b->Strength > 0 && type_keep_alive(b->Class, true)) return 0;
    }
    for (int i = 0; i < Units.Count(); ++i) {
        UnitClass const *u = Units[i];
        if (u && u->House == house && u->IsActive && u->Strength > 0 && type_keep_alive(u->Class, false)) return 0;
    }
    for (int i = 0; i < Infantry.Count(); ++i) {
        InfantryClass const *inf = Infantry[i];
        if (inf && inf->House == house && inf->IsActive && inf->Strength > 0 && type_keep_alive(inf->Class, false)) return 0;
    }
    for (int i = 0; i < Aircraft.Count(); ++i) {
        AircraftClass const *ac = Aircraft[i];
        if (ac && ac->House == house && ac->IsActive && ac->Strength > 0 && type_keep_alive(ac->Class, false)) return 0;
    }

    // 2. Fallback: ShortGame scans ALL BaseUnit entries; Normal checks active totals.
    if (short_game) {
        for (int i = 0; i < Rule->BaseUnit.Count(); ++i) {
            if (Rule->BaseUnit[i] != NULL && house->UQuantity.Value(Rule->BaseUnit[i]->HeapID) > 0) {
                return 0;
            }
        }
        return 1;
    } else {
        int units = house->AUQuantity.Total() + house->AIQuantity.Total() + house->AAQuantity.Total();
        if (Rule->BuildRefinery.Count() > 2 && Rule->BuildRefinery[2] != NULL) {
            units += house->ABQuantity.Value(Rule->BuildRefinery[2]->HeapID);
        }
        return units == 0 ? 1 : 0;
    }
}

int Yr_Mod_Promote_Sound(TechnoClass const *techno, int is_elite, int fallback)
{
    if (!ra2port_mod_active() || !techno) return fallback;
    TypeCombatData *tc = get_type_combat(techno->Techno_Type_Class(), false);
    if (!tc) return fallback;
    int s = is_elite ? tc->promote_elite_sound : tc->promote_vet_sound;
    return s >= 0 ? s : fallback;
}

int Yr_Mod_Building_Infiltrated(BuildingClass *bldg, HouseClass *spy_house)
{
    if (!ra2port_mod_active() || !bldg || !bldg->Class || !bldg->House || !spy_house) return 0;
    if (bldg->House == spy_house || spy_house->Is_Ally(bldg->House)) return 0;
    BuildingSpyData *sd = get_spy(bldg->Class, false);
    if (!sd || !sd->custom) return 0;

    HouseClass *victim = bldg->House;
    if (sd->reset_radar) {
        victim->ReshroudMap();
        if (victim->Is_Player_Control() && !victim->SpySatActive) VoxClass::Play("EVA_RadarSabotaged");
        if (spy_house->Is_Player_Control() && !victim->SpySatActive) VoxClass::Play("EVA_BuildingInfRadarSabotaged");
    }
    if (sd->power_outage > 0) {
        victim->CreatePowerOutage(sd->power_outage);
        if (victim->Is_Player_Control()) VoxClass::Play("EVA_PowerSabotaged");
        else if (spy_house->Is_Player_Control()) VoxClass::Play("EVA_EnemyBasePoweredDown");
    }
    if (sd->reset_sw && bldg->Class->SuperWeapon != SUPER_NONE &&
        (int)bldg->Class->SuperWeapon < victim->SuperWeapon.Count() &&
        victim->SuperWeapon[bldg->Class->SuperWeapon]) {
        victim->SuperWeapon[bldg->Class->SuperWeapon]->Reset();
    }
    if (sd->stolen_money_pct > 0.0 || sd->stolen_money_amt > 0) {
        int stolen = yr_mod_combat::compute_stolen_money((int)victim->Available_Money(),
                                                         sd->stolen_money_pct, sd->stolen_money_amt);
        if (stolen > 0) {
            victim->Spend_Money(stolen);
            spy_house->Refund_Money(stolen);
            if (victim->Is_Player_Control()) VoxClass::Play("EVA_CashStolen");
            if (spy_house->Is_Player_Control()) VoxClass::Play("EVA_BuildingInfCashStolen");
        }
    }
    if (sd->sw_grant[0]) {
        SuperWeaponType swt = SuperWeaponTypeClass::From_Name(sd->sw_grant);
        if (swt >= 0 && (int)swt < spy_house->SuperWeapon.Count() && spy_house->SuperWeapon[swt]) {
            spy_house->SuperWeapon[swt]->Grant(!sd->sw_permanent, true, false);
        }
    }
    if (sd->inf_vet) {
        spy_house->BarracksInfiltrated = true;
        spy_house->IsRecalcNeeded = true;
    }
    if (sd->unit_vet) {
        spy_house->WarFactoryInfiltrated = true;
        spy_house->IsRecalcNeeded = true;
    }
    if (spy_house->Is_Player_Control()) VoxClass::Play("EVA_BuildingInfiltrated");
    return 1;
}

int Yr_Mod_Combat_Check_Immunity(TechnoClass const *target, WarheadTypeClass const *wh)
{
    if (!ra2port_mod_active() || !target || !wh) return 0;
    TechnoTypeClass const *tt = target->Techno_Type_Class();
    if (!tt) return 0;
    TypeCombatData *tc = get_type_combat(tt, false);
    if (!tc) return 0;
    if (wh->MindControl && tc->immune_psionics) return 1;
    if (wh->Poison && tc->immune_poison) return 1;
    return 0;
}

void Yr_Mod_Combat_Post_Hit(TechnoClass *target, WarheadTypeClass const *wh,
                            TechnoClass *source, int result_destroyed)
{
    if (!ra2port_mod_active() || !target) return;
    if (!result_destroyed) {
        note_techno_damaged(target, Frame);
    }
    if (wh && !result_destroyed && target->IsActive && !target->IsInLimbo && target->Strength > 0) {
        WarheadEMPData *whd = get_wh_emp(wh, false);
        if (whd && whd->flash_duration > 0) {
            if ((unsigned)whd->flash_duration > target->FlashCount) {
                target->FlashCount = (unsigned)whd->flash_duration;
            }
        }
        if (whd && whd->pre_impact_anim) {
            new AnimClass(whd->pre_impact_anim, target->Center_Coord());
        }
        if (whd && whd->kill_driver && target->Fetch_RTTI() == RTTI_UNIT) {
            TechnoTypeClass const *tt = target->Techno_Type_Class();
            TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
            if (tt && !tt->Organic && !target->IsIronCurtained() && !(tc && tc->protected_driver)) {
                for (int i = 0; i < Houses.Count(); ++i) {
                    if (Houses[i] && Houses[i]->Class && Houses[i]->Class->IsMultiplayPassive) {
                        target->Captured(Houses[i], false);
                        break;
                    }
                }
            }
        }
    }
    if (result_destroyed && source && source->House && target->House && source->House != target->House) {
        TechnoTypeClass const *tt = target->Techno_Type_Class();
        TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
        if (tc && tc->bounty_enabled) {
            int bounty = yr_mod_combat::compute_bounty_value(true, tc->bounty_value,
                                                             tc->bounty_has_value, tt->Raw_Cost());
            if (bounty > 0) source->House->Refund_Money(bounty);
        }
    }
}

int Yr_Mod_No_Ammo_Weapon(TechnoClass const *techno)
{
    if (!ra2port_mod_active() || !techno) return -1;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    if (!tt) return -1;
    TypeCombatData *tc = get_type_combat(tt, false);
    if (!tc) return -1;
    return yr_mod_combat::select_no_ammo_weapon(techno->Ammo, tc->no_ammo_amount, tc->no_ammo_weapon);
}

void Yr_Mod_Weapon_Read_INI(WeaponTypeClass const *weapon, CCINIClass const &ini)
{
    if (!ra2port_mod_active() || !weapon) return;
    char const *sec = weapon->Name();
    if (!sec || !*sec) return;
    bool has_ammo = ini.Is_Present(sec, "Ammo");
    bool has_rad_color = ini.Is_Present(sec, "RadBeam.Color");
    bool has_rad_period = ini.Is_Present(sec, "RadBeam.Period");
    bool has_rad_amp = ini.Is_Present(sec, "RadBeam.Amplitude");
    if (!has_ammo && !has_rad_color && !has_rad_period && !has_rad_amp) return;
    int cost = has_ammo ? yr_mod_combat::weapon_ammo_cost(ini.Get_Int(sec, "Ammo", 1)) : 1;
    bool parsed_rgb = false;
    int rr = 0, rg = 0, rb = 0;
    if (has_rad_color) {
        char cbuf[64];
        cbuf[0] = '\0';
        ini.Get_String(sec, "RadBeam.Color", "", cbuf, sizeof(cbuf));
        parsed_rgb = yr_mod_combat::parse_rgb_triple(cbuf, &rr, &rg, &rb);
    }
    int rperiod = has_rad_period ? ini.Get_Int(sec, "RadBeam.Period", 0) : 0;
    double ramp = has_rad_amp ? ini.Get_Float(sec, "RadBeam.Amplitude", 0.0) : 0.0;
    uint32_t idx = ptr_hash(weapon) & kWeaponAmmoHashMask;
    while (g_weapon_ammo_hash[idx] != 0) {
        int slot_i = g_weapon_ammo_hash[idx] - 1;
        if (g_weapon_ammo[slot_i].weapon == weapon) {
            if (has_ammo) g_weapon_ammo[slot_i].ammo_cost = cost;
            if (parsed_rgb) {
                g_weapon_ammo[slot_i].has_rad_color = true;
                g_weapon_ammo[slot_i].rad_r = rr;
                g_weapon_ammo[slot_i].rad_g = rg;
                g_weapon_ammo[slot_i].rad_b = rb;
            }
            if (rperiod > 0) g_weapon_ammo[slot_i].rad_period = rperiod;
            if (ramp > 0.0) g_weapon_ammo[slot_i].rad_amp = ramp;
            return;
        }
        idx = (idx + 1u) & kWeaponAmmoHashMask;
    }
    if (g_weapon_ammo_count >= kMaxWeaponAmmo) return;
    int slot_i = g_weapon_ammo_count++;
    g_weapon_ammo_hash[idx] = slot_i + 1;
    WeaponAmmoEntry *slot = &g_weapon_ammo[slot_i];
    memset(slot, 0, sizeof(*slot));
    slot->weapon = weapon;
    slot->ammo_cost = cost;
    slot->has_rad_color = parsed_rgb;
    slot->rad_r = rr;
    slot->rad_g = rg;
    slot->rad_b = rb;
    slot->rad_period = rperiod > 0 ? rperiod : 0;
    slot->rad_amp = ramp > 0.0 ? ramp : 0.0;
}

int Yr_Mod_Weapon_RadBeam_Params(WeaponTypeClass const *weapon,
                                            int *r, int *g, int *b,
                                            int *period, double *amp)
{
    if (!ra2port_mod_active() || !weapon || g_weapon_ammo_count == 0) return 0;
    uint32_t idx = ptr_hash(weapon) & kWeaponAmmoHashMask;
    while (g_weapon_ammo_hash[idx] != 0) {
        int slot_i = g_weapon_ammo_hash[idx] - 1;
        if (g_weapon_ammo[slot_i].weapon == weapon) {
            WeaponAmmoEntry const *slot = &g_weapon_ammo[slot_i];
            int hit = 0;
            if (slot->has_rad_color && r && g && b) {
                *r = slot->rad_r;
                *g = slot->rad_g;
                *b = slot->rad_b;
                hit |= 1;
            }
            if (slot->rad_period > 0 && period) {
                *period = slot->rad_period;
                hit |= 2;
            }
            if (slot->rad_amp > 0.0 && amp) {
                *amp = slot->rad_amp;
                hit |= 4;
            }
            return hit;
        }
        idx = (idx + 1u) & kWeaponAmmoHashMask;
    }
    return 0;
}

void Yr_Mod_Techno_Destroy_Anim(TechnoClass *techno)
{
    if (!ra2port_mod_active() || !techno) return;
    autodeath_erase(techno);
    if (techno->IsInLimbo) return;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    if (!tt) return;
    TypeCombatData *tc = get_type_combat(tt, false);
    if (!tc || tc->destroy_anim_count <= 0) return;
    Coord where = techno->Center_Coord();
    if (tc->destroy_anim_random) {
        int pick = (tc->destroy_anim_count == 1) ? 0 : (int)((unsigned)Frame % (unsigned)tc->destroy_anim_count);
        AnimTypeClass const *a = tc->destroy_anims[pick];
        if (a) {
            AnimClass *anim = new AnimClass(a, where);
            if (anim) anim->Owner = techno->House;
        }
    } else {
        for (int i = 0; i < tc->destroy_anim_count; ++i) {
            AnimTypeClass const *a = tc->destroy_anims[i];
            if (a) {
                AnimClass *anim = new AnimClass(a, where);
                if (anim) anim->Owner = techno->House;
            }
        }
    }
}

int Yr_Mod_Weapon_Ammo_Cost(WeaponTypeClass const *weapon)
{
    if (!ra2port_mod_active() || !weapon || g_weapon_ammo_count == 0) return 1;
    uint32_t idx = ptr_hash(weapon) & kWeaponAmmoHashMask;
    while (g_weapon_ammo_hash[idx] != 0) {
        int slot_i = g_weapon_ammo_hash[idx] - 1;
        if (g_weapon_ammo[slot_i].weapon == weapon) {
            return g_weapon_ammo[slot_i].ammo_cost;
        }
        idx = (idx + 1u) & kWeaponAmmoHashMask;
    }
    return 1;
}

int Yr_Mod_Can_Fire_Zero_Ammo(TechnoClass const *techno, int weapon_index, WeaponTypeClass const *weapon)
{
    if (!ra2port_mod_active() || !techno) return 0;
    return yr_mod_combat::can_fire_at_zero_ammo(
        techno->Ammo,
        weapon_index,
        Yr_Mod_No_Ammo_Weapon(techno),
        Yr_Mod_Weapon_Ammo_Cost(weapon)) ? 1 : 0;
}

void Yr_Mod_Weapon_Consume_Ammo(TechnoClass *techno, WeaponTypeClass const *weapon)
{
    if (!techno) return;
    if (!ra2port_mod_active()) {
        techno->Reduce_Ammunition();
        return;
    }
    int cost = Yr_Mod_Weapon_Ammo_Cost(weapon);
    for (int i = 0; i < cost; ++i) {
        techno->Reduce_Ammunition();
    }
}

int Yr_Mod_Berserk_ROF(TechnoClass const *techno, int rof)
{
    if (!ra2port_mod_active() || !techno || !techno->Berzerk) return rof;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
    double mult = (tc && tc->berserk_rof_mult > 0.0) ? tc->berserk_rof_mult : g_berserk_rof_mult;
    return yr_mod_combat::apply_berserk_rof(rof, true, mult);
}

int Yr_Mod_Build_Time(TechnoTypeClass const *type, int fallback)
{
    if (!ra2port_mod_active() || !type || !Rule) return fallback;
    TypeCombatData *tc = get_type_combat(type, false);
    if (!tc) return fallback;
    if (!tc->has_build_speed && !tc->has_build_cost) {
        return yr_mod_combat::apply_build_time_multiplier(fallback, tc->build_time_mult);
    }
    return yr_mod_combat::compute_build_time(type->Raw_Cost(), tc->build_cost, tc->has_build_cost,
                                             tc->build_speed, tc->has_build_speed,
                                             Rule->BuildSpeedBias, (double)TICKS_PER_MINUTE,
                                             tc->build_time_mult);
}

void Yr_Mod_Promote_Convert(TechnoClass *techno)
{
    if (!ra2port_mod_active() || !techno || g_type_combat_count == 0 || !techno->IsActive || techno->IsInLimbo ||
        techno->Strength <= 0 || techno->IsBeingWarpedOut() || techno->In_Air()) return;
    RTTIType rtti = techno->Fetch_RTTI();
    if (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY) return;
    TechnoTypeClass const *cur = techno->Techno_Type_Class();
    if (!cur) return;
    TypeCombatData *tc = get_type_combat(cur, false);
    if (!tc) return;
    TechnoTypeClass const *target = NULL;
    if (techno->Veterancy.Is_Elite() && tc->promote_elite_type) target = tc->promote_elite_type;
    else if (techno->Veterancy.Is_Veteran() && tc->promote_vet_type) target = tc->promote_vet_type;
    if (!target || target == cur) return;
    if (rtti == RTTI_UNIT) {
        UnitClass *u = (UnitClass *)techno;
        int old_max = cur->MaxStrength;
        u->Class = (UnitTypeClass *)target;
        u->Strength = yr_mod_combat::scale_strength_on_convert(u->Strength, old_max, target->MaxStrength);
        u->EstimatedHealth = u->Strength;
        u->Mark(MARK_CHANGE);
    } else {
        InfantryClass *inf = (InfantryClass *)techno;
        int old_max = cur->MaxStrength;
        inf->Class = (InfantryTypeClass *)target;
        inf->Strength = yr_mod_combat::scale_strength_on_convert(inf->Strength, old_max, target->MaxStrength);
        inf->EstimatedHealth = inf->Strength;
        inf->Mark(MARK_CHANGE);
    }
}

void Yr_Mod_Academy_Apply(TechnoClass *techno)
{
    if (!ra2port_mod_active() || !techno || !techno->House) return;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    if (!tt || !tt->IsTrainable) return;
    RTTIType rtti = techno->Fetch_RTTI();
    double best = 0.0;
    for (int i = 0; i < techno->House->Buildings.Count(); ++i) {
        BuildingClass *b = techno->House->Buildings[i];
        if (!b || !b->IsActive || b->IsInLimbo || !b->Class) continue;
        TypeCombatData *tc = get_type_combat(b->Class, false);
        if (!tc) continue;
        double v = 0.0;
        if (rtti == RTTI_INFANTRY) v = tc->academy_inf_vet;
        else if (rtti == RTTI_UNIT) v = tc->academy_veh_vet;
        else if (rtti == RTTI_AIRCRAFT) v = tc->academy_air_vet;
        else if (rtti == RTTI_BUILDING) v = tc->academy_bld_vet;
        if (v > best) best = v;
    }
    if (best > 0.0 && (double)techno->Veterancy.Experience < best) {
        if (best >= 2.0) techno->Veterancy.Set_Elite(true);
        else if (best >= 1.0) techno->Veterancy.Set_Veteran(true);
        else techno->Veterancy.Experience = (float)best;
    }
}

void Yr_Mod_Self_Heal_Tick(TechnoClass *techno)
{
    if (!ra2port_mod_active() || !techno || g_type_combat_count == 0 || !techno->IsActive || techno->IsInLimbo || techno->Strength <= 0) return;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    if (!tt) return;
    TypeCombatData *tc = get_type_combat(tt, false);
    if (!tc) return;
    if (tc->cloakable_allowed == 0 && techno->IsCloakable) {
        techno->IsCloakable = false;
    }
    if (tc->auto_death_delay > 0) {
        int birth = autodeath_get_or_set_birth(techno, Frame);
        if (Frame - birth >= tc->auto_death_delay) {
            autodeath_erase(techno);
            if (tc->auto_death_behavior == 1) {
                techno->Limbo();
                techno->Delete_Me();
                return;
            } else if (tc->auto_death_behavior == 2 && techno->Fetch_RTTI() == RTTI_BUILDING) {
                ((BuildingClass *)techno)->Sell_Back(1);
                return;
            } else {
                int dmg = techno->Strength + 10000;
                techno->Take_Damage(dmg, 0, Rule->C4Warhead, NULL, true, true, NULL);
                return;
            }
        }
    }
    if (tc->self_heal_amount > 0 && tc->self_heal_rate > 0.0) {
        int last_dmg = get_techno_last_damaged(techno);
        if (!yr_mod_combat::self_heal_delay_elapsed(Frame, last_dmg, tc->self_heal_combat_delay)) {
            return;
        }
        int interval = (int)(tc->self_heal_rate * (double)TICKS_PER_MINUTE);
        if (interval < 1) interval = 1;
        if (Frame % interval == 0) {
            int vet_lvl = techno->Veterancy.Is_Elite() ? 2 : (techno->Veterancy.Is_Veteran() ? 1 : 0);
            double cap = yr_mod_combat::self_heal_max_for_vet(
                vet_lvl, tc->self_heal_max, tc->self_heal_vet_max, tc->self_heal_elite_max);
            int next = yr_mod_combat::compute_self_heal(techno->Strength, tt->MaxStrength,
                                                        tc->self_heal_amount, cap);
            if (next > techno->Strength) {
                techno->Strength = next;
            }
        }
    }
}

void Yr_Mod_Techno_Combat_AI(TechnoClass *techno)
{
    if (!ra2port_mod_active() || !techno || g_type_combat_count == 0 ||
        !techno->IsActive || techno->IsInLimbo || techno->Strength <= 0) return;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    if (!tt) return;
    TypeCombatData *tc = get_type_combat(tt, false);
    if (!tc) return;

    bool can_convert = !techno->IsBeingWarpedOut() && !techno->In_Air();
    if (can_convert && (tc->convert_water || tc->convert_land)) {
        RTTIType rtti = techno->Fetch_RTTI();
        if (rtti == RTTI_UNIT || rtti == RTTI_INFANTRY) {
            CellClass *cell = techno->Get_Cell_Ptr();
            if (cell) {
                bool on_water = yr_mod_combat::is_water_land_type(
                    (int)cell->Land_Type(), (int)LAND_WATER, (int)LAND_BEACH, techno->IsOnBridge);
                TechnoTypeClass const *target = on_water ? tc->convert_water : tc->convert_land;
                if (target && target != tt) {
                    int old_max = tt->MaxStrength;
                    if (rtti == RTTI_UNIT) {
                        UnitClass *unit = (UnitClass *)techno;
                        unit->Class = (UnitTypeClass *)target;
                        unit->Strength = yr_mod_combat::scale_strength_on_convert(unit->Strength, old_max, target->MaxStrength);
                        unit->EstimatedHealth = unit->Strength;
                        unit->Mark(MARK_CHANGE);
                    } else {
                        InfantryClass *inf = (InfantryClass *)techno;
                        inf->Class = (InfantryTypeClass *)target;
                        inf->Strength = yr_mod_combat::scale_strength_on_convert(inf->Strength, old_max, target->MaxStrength);
                        inf->EstimatedHealth = inf->Strength;
                        inf->Mark(MARK_CHANGE);
                    }
                    tt = target;
                    tc = get_type_combat(tt, false);
                    if (!tc) return;
                }
            }
        }
    }

    if (can_convert && (tc->promote_elite_type || tc->promote_vet_type)) {
        RTTIType rtti = techno->Fetch_RTTI();
        if (rtti == RTTI_UNIT || rtti == RTTI_INFANTRY) {
            TechnoTypeClass const *target = NULL;
            if (techno->Veterancy.Is_Elite() && tc->promote_elite_type) target = tc->promote_elite_type;
            else if (techno->Veterancy.Is_Veteran() && tc->promote_vet_type) target = tc->promote_vet_type;
            if (target && target != tt) {
                int old_max = tt->MaxStrength;
                if (rtti == RTTI_UNIT) {
                    UnitClass *u = (UnitClass *)techno;
                    u->Class = (UnitTypeClass *)target;
                    u->Strength = yr_mod_combat::scale_strength_on_convert(u->Strength, old_max, target->MaxStrength);
                    u->EstimatedHealth = u->Strength;
                    u->Mark(MARK_CHANGE);
                } else {
                    InfantryClass *inf = (InfantryClass *)techno;
                    inf->Class = (InfantryTypeClass *)target;
                    inf->Strength = yr_mod_combat::scale_strength_on_convert(inf->Strength, old_max, target->MaxStrength);
                    inf->EstimatedHealth = inf->Strength;
                    inf->Mark(MARK_CHANGE);
                }
                tt = target;
                tc = get_type_combat(tt, false);
                if (!tc) return;
            }
        }
    }

    if (tc->cloakable_allowed == 0 && techno->IsCloakable) {
        techno->IsCloakable = false;
    }
    if (tc->auto_death_delay > 0) {
        int birth = autodeath_get_or_set_birth(techno, Frame);
        if (Frame - birth >= tc->auto_death_delay) {
            autodeath_erase(techno);
            if (tc->auto_death_behavior == 1) {
                techno->Limbo();
                techno->Delete_Me();
                return;
            } else if (tc->auto_death_behavior == 2 && techno->Fetch_RTTI() == RTTI_BUILDING) {
                ((BuildingClass *)techno)->Sell_Back(1);
                return;
            } else {
                int dmg = techno->Strength + 10000;
                techno->Take_Damage(dmg, 0, Rule->C4Warhead, NULL, true, true, NULL);
                return;
            }
        }
    }
    if (tc->self_heal_amount > 0 && tc->self_heal_rate > 0.0) {
        int last_dmg = get_techno_last_damaged(techno);
        if (!yr_mod_combat::self_heal_delay_elapsed(Frame, last_dmg, tc->self_heal_combat_delay)) {
            return;
        }
        int interval = (int)(tc->self_heal_rate * (double)TICKS_PER_MINUTE);
        if (interval < 1) interval = 1;
        if (Frame % interval == 0) {
            int vet_lvl = techno->Veterancy.Is_Elite() ? 2 : (techno->Veterancy.Is_Veteran() ? 1 : 0);
            double cap = yr_mod_combat::self_heal_max_for_vet(
                vet_lvl, tc->self_heal_max, tc->self_heal_vet_max, tc->self_heal_elite_max);
            int next = yr_mod_combat::compute_self_heal(techno->Strength, tt->MaxStrength,
                                                        tc->self_heal_amount, cap);
            if (next > techno->Strength) {
                techno->Strength = next;
            }
        }
    }
}

int Yr_Mod_Prism_Max_Support(BuildingTypeClass const *bt, int fallback)
{
    if (!ra2port_mod_active() || !bt) return fallback;
    TypeCombatData *tc = get_type_combat(bt, false);
    return (tc && tc->prism_max_support >= 0) ? tc->prism_max_support : fallback;
}

int Yr_Mod_Building_Slam_Sound(BuildingClass const *bldg, int fallback)
{
    if (!ra2port_mod_active() || !bldg || !bldg->Class) return fallback;
    TypeCombatData *tc = get_type_combat(bldg->Class, false);
    return (tc && tc->has_slam_sound) ? tc->slam_sound : fallback;
}

int Yr_Mod_Techno_Cloak_Sound(TechnoClass const *techno, int fallback)
{
    if (!ra2port_mod_active() || !techno) return fallback;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
    return (tc && tc->has_cloak_sound) ? tc->cloak_sound : fallback;
}

int Yr_Mod_Techno_Decloak_Sound(TechnoClass const *techno, int fallback)
{
    if (!ra2port_mod_active()) return fallback;
    TechnoTypeClass const *tt = techno ? techno->Techno_Type_Class() : NULL;
    TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
    if (tc && tc->has_decloak_sound) return tc->decloak_sound;
    if (g_has_decloak_sound) return g_decloak_sound;
    if (tc && tc->has_cloak_sound) return tc->cloak_sound;
    return fallback;
}

int Yr_Mod_Techno_Reload_Step(TechnoClass const *techno, int current_ammo, int max_ammo)
{
    if (!ra2port_mod_active() || !techno || max_ammo < 0) return current_ammo + 1;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
    if (!tc || (!tc->has_reload_amount && !tc->has_empty_reload_amount)) {
        return current_ammo + 1;
    }
    int step = (current_ammo == 0 && tc->has_empty_reload_amount)
        ? tc->empty_reload_amount
        : (tc->has_reload_amount ? tc->reload_amount : 1);
    int next = current_ammo + step;
    if (next < 0) next = 0;
    if (next > max_ammo) next = max_ammo;
    return next;
}

int Yr_Mod_Techno_No_Manual_Fire(TechnoTypeClass const *tt)
{
    if (!ra2port_mod_active() || !tt) return 0;
    TypeCombatData *tc = get_type_combat(tt, false);
    return (tc && tc->no_manual_fire) ? 1 : 0;
}

int Yr_Mod_Techno_Can_Passive_Acquire(TechnoTypeClass const *tt)
{
    if (!ra2port_mod_active() || !tt || g_type_combat_count == 0) return 1;
    TypeCombatData *tc = get_type_combat(tt, false);
    return (tc && tc->can_passive_acquire == 0) ? 0 : 1;
}

int Yr_Mod_Techno_Can_Retaliate(TechnoTypeClass const *tt)
{
    if (!ra2port_mod_active() || !tt || g_type_combat_count == 0) return 1;
    TypeCombatData *tc = get_type_combat(tt, false);
    return (tc && tc->can_retaliate == 0) ? 0 : 1;
}

int Yr_Mod_Techno_Hide_Health_Bar(TechnoTypeClass const *tt)
{
    if (!ra2port_mod_active() || !tt || g_type_combat_count == 0) return 0;
    TypeCombatData *tc = get_type_combat(tt, false);
    return (tc && tc->hide_health_bar) ? 1 : 0;
}

int Yr_Mod_Convert_Deploy(TechnoClass *techno)
{
    if (!ra2port_mod_active() || !techno || g_type_combat_count == 0 ||
        !techno->IsActive || techno->IsInLimbo || techno->Strength <= 0 ||
        techno->IsBeingWarpedOut() || techno->In_Air()) return 0;
    RTTIType rtti = techno->Fetch_RTTI();
    if (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY) return 0;
    TechnoTypeClass const *cur = techno->Techno_Type_Class();
    TypeCombatData *tc = cur ? get_type_combat(cur, false) : NULL;
    if (!tc || !tc->convert_deploy || tc->convert_deploy == cur) return 0;
    int old_max = cur->MaxStrength;
    if (rtti == RTTI_UNIT) {
        UnitClass *u = (UnitClass *)techno;
        u->Class = (UnitTypeClass *)tc->convert_deploy;
        u->Strength = yr_mod_combat::scale_strength_on_convert(u->Strength, old_max, tc->convert_deploy->MaxStrength);
        u->EstimatedHealth = u->Strength;
        u->Mark(MARK_CHANGE);
    } else {
        InfantryClass *inf = (InfantryClass *)techno;
        inf->Class = (InfantryTypeClass *)tc->convert_deploy;
        inf->Strength = yr_mod_combat::scale_strength_on_convert(inf->Strength, old_max, tc->convert_deploy->MaxStrength);
        inf->EstimatedHealth = inf->Strength;
        inf->Mark(MARK_CHANGE);
    }
    return 1;
}

void Yr_Mod_Building_UC_PassThrough(BuildingClass *bldg, int damage, WarheadTypeClass const *wh,
                                    TechnoClass *source, HouseClass *house)
{
    if (!ra2port_mod_active() || !bldg || !bldg->Class || damage <= 0 || g_type_combat_count == 0) return;
    if (bldg->Occupants.Count() <= 0) return;
    TypeCombatData *tc = get_type_combat(bldg->Class, false);
    if (!tc || tc->uc_pass_through <= 0.0) return;
    int chance = (int)(tc->uc_pass_through * 100.0 + 0.5);
    if (chance < 100 && Scen->RandomNumber(0, 99) >= chance) return;
    int pick = bldg->Occupants.Count() == 1 ? 0 : Scen->RandomNumber(0, bldg->Occupants.Count() - 1);
    InfantryClass *victim = bldg->Occupants[pick];
    if (victim && victim->IsActive && victim->Strength > 0) {
        int pass_dmg = damage;
        victim->Take_Damage(pass_dmg, 0, wh, source, true, true, house);
    }
}

void Yr_Mod_Initial_Payload_Spawn(TechnoClass *techno)
{
    if (!ra2port_mod_active() || !techno || g_type_combat_count == 0 || Frame <= 0 || !techno->House) return;
    if (techno->Cargo.How_Many() > 0) return;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    if (!tt || tt->Max_Passengers() <= 0) return;
    TypeCombatData *tc = get_type_combat(tt, false);
    if (!tc || tc->initial_payload_count <= 0) return;
    int max_cap = tt->Max_Passengers();
    int added = 0;
    for (int i = 0; i < tc->initial_payload_count && added < max_cap; ++i) {
        TechnoTypeClass const *pt = tc->initial_payload_types[i];
        int num = tc->initial_payload_nums[i];
        if (!pt || num <= 0) continue;
        for (int n = 0; n < num && added < max_cap; ++n) {
            ObjectClass *obj = pt->Create_One_Of(techno->House);
            if (!obj || !obj->Is_Foot()) continue;
            FootClass *foot = (FootClass *)obj;
            foot->Transporter = techno;
            foot->Limbo();
            techno->Cargo.Attach(foot);
            ++added;
        }
    }
}

void Yr_Mod_Combat_Clear_Temp_Cloak(void)
{
    g_temp_cloak_count = 0;
    memset(g_last_dmg_hash, 0, sizeof(g_last_dmg_hash));
}

int Yr_Mod_Chronoshift_Allowed(TechnoClass const *techno)
{
    if (!ra2port_mod_active() || !techno) return 1;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
    return (tc && tc->chronoshift_allow == 0) ? 0 : 1;
}

int Yr_Mod_VehicleThief_Allowed(TechnoClass const *target)
{
    if (!ra2port_mod_active() || !target) return 1;
    TechnoTypeClass const *tt = target->Techno_Type_Class();
    TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
    return (tc && tc->vehicle_thief_allow == 0) ? 0 : 1;
}

int Yr_Mod_IronCurtain_Duration(TechnoClass const *techno, int base_dur)
{
    if (!ra2port_mod_active() || !techno) return base_dur;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
    if (!tc) return base_dur;
    int eff = (tc->iron_curtain_dur >= 0) ? tc->iron_curtain_dur : base_dur;
    return yr_mod_combat::scale_iron_curtain_duration(eff, tc->iron_curtain_mod);
}

void Yr_Mod_Techno_Clear_Temp_Cloak(TechnoClass const *techno)
{
    remove_temp_cloak(techno);
}

void Yr_Mod_Techno_Tick_Cloak(TechnoClass *techno)
{
    if (!ra2port_mod_active() || !techno || g_temp_cloak_count == 0) return;
    for (int i = 0; i < g_temp_cloak_count; ++i) {
        if (g_temp_cloak[i].techno == techno) {
            int next = yr_mod_combat::tick_temp_cloak(g_temp_cloak[i].remaining);
            if (next == 0) {
                g_temp_cloak[i] = g_temp_cloak[--g_temp_cloak_count];
            } else {
                g_temp_cloak[i].remaining = next;
            }
            return;
        }
    }
}

int Yr_Mod_Techno_Has_Cloak_Grant(TechnoClass const *techno)
{
    if (!ra2port_mod_active() || !techno) return 0;
    if (has_temp_cloak(techno)) return 1;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
    return (tc && tc->ae_cloakable == 1) ? 1 : 0;
}

int Yr_Mod_Techno_Cloak_Disallowed(TechnoClass const *techno)
{
    if (!ra2port_mod_active() || !techno) return 0;
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
    if (!tc) return 0;
    if (tc->cloakable_allowed == 0) return 1;
    RTTIType rtti = techno->Fetch_RTTI();
    if (tc->cloakable_powered == 1 && rtti == RTTI_BUILDING) {
        if (!((BuildingClass const *)techno)->IsPowerOnline()) return 1;
    }
    if (tc->cloakable_deployed == 1) {
        if (rtti == RTTI_INFANTRY) {
            if (!((InfantryClass const *)techno)->IsDeployed()) return 1;
        } else if (rtti == RTTI_UNIT) {
            if (!((UnitClass const *)techno)->Deployed) return 1;
        }
    }
    return 0;
}

int Yr_Mod_Techno_Can_Cloak_At_Height(TechnoClass const *techno, int height_agl,
                                      int self_cloak, int in_cloak_cell)
{
    (void)techno;
    if (!ra2port_mod_active()) return height_agl <= 0 ? 1 : 0;
    int ceiling = g_has_cloak_height ? g_cloak_height : (Rule ? Rule->HoverHeight : 0);
    return yr_mod_combat::can_cloak_at_height(
        height_agl, self_cloak != 0, in_cloak_cell != 0, ceiling) ? 1 : 0;
}

int Yr_Mod_Techno_Cloak_Stages(TechnoClass const *techno, int rules_stages)
{
    if (!ra2port_mod_active() || !techno) return yr_mod_combat::effective_cloak_stages(-1, rules_stages);
    TechnoTypeClass const *tt = techno->Techno_Type_Class();
    TypeCombatData *tc = tt ? get_type_combat(tt, false) : NULL;
    return yr_mod_combat::effective_cloak_stages(tc ? tc->cloakable_stages : -1, rules_stages);
}

int Yr_Mod_Techno_Allow_Building_Visual(void)
{
    return ra2port_mod_active() ? 1 : 0;
}

int Yr_Mod_Engineer_Tech_Capture_Damage(int is_tech, double health_ratio, double capture_level)
{
    int always_capture_tech = ra2port_mod_active()
        ? yr_ext_general_bool("EngineerAlwaysCaptureTech", 1) : 1;
    return yr_mod_combat::engineer_should_damage_tech_building(
        is_tech != 0, always_capture_tech != 0, health_ratio, capture_level) ? 1 : 0;
}
