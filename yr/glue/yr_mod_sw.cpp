// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares & Phobos superweapon extensions:
// - SW.InitialReady=, SW.ShowCameo=, SW.AutoFire=
// - SW.Sound=, SW.ActivationSound=, SW.Animation=, SW.EVA.Ready= / EVA.Ready=, SW.EVA.Activated= / EVA.Activated=
// - Money.Amount= affordability & settlement (overflow-safe for INT_MIN)
// - Ares Building & House gates: SW.AuxBuildings=, SW.NegBuildings=, SW.RequiredHouses=, SW.ForbiddenHouses=
// - Ares SW.AlwaysGranted=, SW.AllowPlayer=, SW.AllowAI=, SW.Shots=, SW.Deferment=, SW.Designators=
// - Ares BuildingType SuperWeapons= plural grant list
// - Phobos SW.Inhibitors= & SW.Next= chains (depth-guarded)
// - Type=GenericWarhead (SW.Warhead=, SW.Damage=)
// - Type=UnitDelivery (Deliver.Types=, Deliver.Owner=, SW.ActivationSound=)
// - Type=Protect (Protect.Duration=, Protect.IsForceShield=, SW.Range=)
// - Type=SonarPulse (SonarPulse.Delay=, SW.Range=)
// - Type=HunterSeeker (HunterSeeker.Type=, HunterSeeker.Buildings=)
// Pure C storage (no C++ STL headers) because yr_units_objs defines WIN32
// under NDK libc++.
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "ccini.h"
#include "_rules.h"
#include "rules.h"
#include "_warhead.h"
#include "warhead.h"
#include "super.h"
#include "suprtype.h"
#include "house.h"
#include "houstype.h"
#include "side.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "infantry.h"
#include "infatype.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "map.h"
#include "combat.h"
#include "anim.h"
#include "animtype.h"
#include "voc.h"
#include "vox.h"
#include "weapon.h"
#include "bullet.h"
#include "scenario.h"
#include "mouse.h"
#include "revent.h"
#include "session.h"
#include "stringtable.h"
#include "yr_mod_sw_helpers.hpp"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" int ra2port_mod_active();
extern DynamicVectorClass<WeaponTypeClass *> Weapons;
int __fastcall Create_Paradrop_Planes(HouseClass * house, int air, int number, MissionType mission, AbstractClass * tarcom, AbstractClass * navcom, int passenger, int passengers);
int __fastcall Create_Spy_Planes(HouseClass * house, int air, int number, MissionType mission, AbstractClass * tarcom, AbstractClass * navcom);

namespace {

static const int kMaxSW = 2048;
static const int kMaxSWMaskWords = kMaxSW / 64;
static const int kMaxList = 32;
static const int kMaxNext = 8;
static const int kMaxBldgSW = 2048;
static const int kMaxSWPerBldg = 32;
static const int kMaxHousesTrack = 32;
static const int kMaxLimboTrack = 256;
static const int kNameLen = 32;

struct NameList {
    char names[kMaxList][kNameLen];
    int count;
};

struct IntList {
    int values[kMaxList];
    int count;
};

struct ResolvedRef {
    int kind;   // 0=building, 1=unit, 2=infantry, 3=aircraft
    int heap_id;
    BuildingTypeClass const *btype_ptr;
    bool is_upgrade;
};

struct SWTextOverride {
    bool present;
    bool is_nostr;
    bool is_empty;
    char key[48];
};

struct LimboEntry {
    HouseClass *house;
    BuildingClass *building;
    int limbo_id;
    bool active;
};

struct BldgSWData {
    BuildingTypeClass const *btype;
    char sw_names[kMaxSWPerBldg][kNameLen];
    int count;
    uint64_t grant_mask[kMaxSWMaskWords];
    bool resolved;
};

struct SWExtData {
    SuperWeaponTypeClass const *sw;
    bool initial_ready;
    bool show_cameo;
    bool auto_fire;
    bool manual_fire;
    bool requires_target;
    bool use_ai_targeting;
    bool ai_target_self;
    bool fire_into_shroud;
    bool always_granted;
    bool allow_player;
    bool allow_ai;
    int allow_ai_diff[3];     // -1 unset, 0/1 override per difficulty
    int tech_level;
    int max_count;
    int max_shots;
    int deferment;
    int shots_fired[kMaxHousesTrack];
    int money_amount;
    int sound_index;
    int activation_sound_index;
    AnimTypeClass const *anim;
    char eva_ready[48];
    char eva_activated[48];
    char eva_detected[48];
    char eva_select[48];
    char eva_impatient[48];
    char eva_insuff_funds[48];
    bool create_radar_event;
    SWTextOverride text_ready;
    SWTextOverride text_preparing;
    SWTextOverride text_charging;
    SWTextOverride text_hold;
    int tab_index;
    int cameo_priority;
    int show_timer_priority;
    int custom_kind;          // yr_mod_sw::CustomSWKind
    char raw_action[48];
    char warhead_name[kNameLen];
    int damage;
    double range_x;
    double range_y;
    bool has_range;
    double range_min;
    double range_max;
    unsigned affects_house_mask; // 0 = per-type default
    int protect_duration;
    bool protect_force_shield;
    int sonar_delay;
    int deliver_owner;        // 0=invoker, 1=Neutral, 2=Special, 3=Civilian
    char hs_type[kNameLen];
    NameList hs_buildings;
    NameList designators;
    NameList aux_buildings;
    NameList neg_buildings;
    NameList aux_technos;
    NameList neg_technos;
    NameList inhibitors;
    NameList req_houses;
    NameList forbid_houses;
    NameList deliver_types;
    // Ares EMPulse
    NameList empulse_cannons;
    bool empulse_target_self;
    // Ares per-SW ParaDrop
    char paradrop_aircraft[kNameLen];
    NameList paradrop_types;
    IntList paradrop_num;
    int paradrop_count;
    // Ares SpyPlane
    char spyplane_type[kNameLen];
    int spyplane_count;
    int spyplane_mission;
    // Ares DropPod
    NameList droppod_types;
    int droppod_min;
    int droppod_max;
    // Ares Nuke
    char nuke_payload[kNameLen];
    int nuke_silo_launch;     // -1 default, 0 no, 1 yes
    char nuke_psi_warning[kNameLen];
    // Ares LightningStorm
    int lightning_duration;
    int lightning_deferment;
    // Ares Mutate
    int mutate_explosion;     // -1 default, 0 no, 1 yes
    // Ares Battery
    int battery_power;
    // Phobos Detonate.*
    char detonate_warhead[kNameLen];
    char detonate_weapon[kNameLen];
    int detonate_damage;
    bool detonate_damage_set;
    bool detonate_at_firer;
    // Phobos LimboDelivery / LimboKill
    NameList limbo_delivery_types;
    IntList limbo_delivery_ids;
    IntList limbo_roll_chances;
    IntList limbo_kill_ids;
    IntList limbo_kill_counts;
    unsigned limbo_kill_house_mask;
    // Phobos SW.Group
    IntList sw_groups;
    // Phobos SW.Next / SW.Link
    char next_sw[kMaxNext][kNameLen];
    int next_sw_count;
    bool next_real_launch;
    char link_sw[kMaxNext][kNameLen];
    int link_sw_count;
    bool link_grant;
    bool link_ready;
    bool link_reset;
    // Pre-resolved O(1) gate caches (built lazily once after rules load)
    bool gates_resolved;
    ResolvedRef res_aux_bldgs[kMaxList * 2];
    int res_aux_bldgs_count;
    ResolvedRef res_neg_bldgs[kMaxList * 2];
    int res_neg_bldgs_count;
    ResolvedRef res_aux_techs[kMaxList * 2];
    int res_aux_techs_count;
    ResolvedRef res_neg_techs[kMaxList * 2];
    int res_neg_techs_count;
    ResolvedRef res_designators[kMaxList * 2];
    int res_designators_count;
    uint64_t req_houses_mask;
    bool req_all;
    uint64_t forbid_houses_mask;
    bool forbid_all;
    int res_inhibitor_ids[kMaxList];
    int res_inhibitor_count;
};

SWExtData g_sw[kMaxSW];
SWExtData *g_sw_by_id[kMaxSW];
int g_sw_count = 0;

BldgSWData g_bldg_sw[kMaxBldgSW];
BldgSWData *g_bldg_sw_by_id[kMaxBldgSW];
int g_bldg_sw_count = 0;

bool g_any_periodic_sw = false;

LimboEntry g_limbo[kMaxLimboTrack];

SWExtData *get_sw(SuperWeaponTypeClass const *sw, bool create)
{
    if (!sw) return NULL;
    int hid = (int)sw->HeapID;
    if (hid >= 0 && hid < kMaxSW) {
        if (g_sw_by_id[hid] != NULL) {
            if (g_sw_by_id[hid]->sw == sw) return g_sw_by_id[hid];
        } else if (!create) {
            return NULL;
        }
    } else {
        for (int i = 0; i < g_sw_count; ++i) {
            if (g_sw[i].sw == sw) return &g_sw[i];
        }
    }
    if (!create || g_sw_count >= kMaxSW) return NULL;
    SWExtData *slot = &g_sw[g_sw_count++];
    memset(slot, 0, sizeof(*slot));
    slot->sw = sw;
    slot->show_cameo = true;
    slot->manual_fire = true;
    slot->requires_target = true;
    slot->fire_into_shroud = true;
    slot->allow_player = true;
    slot->allow_ai = true;
    slot->allow_ai_diff[0] = slot->allow_ai_diff[1] = slot->allow_ai_diff[2] = -1;
    slot->max_count = -1;
    slot->max_shots = -1;
    slot->sound_index = -1;
    slot->activation_sound_index = -1;
    slot->tab_index = 1;
    slot->range_min = -1.0;
    slot->range_max = -1.0;
    slot->sonar_delay = 60;
    slot->paradrop_count = 1;
    slot->spyplane_count = 1;
    slot->droppod_min = 1;
    slot->droppod_max = 1;
    slot->nuke_silo_launch = -1;
    slot->lightning_duration = -1;
    slot->lightning_deferment = -1;
    slot->mutate_explosion = -1;
    slot->limbo_kill_house_mask = 1u; // Owner
    slot->next_real_launch = true;
    if (hid >= 0 && hid < kMaxSW) g_sw_by_id[hid] = slot;
    return slot;
}

BldgSWData *get_bldg_sw(BuildingTypeClass const *btype, bool create)
{
    if (!btype) return NULL;
    int hid = (int)btype->HeapID;
    if (hid >= 0 && hid < kMaxBldgSW) {
        if (g_bldg_sw_by_id[hid] != NULL) {
            if (g_bldg_sw_by_id[hid]->btype == btype) return g_bldg_sw_by_id[hid];
        } else if (!create) {
            return NULL;
        }
    } else {
        for (int i = 0; i < g_bldg_sw_count; ++i) {
            if (g_bldg_sw[i].btype == btype) return &g_bldg_sw[i];
        }
    }
    if (!create || g_bldg_sw_count >= kMaxBldgSW) return NULL;
    BldgSWData *slot = &g_bldg_sw[g_bldg_sw_count++];
    memset(slot, 0, sizeof(*slot));
    slot->btype = btype;
    if (hid >= 0 && hid < kMaxBldgSW) g_bldg_sw_by_id[hid] = slot;
    return slot;
}

void parse_name_list(char const *src, NameList *out)
{
    out->count = 0;
    if (!src || !*src || yr_mod_sw::is_clear_token(src)) return;
    char const *p = src;
    while (*p && out->count < kMaxList) {
        while (*p == ' ' || *p == '\t' || *p == ',') ++p;
        if (!*p) break;
        char const *start = p;
        while (*p && *p != ',' && *p != ';') ++p;
        char const *end = p;
        while (end > start && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) --end;
        int len = (int)(end - start);
        if (len > 0) {
            if (len >= kNameLen) len = kNameLen - 1;
            memcpy(out->names[out->count], start, (size_t)len);
            out->names[out->count][len] = '\0';
            if (!yr_mod_sw::is_clear_token(out->names[out->count])) {
                ++out->count;
            }
        }
        if (*p == ';') break;
    }
}

void parse_fixed_name_array(char const *src, char out[][kNameLen], int max_count, int *out_count)
{
    *out_count = 0;
    if (!src || !*src || yr_mod_sw::is_clear_token(src)) return;
    char const *p = src;
    while (*p && *out_count < max_count) {
        while (*p == ' ' || *p == '\t' || *p == ',') ++p;
        if (!*p) break;
        char const *start = p;
        while (*p && *p != ',' && *p != ';') ++p;
        char const *end = p;
        while (end > start && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) --end;
        int len = (int)(end - start);
        if (len > 0) {
            if (len >= kNameLen) len = kNameLen - 1;
            memcpy(out[*out_count], start, (size_t)len);
            out[*out_count][len] = '\0';
            if (!yr_mod_sw::is_clear_token(out[*out_count])) {
                ++(*out_count);
            }
        }
        if (*p == ';') break;
    }
}

WarheadTypeClass const *find_warhead(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < Warheads.Count(); ++i) {
        if (Warheads[i] && stricmp(Warheads[i]->Name(), name) == 0) return Warheads[i];
    }
    return NULL;
}

BuildingTypeClass const *find_building_type(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < BuildingTypes.Count(); ++i) {
        if (BuildingTypes[i] && stricmp(BuildingTypes[i]->Name(), name) == 0) return BuildingTypes[i];
    }
    return NULL;
}

UnitTypeClass *find_unit_type(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < UnitTypes.Count(); ++i) {
        if (UnitTypes[i] && stricmp(UnitTypes[i]->Name(), name) == 0) return UnitTypes[i];
    }
    return NULL;
}

InfantryTypeClass *find_inf_type(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < InfantryTypes.Count(); ++i) {
        if (InfantryTypes[i] && stricmp(InfantryTypes[i]->Name(), name) == 0) return InfantryTypes[i];
    }
    return NULL;
}

AircraftTypeClass *find_aircraft_type(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < AircraftTypes.Count(); ++i) {
        if (AircraftTypes[i] && stricmp(AircraftTypes[i]->Name(), name) == 0) return AircraftTypes[i];
    }
    return NULL;
}

bool house_owns_any_active_building(HouseClass const *house, NameList const &list)
{
    if (!house || list.count <= 0) return false;
    for (int i = 0; i < list.count; ++i) {
        BuildingTypeClass const *bt = find_building_type(list.names[i]);
        if (bt) {
            if (house->ABQuantity.Value(bt->HeapID) > 0) return true;
            if (bt->PowersUpBuilding[0] != '\0') {
                for (int bidx = house->Buildings.Count() - 1; bidx >= 0; --bidx) {
                    BuildingClass *b = house->Buildings[bidx];
                    if (!b || b->House != house || b->IsInLimbo || !b->IsActive) continue;
                    for (int lvl = 0; lvl < BUILDING_UPGRADE_MAX; ++lvl) {
                        if (b->Upgrades[lvl] == bt) return true;
                    }
                }
            }
            continue;
        }
        // Fallback: allow Unit/Infantry/Aircraft names in SW.NegBuildings / SW.AuxBuildings
        // (e.g. Hero*Special uses SW.NegBuildings=CATANYA where CATANYA is a building or unit).
        UnitTypeClass *ut = find_unit_type(list.names[i]);
        if (ut && house->AUQuantity.Value(ut->HeapID) > 0) return true;
        InfantryTypeClass *it = find_inf_type(list.names[i]);
        if (it && house->AIQuantity.Value(it->HeapID) > 0) return true;
        AircraftTypeClass *at = find_aircraft_type(list.names[i]);
        if (at && house->AAQuantity.Value(at->HeapID) > 0) return true;
    }
    return false;
}

bool house_matches_name_list(HouseClass const *house, NameList const &list)
{
    if (!house || !house->Class || list.count <= 0) return false;
    char const *name = house->Class->Name();
    if (!name) return false;
    int hidx = (int)house->Class->House;
    for (int i = 0; i < list.count; ++i) {
        if (stricmp(list.names[i], "all") == 0) return true;
        if (stricmp(list.names[i], name) == 0) return true;
        for (int s = 0; s < SideClass::Array.Count(); ++s) {
            SideClass *sc = SideClass::Array[s];
            if (!sc || stricmp(sc->Name(), list.names[i]) != 0) continue;
            for (int j = 0; j < sc->Houses.Count(); ++j) {
                if (sc->Houses[j] == hidx) return true;
            }
        }
    }
    return false;
}

bool name_list_contains(NameList const &list, char const *name)
{
    if (!name || !*name) return false;
    for (int i = 0; i < list.count; ++i) {
        if (stricmp(list.names[i], name) == 0) return true;
    }
    return false;
}

bool find_house_designator_cell(HouseClass const *house, NameList const &list, Cell *out_cell)
{
    if (!house || list.count <= 0) return false;
    for (int i = 0; i < Units.Count(); ++i) {
        UnitClass *u = Units[i];
        if (!u || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->House != house || !u->Class) continue;
        if (name_list_contains(list, u->Class->Name())) {
            if (out_cell) *out_cell = u->Center_Coord().As_Cell();
            return true;
        }
    }
    for (int i = 0; i < Infantry.Count(); ++i) {
        InfantryClass *inf = Infantry[i];
        if (!inf || !inf->IsActive || inf->IsInLimbo || inf->Strength <= 0 || inf->House != house || !inf->Class) continue;
        if (name_list_contains(list, inf->Class->Name())) {
            if (out_cell) *out_cell = inf->Center_Coord().As_Cell();
            return true;
        }
    }
    for (int i = 0; i < Aircraft.Count(); ++i) {
        AircraftClass *ac = Aircraft[i];
        if (!ac || !ac->IsActive || ac->IsInLimbo || ac->Strength <= 0 || ac->House != house || !ac->Class) continue;
        if (name_list_contains(list, ac->Class->Name())) {
            if (out_cell) *out_cell = ac->Center_Coord().As_Cell();
            return true;
        }
    }
    for (int i = 0; i < Buildings.Count(); ++i) {
        BuildingClass *b = Buildings[i];
        if (!b || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->House != house || !b->Class) continue;
        if (name_list_contains(list, b->Class->Name())) {
            if (out_cell) *out_cell = b->Center_Coord().As_Cell();
            return true;
        }
    }
    return false;
}

int house_shot_slot(HouseClass const *house)
{
    if (!house) return -1;
    int id = house->Fetch_ID();
    return (id >= 0 && id < kMaxHousesTrack) ? id : -1;
}

bool sw_is_inhibited(SWExtData *slot, HouseClass const *owner, Cell const *target_cell);

void resolve_name_list_refs(NameList const &list, ResolvedRef *out, int max_out, int *out_count)
{
    int count = 0;
    for (int i = 0; i < list.count && count < max_out; ++i) {
        if (BuildingTypeClass const *bt = find_building_type(list.names[i])) {
            out[count].kind = 0;
            out[count].heap_id = bt->HeapID;
            out[count].btype_ptr = bt;
            out[count].is_upgrade = (bt->PowersUpBuilding[0] != '\0');
            ++count;
        }
        if (count >= max_out) break;
        if (UnitTypeClass *ut = find_unit_type(list.names[i])) {
            out[count].kind = 1;
            out[count].heap_id = ut->HeapID;
            out[count].btype_ptr = NULL;
            out[count].is_upgrade = false;
            ++count;
        }
        if (count >= max_out) break;
        if (InfantryTypeClass *it = find_inf_type(list.names[i])) {
            out[count].kind = 2;
            out[count].heap_id = it->HeapID;
            out[count].btype_ptr = NULL;
            out[count].is_upgrade = false;
            ++count;
        }
        if (count >= max_out) break;
        if (AircraftTypeClass *at = find_aircraft_type(list.names[i])) {
            out[count].kind = 3;
            out[count].heap_id = at->HeapID;
            out[count].btype_ptr = NULL;
            out[count].is_upgrade = false;
            ++count;
        }
    }
    *out_count = count;
}

void resolve_house_mask(NameList const &list, uint64_t *out_mask, bool *out_all)
{
    uint64_t mask = 0;
    bool all = false;
    for (int i = 0; i < list.count; ++i) {
        if (stricmp(list.names[i], "all") == 0) {
            all = true;
            break;
        }
        for (int h = 0; h < HouseTypes.Count() && h < 64; ++h) {
            if (HouseTypes[h] && stricmp(HouseTypes[h]->Name(), list.names[i]) == 0) {
                mask |= (1ULL << h);
            }
        }
        for (int s = 0; s < SideClass::Array.Count(); ++s) {
            SideClass *sc = SideClass::Array[s];
            if (!sc || stricmp(sc->Name(), list.names[i]) != 0) continue;
            for (int j = 0; j < sc->Houses.Count(); ++j) {
                int hidx = sc->Houses[j];
                if (hidx >= 0 && hidx < 64) mask |= (1ULL << hidx);
            }
        }
    }
    *out_mask = mask;
    *out_all = all;
}

void ensure_sw_gates_resolved(SWExtData *slot)
{
    if (!slot || slot->gates_resolved) return;
    slot->gates_resolved = true;
    resolve_name_list_refs(slot->aux_buildings, slot->res_aux_bldgs, kMaxList * 2, &slot->res_aux_bldgs_count);
    resolve_name_list_refs(slot->neg_buildings, slot->res_neg_bldgs, kMaxList * 2, &slot->res_neg_bldgs_count);
    resolve_name_list_refs(slot->aux_technos, slot->res_aux_techs, kMaxList * 2, &slot->res_aux_techs_count);
    resolve_name_list_refs(slot->neg_technos, slot->res_neg_techs, kMaxList * 2, &slot->res_neg_techs_count);
    resolve_name_list_refs(slot->designators, slot->res_designators, kMaxList * 2, &slot->res_designators_count);
    resolve_house_mask(slot->req_houses, &slot->req_houses_mask, &slot->req_all);
    resolve_house_mask(slot->forbid_houses, &slot->forbid_houses_mask, &slot->forbid_all);
    int ic = 0;
    for (int i = 0; i < slot->inhibitors.count && ic < kMaxList; ++i) {
        if (BuildingTypeClass const *bt = find_building_type(slot->inhibitors.names[i])) {
            slot->res_inhibitor_ids[ic++] = bt->HeapID;
        }
    }
    slot->res_inhibitor_count = ic;
}

bool house_owns_any_ref(HouseClass const *house, ResolvedRef const *refs, int count)
{
    if (!house || count <= 0) return false;
    for (int i = 0; i < count; ++i) {
        ResolvedRef const &r = refs[i];
        if (r.kind == 0) {
            if (house->ABQuantity.Value(r.heap_id) > 0) return true;
            if (r.is_upgrade && r.btype_ptr != NULL) {
                for (int bidx = house->Buildings.Count() - 1; bidx >= 0; --bidx) {
                    BuildingClass *b = house->Buildings[bidx];
                    if (!b || b->House != house || b->IsInLimbo || !b->IsActive) continue;
                    for (int lvl = 0; lvl < BUILDING_UPGRADE_MAX; ++lvl) {
                        if (b->Upgrades[lvl] == r.btype_ptr) return true;
                    }
                }
            }
        } else if (r.kind == 1) {
            if (house->AUQuantity.Value(r.heap_id) > 0) return true;
        } else if (r.kind == 2) {
            if (house->AIQuantity.Value(r.heap_id) > 0) return true;
        } else if (r.kind == 3) {
            if (house->AAQuantity.Value(r.heap_id) > 0) return true;
        }
    }
    return false;
}

bool house_matches_resolved_mask(HouseClass const *house, uint64_t mask, bool all, NameList const &fallback)
{
    if (!house || !house->Class) return false;
    if (all) return true;
    int hidx = (int)house->Class->House;
    if (hidx >= 0 && hidx < 64) {
        return (mask & (1ULL << hidx)) != 0;
    }
    return house_matches_name_list(house, fallback);
}

void read_text_override(CCINIClass const &ini, char const *sec, char const *key, SWTextOverride *out)
{
    if (!ini.Is_Present(sec, key)) return;
    char buf[128];
    buf[0] = '\0';
    ini.Get_String(sec, key, "", buf, sizeof(buf));
    out->present = true;
    yr_mod_sw::parse_text_override(buf, out->key, sizeof(out->key), &out->is_nostr, &out->is_empty);
}

bool effective_range(SWExtData const *slot, SuperWeaponTypeClass const *sw, double *rx, double *ry)
{
    if (slot && slot->has_range) {
        if (rx) *rx = slot->range_x;
        if (ry) *ry = slot->range_y;
        return true;
    }
    if (sw && sw->Range > 0.0f) {
        if (rx) *rx = (double)sw->Range;
        if (ry) *ry = (double)sw->Range;
        return true;
    }
    return false;
}

bool sw_is_inhibited(SWExtData *slot, HouseClass const *owner, Cell const *target_cell)
{
    if (!slot || !owner || slot->inhibitors.count <= 0) return false;
    ensure_sw_gates_resolved(slot);
    if (slot->res_inhibitor_count <= 0) return false;
    double rx = 0.0, ry = 0.0;
    bool has_r = effective_range(slot, slot->sw, &rx, &ry);
    for (int i = 0; i < Buildings.Count(); ++i) {
        BuildingClass *b = Buildings[i];
        if (!b || !b->IsActive || b->IsInLimbo || !b->Class || !b->House) continue;
        if (b->House == owner || owner->Is_Ally(b->House)) continue;
        int bid = b->Class->HeapID;
        bool match = false;
        for (int j = 0; j < slot->res_inhibitor_count; ++j) {
            if (bid == slot->res_inhibitor_ids[j]) {
                match = true;
                break;
            }
        }
        if (!match) continue;
        if (!has_r || !target_cell) return true;
        Cell bc = b->Center_Coord().As_Cell();
        if (yr_mod_sw::sw_in_range(bc.X - target_cell->X, bc.Y - target_cell->Y, rx, ry)) {
            return true;
        }
    }
    return false;
}

HouseClass *resolve_deliver_owner(HouseClass *invoker, int owner_mode)
{
    if (owner_mode == 0) return invoker;
    if (owner_mode == 1) {
        HousesType ht = HouseTypeClass::From_Name("Neutral");
        return (ht >= 0) ? House_From_HousesType(ht) : invoker;
    }
    if (owner_mode == 2) {
        HousesType ht = HouseTypeClass::From_Name("Special");
        return (ht >= 0) ? House_From_HousesType(ht) : invoker;
    }
    if (owner_mode == 3) {
        for (int i = 0; i < Houses.Count(); ++i) {
            if (Houses[i] && Houses[i]->Class && Houses[i]->Class->IsMultiplayPassive) {
                return Houses[i];
            }
        }
    }
    return invoker;
}

void read_eva_pair(CCINIClass const &ini, char const *sec,
                   char const *key1, char const *key2, char out[48])
{
    char buf[64];
    char const *key = ini.Is_Present(sec, key1) ? key1 : (ini.Is_Present(sec, key2) ? key2 : NULL);
    if (!key) return;
    buf[0] = '\0';
    ini.Get_String(sec, key, "", buf, sizeof(buf));
    if (!buf[0]) return;
    if (yr_mod_sw::is_clear_token(buf)) {
        out[0] = '\0';
    } else {
        strncpy(out, buf, 47);
        out[47] = '\0';
    }
}

bool house_matches_affected_mask(HouseClass const *owner, HouseClass const *target, unsigned mask);

void apply_protect_to_list(TechnoClass *t, HouseClass *owner, Cell const &center,
                           double rx, double ry, int duration, bool force_shield, unsigned house_mask)
{
    if (!t || !t->IsActive || t->IsInLimbo || t->Strength <= 0 || !t->House) return;
    unsigned eff_mask = (house_mask != 0u) ? house_mask : 3u;
    if (!house_matches_affected_mask(owner, t->House, eff_mask)) return;
    Cell tc = t->Center_Coord().As_Cell();
    if (!yr_mod_sw::sw_in_range(tc.X - center.X, tc.Y - center.Y, rx, ry)) return;
    t->IronCurtain(duration, owner, force_shield);
}

void apply_sonar_to_list(TechnoClass *t, HouseClass *owner, Cell const &center,
                         double rx, double ry, int delay, unsigned house_mask)
{
    if (!t || !t->IsActive || t->IsInLimbo || t->Strength <= 0 || !t->House) return;
    unsigned eff_mask = (house_mask != 0u) ? house_mask : 4u;
    if (!house_matches_affected_mask(owner, t->House, eff_mask)) return;
    Cell tc = t->Center_Coord().As_Cell();
    if (!yr_mod_sw::sw_in_range(tc.X - center.X, tc.Y - center.Y, rx, ry)) return;
    if (t->Cloak != 0) {
        t->Do_Uncloak(false);
    }
    if (delay > 0) {
        t->CloakDelay = delay;
    }
}

void deliver_one_type(char const *name, HouseClass *owner, Cell const &target_cell)
{
    if (!name || !*name || !owner) return;

    if (InfantryTypeClass *it = find_inf_type(name)) {
        Cell placed = Map.Nearby_Location(target_cell, it->Speed, -1, it->MZone);
        if (placed == CELL_NONE) placed = target_cell;
        InfantryClass *inf = new InfantryClass(it, owner);
        if (!inf) return;
        if (inf->Unlimbo(Map[placed].Center_Coord(), DIR_N)) {
            inf->QueueMission(owner->Is_Human_Player() ? MISSION_GUARD : MISSION_HUNT, false);
            owner->IsRecalcNeeded = true;
        } else {
            delete inf;
        }
        return;
    }
    if (UnitTypeClass *ut = find_unit_type(name)) {
        Cell placed = Map.Nearby_Location(target_cell, ut->Speed, -1, ut->MZone);
        if (placed == CELL_NONE) placed = target_cell;
        UnitClass *unit = new UnitClass(ut, owner);
        if (!unit) return;
        if (unit->Unlimbo(Map[placed].Center_Coord(), DIR_N)) {
            unit->QueueMission(owner->Is_Human_Player() ? MISSION_GUARD : MISSION_HUNT, false);
            owner->IsRecalcNeeded = true;
        } else {
            delete unit;
        }
        return;
    }
    if (AircraftTypeClass *at = find_aircraft_type(name)) {
        Cell placed = Map.Nearby_Location(target_cell, SPEED_TRACK, -1, MZONE_NORMAL);
        if (placed == CELL_NONE) placed = target_cell;
        AircraftClass *ac = new AircraftClass(at, owner);
        if (!ac) return;
        if (ac->Unlimbo(Map[placed].Center_Coord(), DIR_N)) {
            ac->QueueMission(owner->Is_Human_Player() ? MISSION_GUARD : MISSION_HUNT, false);
            owner->IsRecalcNeeded = true;
        } else {
            delete ac;
        }
        return;
    }
    if (BuildingTypeClass const *bt = find_building_type(name)) {
        Point2D dim(bt->Width(), bt->Height(true));
        Cell anchor(target_cell.X - dim.X / 2, target_cell.Y - dim.Y / 2);
        Cell placed = Map.Nearby_Location(anchor, SPEED_TRACK, -1, MZONE_NORMAL, false, dim,
                                          false, false, false, true, Cell(0, 0), false, true);
        if (placed == CELL_NONE) placed = target_cell;
        if (placed == CELL_NONE && owner->BaseCenter != CELL_NONE) placed = owner->BaseCenter;
        if (placed == CELL_NONE) return;
        BuildingClass *b = new BuildingClass((BuildingTypeClass *)bt, owner);
        if (!b) return;
        if (b->Unlimbo(Map[placed].Center_Coord(), DIR_N)) {
            b->QueueMission(MISSION_GUARD, false);
            owner->IsRecalcNeeded = true;
        } else {
            delete b;
        }
    }
}

WeaponTypeClass *find_weapon_type(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < Weapons.Count(); ++i) {
        if (Weapons[i] && stricmp(Weapons[i]->Name(), name) == 0) return Weapons[i];
    }
    return NULL;
}

bool house_matches_affected_mask(HouseClass const *owner, HouseClass const *target, unsigned mask)
{
    if (!owner || !target) return false;
    if (mask == 15u) return true;
    if (target == owner) return (mask & 1u) != 0;
    if (target->Class && target->Class->IsMultiplayPassive) return (mask & 8u) != 0;
    if (owner->Is_Ally(target)) return (mask & 2u) != 0;
    return (mask & 4u) != 0;
}

void read_name_key(CCINIClass const &ini, char const *sec, char const *key, char out[kNameLen])
{
    if (!ini.Is_Present(sec, key)) return;
    char buf[128];
    buf[0] = '\0';
    ini.Get_String(sec, key, "", buf, sizeof(buf));
    if (!buf[0]) return;
    if (yr_mod_sw::is_clear_token(buf)) {
        out[0] = '\0';
    } else {
        strncpy(out, buf, kNameLen - 1);
        out[kNameLen - 1] = '\0';
    }
}

void read_int_list_key(CCINIClass const &ini, char const *sec, char const *key, IntList *out)
{
    if (!ini.Is_Present(sec, key)) return;
    char buf[512];
    buf[0] = '\0';
    ini.Get_String(sec, key, "", buf, sizeof(buf));
    out->count = yr_mod_sw::parse_csv_ints(buf, out->values, kMaxList);
}

bool house_owns_any_active_techno(HouseClass const *house, NameList const &list)
{
    if (!house || list.count <= 0) return false;
    for (int i = 0; i < list.count; ++i) {
        if (BuildingTypeClass const *bt = find_building_type(list.names[i])) {
            if (house->ABQuantity.Value(bt->HeapID) > 0) return true;
        }
        if (UnitTypeClass *ut = find_unit_type(list.names[i])) {
            if (house->AUQuantity.Value(ut->HeapID) > 0) return true;
        }
        if (InfantryTypeClass *it = find_inf_type(list.names[i])) {
            if (house->AIQuantity.Value(it->HeapID) > 0) return true;
        }
        if (AircraftTypeClass *at = find_aircraft_type(list.names[i])) {
            if (house->AAQuantity.Value(at->HeapID) > 0) return true;
        }
    }
    return false;
}

bool sw_within_launch_site_range(SWExtData const *slot, SuperClass const *super, Cell const &cell)
{
    if (!slot || !super || !super->House || !super->Class) return true;
    if (slot->range_min < 0.0 && slot->range_max < 0.0) return true;
    int sw_id = super->Class->HeapID;
    double min_sq = slot->range_min >= 0.0 ? slot->range_min * slot->range_min : -1.0;
    double max_sq = slot->range_max >= 0.0 ? slot->range_max * slot->range_max : -1.0;
    bool saw_site = false;
    for (int i = 0; i < super->House->Buildings.Count(); ++i) {
        BuildingClass *b = super->House->Buildings[i];
        if (!b || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || !b->Class) continue;
        if (b->FirstActiveSWIdx() != sw_id && b->SecondActiveSWIdx() != sw_id) continue;
        saw_site = true;
        Cell bc = b->Center_Coord().As_Cell();
        double dx = (double)(bc.X - cell.X);
        double dy = (double)(bc.Y - cell.Y);
        double dsq = dx * dx + dy * dy;
        if ((min_sq < 0.0 || dsq >= min_sq) && (max_sq < 0.0 || dsq <= max_sq)) {
            return true;
        }
    }
    return !saw_site;
}

void apply_limbo_delivery(HouseClass *owner, SWExtData const *slot)
{
    if (!owner || !slot || slot->limbo_delivery_types.count <= 0) return;
    for (int i = 0; i < slot->limbo_delivery_types.count; ++i) {
        if (i < slot->limbo_roll_chances.count) {
            int pct = slot->limbo_roll_chances.values[i];
            int roll = (Scen && pct > 0 && pct < 100) ? Scen->RandomNumber(0, 99) : 0;
            if (!yr_mod_sw::roll_chance_succeeds(pct, roll)) continue;
        }
        BuildingTypeClass const *bt = find_building_type(slot->limbo_delivery_types.names[i]);
        if (!bt) continue;
        int lid = (i < slot->limbo_delivery_ids.count) ? slot->limbo_delivery_ids.values[i] : -1;
        BuildingClass *b = new BuildingClass((BuildingTypeClass *)bt, owner);
        if (!b) continue;
        b->IsInLimbo = true;
        b->IsActive = true;
        owner->ABQuantity.Reserve(bt->HeapID);
        owner->ABQuantity.Increment(bt->HeapID);
        owner->IsRecalcNeeded = true;
        for (int k = 0; k < kMaxLimboTrack; ++k) {
            if (!g_limbo[k].active) {
                g_limbo[k].active = true;
                g_limbo[k].house = owner;
                g_limbo[k].building = b;
                g_limbo[k].limbo_id = lid;
                break;
            }
        }
    }
}

void apply_limbo_kill(HouseClass *owner, SWExtData const *slot)
{
    if (!owner || !slot || slot->limbo_kill_ids.count <= 0) return;
    for (int i = 0; i < slot->limbo_kill_ids.count; ++i) {
        int id = slot->limbo_kill_ids.values[i];
        int limit = (i < slot->limbo_kill_counts.count) ? slot->limbo_kill_counts.values[i] : 0x7FFFFFFF;
        int killed = 0;
        for (int k = 0; k < kMaxLimboTrack && killed < limit; ++k) {
            if (!g_limbo[k].active || g_limbo[k].limbo_id != id || !g_limbo[k].house || !g_limbo[k].building) continue;
            if (!house_matches_affected_mask(owner, g_limbo[k].house, slot->limbo_kill_house_mask)) continue;
            BuildingClass *b = g_limbo[k].building;
            HouseClass *bh = g_limbo[k].house;
            if (b->Class) {
                bh->ABQuantity.Decrement(b->Class->HeapID);
            }
            bh->IsRecalcNeeded = true;
            g_limbo[k].active = false;
            g_limbo[k].house = NULL;
            g_limbo[k].building = NULL;
            ++killed;
        }
    }
}

}  // namespace

void Yr_Mod_SW_Read_INI(SuperWeaponTypeClass const *sw, CCINIClass const &ini)
{
    if (!ra2port_mod_active() || !sw) return;
    char const *sec = sw->Name();
    if (!sec || !*sec || !ini.Is_Present(sec)) return;

    SWExtData *slot = get_sw(sw, true);
    if (!slot) return;

    char buf[512];
    if (ini.Is_Present(sec, "SW.InitialReady")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.InitialReady", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->initial_ready = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.ShowCameo")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.ShowCameo", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->show_cameo = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.AutoFire")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.AutoFire", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->auto_fire = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.AlwaysGranted")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.AlwaysGranted", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) {
            slot->always_granted = (b == 1);
            if (slot->always_granted) g_any_periodic_sw = true;
        }
    }
    if (ini.Is_Present(sec, "SW.AllowPlayer")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.AllowPlayer", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->allow_player = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.AllowAI")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.AllowAI", "", buf, sizeof(buf));
        char const *comma = strchr(buf, ',');
        if (!comma) {
            int b = yr_mod_sw::parse_optional_bool(buf);
            if (b >= 0) {
                slot->allow_ai = (b == 1);
                slot->allow_ai_diff[0] = slot->allow_ai_diff[1] = slot->allow_ai_diff[2] = -1;
            }
        } else {
            int idx = 0;
            char const *p = buf;
            while (*p && idx < 3) {
                while (*p == ' ' || *p == '\t' || *p == ',') ++p;
                char tok[24];
                int ti = 0;
                while (*p && *p != ',' && *p != ';' && ti < 23) tok[ti++] = *p++;
                tok[ti] = '\0';
                int b = yr_mod_sw::parse_optional_bool(tok);
                if (b >= 0) slot->allow_ai_diff[idx] = b;
                ++idx;
                if (*p == ';') break;
            }
            slot->allow_ai = true;
        }
    }
    if (ini.Is_Present(sec, "SW.ManualFire")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.ManualFire", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->manual_fire = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.RequiresTarget")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.RequiresTarget", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->requires_target = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.UseAITargeting")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.UseAITargeting", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->use_ai_targeting = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.AITargeting")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.AITargeting", "", buf, sizeof(buf));
        if (yr_mod_sw::parse_ai_targeting_self(buf)) {
            slot->ai_target_self = true;
        }
    }
    if (ini.Is_Present(sec, "SW.FireIntoShroud")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.FireIntoShroud", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->fire_into_shroud = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.AffectsHouse")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.AffectsHouse", "", buf, sizeof(buf));
        slot->affects_house_mask = yr_mod_sw::parse_affected_house_mask(buf);
    }
    if (ini.Is_Present(sec, "SW.TechLevel")) {
        slot->tech_level = ini.Get_Int(sec, "SW.TechLevel", slot->tech_level);
    }
    if (ini.Is_Present(sec, "SW.MaxCount")) {
        slot->max_count = ini.Get_Int(sec, "SW.MaxCount", slot->max_count);
    }
    if (ini.Is_Present(sec, "TabIndex")) {
        slot->tab_index = yr_mod_sw::clamp_tab_index(ini.Get_Int(sec, "TabIndex", slot->tab_index));
    }
    if (ini.Is_Present(sec, "CameoPriority")) {
        slot->cameo_priority = ini.Get_Int(sec, "CameoPriority", slot->cameo_priority);
    }
    if (ini.Is_Present(sec, "ShowTimer.Priority")) {
        slot->show_timer_priority = ini.Get_Int(sec, "ShowTimer.Priority", slot->show_timer_priority);
    }
    if (ini.Is_Present(sec, "SW.Shots")) {
        slot->max_shots = ini.Get_Int(sec, "SW.Shots", slot->max_shots);
    }
    if (ini.Is_Present(sec, "SW.Deferment")) {
        slot->deferment = ini.Get_Int(sec, "SW.Deferment", slot->deferment);
    }
    if (ini.Is_Present(sec, "Money.Amount")) {
        slot->money_amount = ini.Get_Int(sec, "Money.Amount", slot->money_amount);
    }
    if (ini.Is_Present(sec, "SW.Sound")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Sound", "", buf, sizeof(buf));
        if (buf[0]) {
            slot->sound_index = yr_mod_sw::is_clear_token(buf) ? -1 : VocClass::FindIndex(buf);
        }
    }
    if (ini.Is_Present(sec, "SW.ActivationSound")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.ActivationSound", "", buf, sizeof(buf));
        if (buf[0]) {
            slot->activation_sound_index = yr_mod_sw::is_clear_token(buf) ? -1 : VocClass::FindIndex(buf);
        }
    }
    if (ini.Is_Present(sec, "SW.Animation")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Animation", "", buf, sizeof(buf));
        if (buf[0]) {
            if (yr_mod_sw::is_clear_token(buf)) {
                slot->anim = NULL;
            } else {
                int aidx = AnimTypeClass::From_Name(buf);
                if (aidx >= 0 && aidx < AnimTypes.Count() && AnimTypes[aidx]) {
                    slot->anim = AnimTypes[aidx];
                }
            }
        }
    }
    if (ini.Is_Present(sec, "SW.CreateRadarEvent")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.CreateRadarEvent", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->create_radar_event = (b == 1);
    }
    read_eva_pair(ini, sec, "SW.EVA.Ready", "EVA.Ready", slot->eva_ready);
    read_eva_pair(ini, sec, "SW.EVA.Activated", "EVA.Activated", slot->eva_activated);
    read_eva_pair(ini, sec, "SW.EVA.Detected", "EVA.Detected", slot->eva_detected);
    read_eva_pair(ini, sec, "SW.EVA.SelectTarget", "EVA.SelectTarget", slot->eva_select);
    read_eva_pair(ini, sec, "SW.EVA.Impatient", "EVA.Impatient", slot->eva_impatient);
    read_eva_pair(ini, sec, "SW.EVA.InsufficientFunds", "EVA.InsufficientFunds", slot->eva_insuff_funds);
    read_text_override(ini, sec, "Text.Ready", &slot->text_ready);
    read_text_override(ini, sec, "Text.Preparing", &slot->text_preparing);
    read_text_override(ini, sec, "Text.Charging", &slot->text_charging);
    read_text_override(ini, sec, "Text.Hold", &slot->text_hold);

    if (ini.Is_Present(sec, "Action")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Action", "", buf, sizeof(buf));
        strncpy(slot->raw_action, buf, sizeof(slot->raw_action) - 1);
        slot->raw_action[sizeof(slot->raw_action) - 1] = '\0';
    }

    if (ini.Is_Present(sec, "Type")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Type", "", buf, sizeof(buf));
        int kind = (int)yr_mod_sw::parse_custom_sw_kind(buf);
        if (kind != 0) slot->custom_kind = kind;
    }
    if (ini.Is_Present(sec, "SW.Warhead")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Warhead", "", buf, sizeof(buf));
        if (buf[0]) {
            if (yr_mod_sw::is_clear_token(buf)) {
                slot->warhead_name[0] = '\0';
            } else {
                strncpy(slot->warhead_name, buf, kNameLen - 1);
                slot->warhead_name[kNameLen - 1] = '\0';
            }
        }
    }
    if (ini.Is_Present(sec, "SW.Damage")) {
        slot->damage = ini.Get_Int(sec, "SW.Damage", slot->damage);
    }
    if (ini.Is_Present(sec, "SW.Range")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Range", "", buf, sizeof(buf));
        double rx = 0.0, ry = 0.0;
        if (yr_mod_sw::sw_range_from_string(buf, &rx, &ry)) {
            slot->range_x = rx;
            slot->range_y = ry;
            slot->has_range = (rx > 0.0 || ry > 0.0);
        }
    }
    if (ini.Is_Present(sec, "Protect.Duration")) {
        slot->protect_duration = ini.Get_Int(sec, "Protect.Duration", slot->protect_duration);
    }
    if (ini.Is_Present(sec, "Protect.IsForceShield")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Protect.IsForceShield", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->protect_force_shield = (b == 1);
    }
    if (ini.Is_Present(sec, "SonarPulse.Delay")) {
        slot->sonar_delay = ini.Get_Int(sec, "SonarPulse.Delay", slot->sonar_delay);
    }
    if (ini.Is_Present(sec, "Deliver.Owner")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Deliver.Owner", "", buf, sizeof(buf));
        slot->deliver_owner = yr_mod_sw::parse_deliver_owner(buf);
    }
    if (ini.Is_Present(sec, "SW.AuxBuildings")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.AuxBuildings", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->aux_buildings);
    }
    if (ini.Is_Present(sec, "SW.NegBuildings")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.NegBuildings", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->neg_buildings);
    }
    if (ini.Is_Present(sec, "SW.Inhibitors")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Inhibitors", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->inhibitors);
    }
    if (ini.Is_Present(sec, "SW.RequiredHouses")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.RequiredHouses", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->req_houses);
    }
    if (ini.Is_Present(sec, "SW.ForbiddenHouses")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.ForbiddenHouses", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->forbid_houses);
    }
    if (ini.Is_Present(sec, "Deliver.Types")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Deliver.Types", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->deliver_types);
    }
    if (ini.Is_Present(sec, "SW.Next")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Next", "", buf, sizeof(buf));
        parse_fixed_name_array(buf, slot->next_sw, kMaxNext, &slot->next_sw_count);
    }
    if (ini.Is_Present(sec, "SW.Designators")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Designators", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->designators);
        if (slot->designators.count > 0) g_any_periodic_sw = true;
    }
    if (ini.Is_Present(sec, "HunterSeeker.Type")) {
        buf[0] = '\0';
        ini.Get_String(sec, "HunterSeeker.Type", "", buf, sizeof(buf));
        if (buf[0]) {
            if (yr_mod_sw::is_clear_token(buf)) {
                slot->hs_type[0] = '\0';
            } else {
                strncpy(slot->hs_type, buf, kNameLen - 1);
                slot->hs_type[kNameLen - 1] = '\0';
            }
        }
    }
    if (ini.Is_Present(sec, "HunterSeeker.Buildings")) {
        buf[0] = '\0';
        ini.Get_String(sec, "HunterSeeker.Buildings", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->hs_buildings);
    }
    if (ini.Is_Present(sec, "SW.RangeMinimum")) {
        slot->range_min = ini.Get_Float(sec, "SW.RangeMinimum", slot->range_min);
    }
    if (ini.Is_Present(sec, "SW.RangeMaximum")) {
        slot->range_max = ini.Get_Float(sec, "SW.RangeMaximum", slot->range_max);
    }
    if (ini.Is_Present(sec, "SW.AuxTechnos")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.AuxTechnos", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->aux_technos);
        if (slot->aux_technos.count > 0) g_any_periodic_sw = true;
    }
    if (ini.Is_Present(sec, "SW.NegTechnos")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.NegTechnos", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->neg_technos);
        if (slot->neg_technos.count > 0) g_any_periodic_sw = true;
    }
    if (ini.Is_Present(sec, "EMPulse.Cannons")) {
        buf[0] = '\0';
        ini.Get_String(sec, "EMPulse.Cannons", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->empulse_cannons);
    }
    if (ini.Is_Present(sec, "EMPulse.TargetSelf")) {
        buf[0] = '\0';
        ini.Get_String(sec, "EMPulse.TargetSelf", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->empulse_target_self = (b == 1);
    }
    read_name_key(ini, sec, "ParaDrop.Aircraft", slot->paradrop_aircraft);
    if (ini.Is_Present(sec, "ParaDrop.Types")) {
        buf[0] = '\0';
        ini.Get_String(sec, "ParaDrop.Types", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->paradrop_types);
    }
    read_int_list_key(ini, sec, "ParaDrop.Num", &slot->paradrop_num);
    if (ini.Is_Present(sec, "ParaDrop.Count")) {
        int pc = ini.Get_Int(sec, "ParaDrop.Count", 1);
        slot->paradrop_count = pc > 0 ? pc : 1;
    }
    read_name_key(ini, sec, "SpyPlane.Type", slot->spyplane_type);
    if (ini.Is_Present(sec, "SpyPlane.Count")) {
        slot->spyplane_count = ini.Get_Int(sec, "SpyPlane.Count", slot->spyplane_count);
    }
    if (ini.Is_Present(sec, "DropPod.Types")) {
        buf[0] = '\0';
        ini.Get_String(sec, "DropPod.Types", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->droppod_types);
    }
    if (ini.Is_Present(sec, "DropPod.Minimum")) {
        slot->droppod_min = ini.Get_Int(sec, "DropPod.Minimum", slot->droppod_min);
    }
    if (ini.Is_Present(sec, "DropPod.Maximum")) {
        slot->droppod_max = ini.Get_Int(sec, "DropPod.Maximum", slot->droppod_max);
    }
    read_name_key(ini, sec, "Nuke.Payload", slot->nuke_payload);
    if (ini.Is_Present(sec, "Nuke.SiloLaunch")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Nuke.SiloLaunch", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->nuke_silo_launch = b;
    }
    read_name_key(ini, sec, "Nuke.PsiWarning", slot->nuke_psi_warning);
    if (ini.Is_Present(sec, "Lightning.Duration")) {
        slot->lightning_duration = ini.Get_Int(sec, "Lightning.Duration", slot->lightning_duration);
    }
    if (ini.Is_Present(sec, "Lightning.Deferment")) {
        slot->lightning_deferment = ini.Get_Int(sec, "Lightning.Deferment", slot->lightning_deferment);
    }
    if (ini.Is_Present(sec, "Mutate.Explosion")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Mutate.Explosion", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->mutate_explosion = b;
    }
    if (ini.Is_Present(sec, "Battery.Power")) {
        slot->battery_power = ini.Get_Int(sec, "Battery.Power", slot->battery_power);
    }
    read_name_key(ini, sec, "Detonate.Warhead", slot->detonate_warhead);
    read_name_key(ini, sec, "Detonate.Weapon", slot->detonate_weapon);
    if (ini.Is_Present(sec, "Detonate.Damage")) {
        slot->detonate_damage = ini.Get_Int(sec, "Detonate.Damage", slot->detonate_damage);
        slot->detonate_damage_set = true;
    }
    if (ini.Is_Present(sec, "Detonate.AtFirer")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Detonate.AtFirer", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->detonate_at_firer = (b == 1);
    }
    if (ini.Is_Present(sec, "LimboDelivery.Types")) {
        buf[0] = '\0';
        ini.Get_String(sec, "LimboDelivery.Types", "", buf, sizeof(buf));
        parse_name_list(buf, &slot->limbo_delivery_types);
    }
    read_int_list_key(ini, sec, "LimboDelivery.IDs", &slot->limbo_delivery_ids);
    if (ini.Is_Present(sec, "LimboDelivery.RollChances")) {
        buf[0] = '\0';
        ini.Get_String(sec, "LimboDelivery.RollChances", "", buf, sizeof(buf));
        slot->limbo_roll_chances.count = yr_mod_sw::parse_roll_chances(
            buf, slot->limbo_roll_chances.values, kMaxList);
    }
    read_int_list_key(ini, sec, "SW.Group", &slot->sw_groups);
    read_int_list_key(ini, sec, "LimboKill.IDs", &slot->limbo_kill_ids);
    read_int_list_key(ini, sec, "LimboKill.Counts", &slot->limbo_kill_counts);
    if (ini.Is_Present(sec, "LimboKill.AffectsHouse")) {
        buf[0] = '\0';
        ini.Get_String(sec, "LimboKill.AffectsHouse", "", buf, sizeof(buf));
        slot->limbo_kill_house_mask = yr_mod_sw::parse_affected_house_mask(buf);
    }
    if (ini.Is_Present(sec, "SW.Next.RealLaunch")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Next.RealLaunch", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->next_real_launch = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.Link")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Link", "", buf, sizeof(buf));
        parse_fixed_name_array(buf, slot->link_sw, kMaxNext, &slot->link_sw_count);
    }
    if (ini.Is_Present(sec, "SW.Link.Grant")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Link.Grant", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->link_grant = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.Link.Ready")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Link.Ready", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->link_ready = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.Link.Reset")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Link.Reset", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->link_reset = (b == 1);
    }
    if (sw->Action == ACTION_NONE &&
        yr_mod_sw::parse_action_fallback(slot->raw_action, slot->custom_kind,
                                         slot->manual_fire, slot->requires_target)) {
        ((SuperWeaponTypeClass *)sw)->Action = ACTION_PARA_DROP;
    }
}

void Yr_Mod_SW_Reset_Match(void)
{
    for (int i = 0; i < g_sw_count; ++i) {
        memset(g_sw[i].shots_fired, 0, sizeof(g_sw[i].shots_fired));
    }
    memset(g_limbo, 0, sizeof(g_limbo));
}

void Yr_Mod_SW_Reset_Rules(void)
{
    g_sw_count = 0;
    g_bldg_sw_count = 0;
    g_any_periodic_sw = false;
    memset(g_sw_by_id, 0, sizeof(g_sw_by_id));
    memset(g_bldg_sw_by_id, 0, sizeof(g_bldg_sw_by_id));
    memset(g_limbo, 0, sizeof(g_limbo));
}

int Yr_Mod_SW_Needs_Periodic_Refresh(void)
{
    return (ra2port_mod_active() && g_any_periodic_sw) ? 1 : 0;
}

void Yr_Mod_SW_Read_Building_INI(BuildingTypeClass const *btype, CCINIClass const &ini)
{
    if (!ra2port_mod_active() || !btype) return;
    char const *sec = btype->Name();
    if (!sec || !*sec || !ini.Is_Present(sec, "SuperWeapons")) return;
    char buf[1024];
    buf[0] = '\0';
    ini.Get_String(sec, "SuperWeapons", "", buf, sizeof(buf));
    if (!buf[0]) return;
    BldgSWData *slot = get_bldg_sw(btype, true);
    if (!slot) return;
    parse_fixed_name_array(buf, slot->sw_names, kMaxSWPerBldg, &slot->count);
    memset(slot->grant_mask, 0, sizeof(slot->grant_mask));
    slot->resolved = false;
}

int Yr_Mod_SW_Building_Grants(BuildingTypeClass const *btype, int sw_idx)
{
    if (!ra2port_mod_active() || !btype || sw_idx < 0 || sw_idx >= kMaxSW || sw_idx >= SuperWeaponTypes.Count()) return 0;
    BldgSWData *slot = get_bldg_sw(btype, false);
    if (!slot || slot->count <= 0) return 0;
    if (!slot->resolved) {
        memset(slot->grant_mask, 0, sizeof(slot->grant_mask));
        for (int i = 0; i < slot->count; ++i) {
            for (int j = 0; j < SuperWeaponTypes.Count() && j < kMaxSW; ++j) {
                SuperWeaponTypeClass const *swt = SuperWeaponTypes[j];
                if (swt && swt->Name() && stricmp(slot->sw_names[i], swt->Name()) == 0) {
                    slot->grant_mask[j >> 6] |= (1ULL << (j & 63));
                    break;
                }
            }
        }
        slot->resolved = true;
    }
    return ((slot->grant_mask[sw_idx >> 6] & (1ULL << (sw_idx & 63))) != 0) ? 1 : 0;
}

int Yr_Mod_SW_Always_Granted(SuperWeaponTypeClass const *sw)
{
    if (!ra2port_mod_active() || !sw) return 0;
    SWExtData *slot = get_sw(sw, false);
    return (slot && slot->always_granted) ? 1 : 0;
}

int Yr_Mod_SW_Is_Available(HouseClass const *house, SuperWeaponTypeClass const *sw)
{
    if (!ra2port_mod_active() || !house || !sw) return 1;

    // Unconditionally enforce vanilla AuxBuilding= even for SuperWeapons= plural grants.
    if (sw->AuxBuilding != NULL && house->ABQuantity.Value(sw->AuxBuilding->HeapID) <= 0) {
        bool has_upgrade = false;
        if (sw->AuxBuilding->PowersUpBuilding[0] != '\0') {
            for (int bidx = house->Buildings.Count() - 1; bidx >= 0; --bidx) {
                BuildingClass *b = house->Buildings[bidx];
                if (!b || b->House != house || b->IsInLimbo || !b->IsActive) continue;
                for (int lvl = 0; lvl < BUILDING_UPGRADE_MAX; ++lvl) {
                    if (b->Upgrades[lvl] == sw->AuxBuilding) {
                        has_upgrade = true;
                        break;
                    }
                }
                if (has_upgrade) break;
            }
        }
        if (!has_upgrade) return 0;
    }

    SWExtData *slot = get_sw(sw, false);
    if (!slot) return 1;
    if (slot->max_count == 0) return 0;

    ensure_sw_gates_resolved(slot);

    int hidx = house_shot_slot(house);
    int fired = (hidx >= 0) ? slot->shots_fired[hidx] : 0;
    bool has_aux = slot->aux_buildings.count > 0;
    bool any_aux = has_aux && house_owns_any_ref(house, slot->res_aux_bldgs, slot->res_aux_bldgs_count);
    bool any_neg = (slot->res_neg_bldgs_count > 0) && house_owns_any_ref(house, slot->res_neg_bldgs, slot->res_neg_bldgs_count);
    bool has_req = slot->req_houses.count > 0;
    bool in_req = has_req && house_matches_resolved_mask(house, slot->req_houses_mask, slot->req_all, slot->req_houses);
    bool in_forbid = (slot->forbid_houses.count > 0) && house_matches_resolved_mask(house, slot->forbid_houses_mask, slot->forbid_all, slot->forbid_houses);
    bool has_des = slot->designators.count > 0;
    bool any_des = has_des && house_owns_any_ref(house, slot->res_designators, slot->res_designators_count);
    bool allow_ai = slot->allow_ai;
    if (!house->Is_Human_Player()) {
        int diff = (int)house->Difficulty;
        if (diff >= 0 && diff < 3 && slot->allow_ai_diff[diff] >= 0) {
            allow_ai = (slot->allow_ai_diff[diff] == 1);
        }
    }
    if (slot->tech_level > 0 && house->Control.TechLevel < slot->tech_level) {
        return 0;
    }
    if (slot->aux_technos.count > 0 && !house_owns_any_ref(house, slot->res_aux_techs, slot->res_aux_techs_count)) {
        return 0;
    }
    if (slot->res_neg_techs_count > 0 && house_owns_any_ref(house, slot->res_neg_techs, slot->res_neg_techs_count)) {
        return 0;
    }

    return yr_mod_sw::sw_passes_full_gates(
        house->Is_Human_Player(), slot->allow_player, allow_ai,
        slot->max_shots, fired,
        has_aux, any_aux, any_neg, has_req, in_req, in_forbid,
        has_des, any_des) ? 1 : 0;
}

void Yr_Mod_SW_On_Grant(SuperClass *super, bool announce)
{
    if (!ra2port_mod_active() || !super || !super->Class) return;
    SWExtData *slot = get_sw(super->Class, false);
    if (slot && slot->initial_ready) {
        super->Forced_Charge(announce);
    }
}

int Yr_Mod_SW_Show_Cameo(SuperWeaponTypeClass const *sw)
{
    if (!ra2port_mod_active() || !sw) return 1;
    SWExtData *slot = get_sw(sw, false);
    return (!slot || slot->show_cameo) ? 1 : 0;
}

int Yr_Mod_SW_Play_Ready_EVA(SuperWeaponTypeClass const *sw)
{
    if (!ra2port_mod_active() || !sw) return 0;
    SWExtData *slot = get_sw(sw, false);
    if (!slot || !slot->eva_ready[0]) return 0;
    VoxClass::Play(slot->eva_ready);
    return 1;
}

int Yr_Mod_SW_Play_Select_EVA(SuperWeaponTypeClass const *sw)
{
    if (!ra2port_mod_active() || !sw) return 0;
    SWExtData *slot = get_sw(sw, false);
    if (!slot || !slot->eva_select[0]) return 0;
    VoxClass::Play(slot->eva_select);
    return 1;
}

int Yr_Mod_SW_Play_Impatient_EVA(SuperWeaponTypeClass const *sw)
{
    if (!ra2port_mod_active() || !sw) return 0;
    SWExtData *slot = get_sw(sw, false);
    if (!slot || !slot->eva_impatient[0]) return 0;
    VoxClass::Play(slot->eva_impatient);
    return 1;
}

int Yr_Mod_SW_Tab_Index(int sw_id)
{
    if (!ra2port_mod_active() || sw_id < 0 || sw_id >= SuperWeaponTypes.Count()) return 1;
    SWExtData *slot = get_sw(SuperWeaponTypes[sw_id], false);
    return slot ? yr_mod_sw::clamp_tab_index(slot->tab_index) : 1;
}

int Yr_Mod_SW_Cameo_Priority(int sw_id)
{
    if (!ra2port_mod_active() || sw_id < 0 || sw_id >= SuperWeaponTypes.Count()) return 0;
    SWExtData *slot = get_sw(SuperWeaponTypes[sw_id], false);
    return slot ? slot->cameo_priority : 0;
}

int Yr_Mod_SW_Timer_Priority(SuperWeaponTypeClass const *sw)
{
    if (!ra2port_mod_active() || !sw) return 0;
    SWExtData *slot = get_sw(sw, false);
    return slot ? slot->show_timer_priority : 0;
}

int Yr_Mod_SW_Name_Readiness(SuperClass const *super, wchar_t const **out_text)
{
    if (!ra2port_mod_active() || !super || !super->Class || !out_text) return 0;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot) return 0;
    SWTextOverride const *ov = NULL;
    if (super->IsSuspended) {
        ov = &slot->text_hold;
    } else if (super->Class->UseChargeDrain && super->ChargeDrainState == SuperClass::CHARGING) {
        ov = &slot->text_charging;
    } else if (super->IsReady) {
        ov = &slot->text_ready;
    } else {
        ov = &slot->text_preparing;
    }
    if (!ov || !ov->present) return 0;
    if (ov->is_empty) {
        *out_text = NULL;
        return 1;
    }
    if (ov->is_nostr) {
        static wchar_t s_buf[4][64];
        static int s_idx = 0;
        wchar_t *dst = s_buf[s_idx];
        s_idx = (s_idx + 1) & 3;
        size_t i = 0;
        while (ov->key[i] && i < 63) {
            dst[i] = (wchar_t)(unsigned char)ov->key[i];
            ++i;
        }
        dst[i] = L'\0';
        *out_text = dst;
        return 1;
    }
    *out_text = StringTable::LoadString(ov->key, NULL, __FILE__, __LINE__);
    return 1;
}

int Yr_Mod_SW_Fire_Immediate_Cell(SuperClass const *super, Cell *out_cell)
{
    if (!ra2port_mod_active() || !super || !super->Class) return 0;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot) return 0;
    if (!yr_mod_sw::should_fire_immediately(slot->use_ai_targeting, slot->requires_target,
                                            slot->ai_target_self, slot->custom_kind)) {
        return 0;
    }
    Cell picked(0, 0);
    if (super->House) {
        int sw_id = super->Class->HeapID;
        bool found = false;
        for (int i = 0; i < super->House->Buildings.Count(); ++i) {
            BuildingClass *b = super->House->Buildings[i];
            if (!b || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || !b->Class) continue;
            if (b->FirstActiveSWIdx() == sw_id || b->SecondActiveSWIdx() == sw_id ||
                Yr_Mod_SW_Building_Grants(b->Class, sw_id)) {
                picked = b->Center_Coord().As_Cell();
                found = true;
                break;
            }
        }
        if (!found && super->House->BaseCenter != CELL_NONE) {
            picked = super->House->BaseCenter;
            found = true;
        }
        if (!found) {
            for (int i = 0; i < super->House->Buildings.Count(); ++i) {
                BuildingClass *b = super->House->Buildings[i];
                if (b && b->IsActive && !b->IsInLimbo && b->Strength > 0) {
                    picked = b->Center_Coord().As_Cell();
                    break;
                }
            }
        }
    }
    if (out_cell) *out_cell = picked;
    return 1;
}

ActionType Yr_Mod_SW_What_Action(int sw_id, Cell const &cell, ObjectClass *object)
{
    if (sw_id < 0 || sw_id >= SuperWeaponTypes.Count() || !SuperWeaponTypes[sw_id]) {
        return ACTION_NONE;
    }
    SuperWeaponTypeClass *swt = SuperWeaponTypes[sw_id];
    if (ra2port_mod_active()) {
        SWExtData *slot = get_sw(swt, false);
        if (slot && !slot->fire_into_shroud && !Map[cell].IsMapped) {
            return ACTION_NONE;
        }
    }
    return swt->What_Action(cell, object);
}

int Yr_Mod_SW_Try_ParaDrop(SuperClass *super, Cell const &cell)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return 0;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot || slot->paradrop_types.count <= 0) return 0;
    AircraftType plane = AircraftTypeClass::From_Name(
        slot->paradrop_aircraft[0] ? slot->paradrop_aircraft : "PDPLANE");
    if (plane == -1) plane = AircraftTypeClass::From_Name("PDPLANE");
    CellClass *cellptr = &Map[cell];
    if (cellptr == NULL || cellptr == &InvalidCell) return 1;
    int planes = slot->paradrop_count > 0 ? slot->paradrop_count : 1;
    for (int i = 0; i < slot->paradrop_types.count; ++i) {
        int num = (i < slot->paradrop_num.count && slot->paradrop_num.values[i] > 0)
                      ? slot->paradrop_num.values[i] : 1;
        InfantryTypeClass *it = find_inf_type(slot->paradrop_types.names[i]);
        if (it && plane != -1) {
            Create_Paradrop_Planes(super->House, plane, planes, MISSION_PARADROP_APPROACH,
                                   cellptr, NULL, it->HeapID, num);
            continue;
        }
        for (int p = 0; p < planes; ++p) {
            for (int n = 0; n < num; ++n) {
                deliver_one_type(slot->paradrop_types.names[i], super->House, cell);
            }
        }
    }
    return 1;
}

int Yr_Mod_SW_Try_SpyPlane(SuperClass *super, Cell const &cell)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return 0;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot || (!slot->spyplane_type[0] && slot->spyplane_count <= 0)) return 0;
    AircraftType plane = AircraftTypeClass::From_Name(
        slot->spyplane_type[0] ? slot->spyplane_type : "SPYP");
    if (plane == -1) plane = AircraftTypeClass::From_Name("SPYP");
    CellClass *cellptr = &Map[cell];
    if (plane != -1 && cellptr != NULL && cellptr != &InvalidCell) {
        int count = slot->spyplane_count > 0 ? slot->spyplane_count : 1;
        for (int i = 0; i < count; ++i) {
            Create_Spy_Planes(super->House, plane, 1, MISSION_SPYPLANE_APPROACH, cellptr, NULL);
        }
    }
    return 1;
}

int Yr_Mod_SW_Try_Nuke(SuperClass *super, Cell const &cell)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return 0;
    SWExtData *slot = get_sw(super->Class, false);
    bool has_override = slot && (slot->nuke_payload[0] || slot->nuke_silo_launch == 0);
    if (!has_override && !super->Class->Weapon) return 0;
    WeaponTypeClass *wtype = NULL;
    if (slot && slot->nuke_payload[0]) wtype = find_weapon_type(slot->nuke_payload);
    if (!wtype) wtype = (WeaponTypeClass *)super->Class->Weapon;
    if (!wtype) wtype = find_weapon_type("NukePayload");
    if (!wtype || !wtype->Bullet) return 0;

    bool try_silo = (!slot || slot->nuke_silo_launch != 0) && !super->Is_One_Time();
    if (try_silo) {
        for (int index = 0; index < BuildingTypes.Count(); index++) {
            BuildingTypeClass const *btype = BuildingTypes[index];
            if (btype && btype->IsNukeSilo &&
                (btype->SuperWeapon == super->Class->HeapID || btype->SuperWeapon2 == super->Class->HeapID)) {
                BuildingClass *launchsite = super->House->Find_Building(StructType(index));
                if (launchsite) {
                    Coord start = cell.As_Coord();
                    start.Z = Map.Get_Height_GL(start);
                    launchsite->QueueMission(MISSION_MISSILE, false);
                    launchsite->Commence();
                    super->House->NukeDest = cell;
                    launchsite->LastSuperWeaponIndex = super->Class->Type;
                    VocClass::PlayIndexAtPos(Rule->DigSound, start, 0);
                    if (!Session.MultiplayerObserver) VoxClass::Play("EVA_NuclearMissileLaunched");
                    super->House->Production_Status_Changed();
                    return 1;
                }
                break;
            }
        }
    }

    Coord start = cell.As_Coord();
    start.Z = Map.Get_Height_GL(start);
    if (Map[cell].IsUnderBridge) start.Z += BRIDGE_LEPTON_HEIGHT;
    CellClass *cellptr = &Map[start];
    Coord launch(start.X, start.Y, start.Z + 20000);
    BulletClass *bullet = Create_Bullet(wtype->Bullet, cellptr, NULL, wtype->Attack,
                                        wtype->WarheadPtr, wtype->MaxSpeed, false);
    if (bullet != NULL) {
        bullet->Set_Weapon_Type(wtype);
        char const *psi = (slot && slot->nuke_psi_warning[0]) ? slot->nuke_psi_warning : "PSIWARN";
        HouseClass::PsiWarn(super->House, cellptr, bullet, psi);
        TVelocity3D<double> velocity(Dir256(DIR_N), Dir256(DIR_N), -100.0);
        bullet->Unlimbo(launch, velocity);
        if (!Session.MultiplayerObserver) VoxClass::Play("EVA_NuclearMissileLaunched");
        VocClass::PlayIndexAtPos(Rule->DigSound, start, 0);
    }
    super->House->Production_Status_Changed();
    return 1;
}

void Yr_Mod_SW_Lightning_Params(SuperWeaponTypeClass const *sw, int *duration, int *deferment)
{
    if (!ra2port_mod_active() || !sw) return;
    SWExtData *slot = get_sw(sw, false);
    if (!slot) return;
    if (duration && slot->lightning_duration >= 0) *duration = slot->lightning_duration;
    if (deferment && slot->lightning_deferment >= 0) *deferment = slot->lightning_deferment;
}

int Yr_Mod_SW_Try_Mutate(SuperClass *super, Cell const &cell)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return 0;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot) return 0;
    if (slot->mutate_explosion < 0 && !slot->warhead_name[0] && !slot->has_range) return 0;
    Coord coord = Map[cell].Center_Coord();
    if (Map[cell].IsUnderBridge) coord.Z += BRIDGE_LEPTON_HEIGHT;
    new AnimClass(Rule->IonBlast, coord + Coord(0, 0, 5), 0, 1, ShapeFlags_Type(0x600), 0, false);
    if (!Session.MultiplayerObserver) VoxClass::Play("EVA_GeneticMutatorActivated");
    VocClass::PlayIndexAtPos(Rule->GeneticMutatorActivateSound, coord, 0);
    WarheadTypeClass const *wh = slot->warhead_name[0] ? find_warhead(slot->warhead_name) : NULL;
    bool explode = (slot->mutate_explosion >= 0) ? (slot->mutate_explosion == 1) : Rule->MutateExplosion;
    if (explode) {
        Explosion_Damage(coord, slot->damage > 0 ? slot->damage : 10000, NULL,
                         wh ? wh : Rule->MutateExplosionWarhead, false, super->House);
    } else {
        double rx = 1.5, ry = 1.5;
        effective_range(slot, super->Class, &rx, &ry);
        WarheadTypeClass const *use_wh = wh ? wh : Rule->MutateWarhead;
        for (int i = Infantry.Count() - 1; i >= 0; --i) {
            InfantryClass *inf = Infantry[i];
            if (!inf || !inf->IsActive || inf->IsInLimbo || inf->Strength <= 0) continue;
            if (slot->affects_house_mask != 0u && inf->House &&
                !house_matches_affected_mask(super->House, inf->House, slot->affects_house_mask)) {
                continue;
            }
            Cell ic = inf->Center_Coord().As_Cell();
            if (!yr_mod_sw::sw_in_range(ic.X - cell.X, ic.Y - cell.Y, rx, ry)) continue;
            int dmg = slot->damage > 0 ? slot->damage : inf->Techno_Type_Class()->MaxStrength;
            inf->Take_Damage(dmg, 0, use_wh, NULL, true, false, super->House);
        }
    }
    return 1;
}

int Yr_Mod_SW_Protect_Override(SuperClass *super, Cell const &cell, bool default_force_shield)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return 0;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot || (slot->protect_duration <= 0 && !slot->has_range)) return 0;
    int dur = slot->protect_duration > 0 ? slot->protect_duration
        : (default_force_shield ? (int)Rule->ForceShieldDuration : (int)Rule->IronCurtainDuration);
    double rx = default_force_shield ? (double)Rule->ForceShieldRadius : 1.5;
    double ry = rx;
    effective_range(slot, super->Class, &rx, &ry);
    bool fs = default_force_shield || slot->protect_force_shield;
    for (int i = 0; i < Buildings.Count(); ++i) apply_protect_to_list(Buildings[i], super->House, cell, rx, ry, dur, fs, slot->affects_house_mask);
    if (!default_force_shield) {
        for (int i = 0; i < Units.Count(); ++i) apply_protect_to_list(Units[i], super->House, cell, rx, ry, dur, fs, slot->affects_house_mask);
        for (int i = 0; i < Infantry.Count(); ++i) apply_protect_to_list(Infantry[i], super->House, cell, rx, ry, dur, fs, slot->affects_house_mask);
        for (int i = 0; i < Aircraft.Count(); ++i) apply_protect_to_list(Aircraft[i], super->House, cell, rx, ry, dur, fs, slot->affects_house_mask);
    }
    return 1;
}

void Yr_Mod_SW_Tick_AutoFire(SuperClass *super)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return;
    if (!super->Is_Present() || !super->Is_Ready() || super->IsSuspended) return;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot || !slot->auto_fire) return;
    if (!yr_mod_sw::sw_deferment_elapsed(Frame, super->ReadyFrame, slot->deferment)) return;
    if (!Yr_Mod_SW_Is_Available(super->House, super->Class)) return;

    static bool s_autofire_busy = false;
    if (s_autofire_busy) return;

    Cell target = CELL_NONE;
    if (slot->designators.count > 0) {
        if (!find_house_designator_cell(super->House, slot->designators, &target)) return;
    }
    if (target == CELL_NONE) target = super->House->BaseCenter;
    if (target == CELL_NONE) {
        for (int i = 0; i < super->House->Buildings.Count(); ++i) {
            BuildingClass *b = super->House->Buildings[i];
            if (b && b->IsActive && !b->IsInLimbo && b->Strength > 0) {
                target = b->Center_Coord().As_Cell();
                break;
            }
        }
    }
    if (target == CELL_NONE) return;

    s_autofire_busy = true;
    super->Discharged(false, target);
    s_autofire_busy = false;
}

void Yr_Mod_SW_On_AI_Ready(SuperClass *super)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot || !slot->auto_fire) return;
    if (slot->deferment <= 0) {
        Yr_Mod_SW_Tick_AutoFire(super);
    }
}

int Yr_Mod_SW_Check_Afford_At(SuperClass *super, Cell const *target_cell)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return 1;
    if (!Yr_Mod_SW_Is_Available(super->House, super->Class)) return 0;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot) return 1;
    if (sw_is_inhibited(slot, super->House, target_cell)) return 0;
    if (target_cell && !sw_within_launch_site_range(slot, super, *target_cell)) return 0;
    if (slot->money_amount == 0) return 1;

    int avail = (int)super->House->Available_Money();
    if (!yr_mod_sw::can_afford(avail, slot->money_amount)) {
        if (super->House->Is_Human_Player()) {
            VoxClass::Play(slot->eva_insuff_funds[0] ? slot->eva_insuff_funds : "EVA_InsufficientFunds");
        }
        return 0;
    }
    if (slot->money_amount < 0) {
        super->House->Spend_Money(-slot->money_amount);
    } else {
        super->House->Refund_Money(slot->money_amount);
    }
    return 1;
}

int Yr_Mod_SW_Check_Afford(SuperClass *super)
{
    return Yr_Mod_SW_Check_Afford_At(super, NULL);
}

void Yr_Mod_SW_Post_Launch(SuperClass *super, Cell const &cell)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot) return;

    Coord coord = Map[cell].Center_Coord();
    if (slot->activation_sound_index >= 0) {
        VocClass::PlayIndexAtPos(slot->activation_sound_index, coord, 0);
    }
    if (slot->sound_index >= 0) {
        VocClass::PlayIndexAtPos(slot->sound_index, coord, 0);
    }
    if (slot->anim) {
        new AnimClass(slot->anim, coord, 0, 1, ShapeFlags_Type(0x600), 0, false);
    }
    if (slot->eva_activated[0]) {
        VoxClass::Play(slot->eva_activated);
    }
    if (slot->eva_detected[0] && super->House != PlayerPtr) {
        VoxClass::Play(slot->eva_detected);
    }
    if (slot->create_radar_event) {
        RadarEventClass::Create(RADAREVENT_SUPERWEAPON_ACTIVATED, cell);
    }

    // Ares GenericWarhead
    if (slot->custom_kind == (int)yr_mod_sw::SW_KIND_GENERIC_WARHEAD ||
        (super->Class->Type == SUPER_NONE && slot->warhead_name[0])) {
        WarheadTypeClass const *wh = find_warhead(slot->warhead_name);
        if (wh) {
            Explosion_Damage(coord, slot->damage, NULL, wh, false, super->House);
        }
    }

    // Ares UnitDelivery
    if (slot->custom_kind == (int)yr_mod_sw::SW_KIND_UNIT_DELIVERY && slot->deliver_types.count > 0) {
        HouseClass *target_house = resolve_deliver_owner(super->House, slot->deliver_owner);
        if (target_house) {
            for (int i = 0; i < slot->deliver_types.count; ++i) {
                deliver_one_type(slot->deliver_types.names[i], target_house, cell);
            }
        }
    }

    // Ares Protect (Iron Curtain / Force Shield area)
    if (slot->custom_kind == (int)yr_mod_sw::SW_KIND_PROTECT) {
        int dur = slot->protect_duration > 0 ? slot->protect_duration
                                             : (Rule ? (int)Rule->IronCurtainDuration : 450);
        double rx = 3.0, ry = 3.0;
        effective_range(slot, super->Class, &rx, &ry);
        for (int i = 0; i < Units.Count(); ++i) apply_protect_to_list(Units[i], super->House, cell, rx, ry, dur, slot->protect_force_shield, slot->affects_house_mask);
        for (int i = 0; i < Infantry.Count(); ++i) apply_protect_to_list(Infantry[i], super->House, cell, rx, ry, dur, slot->protect_force_shield, slot->affects_house_mask);
        for (int i = 0; i < Buildings.Count(); ++i) apply_protect_to_list(Buildings[i], super->House, cell, rx, ry, dur, slot->protect_force_shield, slot->affects_house_mask);
        for (int i = 0; i < Aircraft.Count(); ++i) apply_protect_to_list(Aircraft[i], super->House, cell, rx, ry, dur, slot->protect_force_shield, slot->affects_house_mask);
    }

    // Ares SonarPulse (uncloak enemy units in range)
    if (slot->custom_kind == (int)yr_mod_sw::SW_KIND_SONAR_PULSE) {
        int delay = slot->sonar_delay > 0 ? slot->sonar_delay : 60;
        double rx = 6.0, ry = 6.0;
        effective_range(slot, super->Class, &rx, &ry);
        for (int i = 0; i < Units.Count(); ++i) apply_sonar_to_list(Units[i], super->House, cell, rx, ry, delay, slot->affects_house_mask);
        for (int i = 0; i < Infantry.Count(); ++i) apply_sonar_to_list(Infantry[i], super->House, cell, rx, ry, delay, slot->affects_house_mask);
        for (int i = 0; i < Buildings.Count(); ++i) apply_sonar_to_list(Buildings[i], super->House, cell, rx, ry, delay, slot->affects_house_mask);
        for (int i = 0; i < Aircraft.Count(); ++i) apply_sonar_to_list(Aircraft[i], super->House, cell, rx, ry, delay, slot->affects_house_mask);
    }

    // Ares Type=EMPulse (EMPulse.Cannons= / EMPulse.TargetSelf=)
    if (slot->custom_kind == (int)yr_mod_sw::SW_KIND_EMPULSE) {
        double min_sq = slot->range_min >= 0.0 ? slot->range_min * slot->range_min : -1.0;
        double max_sq = slot->range_max >= 0.0 ? slot->range_max * slot->range_max : -1.0;
        for (int i = super->House->Buildings.Count() - 1; i >= 0; --i) {
            BuildingClass *b = super->House->Buildings[i];
            if (!b || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || !b->Class) continue;
            bool match = (slot->empulse_cannons.count > 0)
                ? name_list_contains(slot->empulse_cannons, b->Class->Name())
                : b->Class->IsEMPulseCannon;
            if (!match) continue;
            Coord fire_coord = slot->empulse_target_self ? b->Center_Coord() : coord;
            if (!slot->empulse_target_self && (min_sq >= 0.0 || max_sq >= 0.0)) {
                Cell bc = b->Center_Coord().As_Cell();
                double dx = (double)(bc.X - cell.X);
                double dy = (double)(bc.Y - cell.Y);
                double dsq = dx * dx + dy * dy;
                if ((min_sq >= 0.0 && dsq < min_sq) || (max_sq >= 0.0 && dsq > max_sq)) continue;
            }
            WeaponTypeClass *w = b->PrimaryWeapon;
            if (w && w->WarheadPtr) {
                Explosion_Damage(fire_coord, w->Attack, b, w->WarheadPtr, false, super->House);
            }
        }
    }

    // Ares HunterSeeker (spawn HunterSeeker.Type near owned HunterSeeker.Buildings)
    if (slot->custom_kind == (int)yr_mod_sw::SW_KIND_HUNTER_SEEKER && slot->hs_type[0]) {
        Cell spawn_cell = cell;
        if (slot->hs_buildings.count > 0) {
            Cell found_bldg = CELL_NONE;
            if (find_house_designator_cell(super->House, slot->hs_buildings, &found_bldg)) {
                spawn_cell = found_bldg;
            }
        }
        if (spawn_cell == CELL_NONE) spawn_cell = super->House->BaseCenter;
        deliver_one_type(slot->hs_type, super->House, spawn_cell);
    }

    // Ares DropPod
    if (slot->custom_kind == (int)yr_mod_sw::SW_KIND_DROP_POD && slot->droppod_types.count > 0) {
        int lo = slot->droppod_min > 0 ? slot->droppod_min : 1;
        int hi = slot->droppod_max >= lo ? slot->droppod_max : lo;
        int count = (Scen && hi > lo) ? Scen->RandomNumber(lo, hi) : lo;
        for (int i = 0; i < count; ++i) {
            int pick = (Scen && slot->droppod_types.count > 1)
                           ? Scen->RandomNumber(0, slot->droppod_types.count - 1) : 0;
            deliver_one_type(slot->droppod_types.names[pick], super->House, cell);
        }
    }

    // Phobos Detonate.Warhead / Detonate.Weapon / Detonate.AtFirer
    if (slot->detonate_warhead[0] || slot->detonate_weapon[0]) {
        Coord det_coord = coord;
        if (slot->detonate_at_firer) {
            int sw_id = super->Class->HeapID;
            for (int i = 0; i < super->House->Buildings.Count(); ++i) {
                BuildingClass *b = super->House->Buildings[i];
                if (b && b->IsActive && !b->IsInLimbo && b->Strength > 0 &&
                    (b->FirstActiveSWIdx() == sw_id || b->SecondActiveSWIdx() == sw_id)) {
                    det_coord = b->Center_Coord();
                    break;
                }
            }
        }
        WarheadTypeClass const *wh = NULL;
        int dmg = 0;
        if (slot->detonate_weapon[0]) {
            WeaponTypeClass *wt = find_weapon_type(slot->detonate_weapon);
            if (wt) {
                wh = wt->WarheadPtr;
                dmg = wt->Attack;
            }
        }
        if (slot->detonate_warhead[0]) {
            wh = find_warhead(slot->detonate_warhead);
        }
        if (slot->detonate_damage_set) {
            dmg = slot->detonate_damage;
        }
        if (wh) {
            Explosion_Damage(det_coord, dmg, NULL, wh, false, super->House);
        }
    }

    // Phobos LimboDelivery / LimboKill
    if (slot->limbo_delivery_types.count > 0) {
        apply_limbo_delivery(super->House, slot);
    }
    if (slot->limbo_kill_ids.count > 0) {
        apply_limbo_kill(super->House, slot);
    }

    // Track SW.Shots per house and revoke once exhausted.
    int hidx = house_shot_slot(super->House);
    if (hidx >= 0) {
        ++slot->shots_fired[hidx];
        if (slot->max_shots > 0 && slot->shots_fired[hidx] >= slot->max_shots) {
            super->Lose();
            super->House->IsRecalcNeeded = true;
        }
    }

    // Phobos SW.Group: reset any other present SW sharing a non-zero group ID.
    if (slot->sw_groups.count > 0) {
        for (int j = 0; j < super->House->SuperWeapon.Count(); ++j) {
            SuperClass *other = super->House->SuperWeapon[j];
            if (!other || other == super || !other->Is_Present() || !other->Class) continue;
            SWExtData *oslot = get_sw(other->Class, false);
            if (!oslot || oslot->sw_groups.count <= 0) continue;
            bool shared = false;
            for (int a = 0; a < slot->sw_groups.count && !shared; ++a) {
                int ga = slot->sw_groups.values[a];
                if (ga == 0) continue;
                for (int b = 0; b < oslot->sw_groups.count; ++b) {
                    if (oslot->sw_groups.values[b] == ga) {
                        shared = true;
                        break;
                    }
                }
            }
            if (shared) {
                other->Reset();
            }
        }
    }

    // Phobos SW.Link (grant/ready/reset linked superweapons)
    if (slot->link_sw_count > 0) {
        for (int i = 0; i < slot->link_sw_count; ++i) {
            for (int j = 0; j < super->House->SuperWeapon.Count(); ++j) {
                SuperClass *lnk = super->House->SuperWeapon[j];
                if (!lnk || !lnk->Class || stricmp(lnk->Class->Name(), slot->link_sw[i]) != 0) continue;
                bool was_present = lnk->Is_Present();
                if (slot->link_grant && !was_present) {
                    bool show = Yr_Mod_SW_Show_Cameo(lnk->Class) != 0;
                    lnk->Grant(false, super->House == PlayerPtr && show, false);
                    if (super->House == PlayerPtr && show) {
                        Map.Add(RTTI_SPECIAL, j);
                        Map.RepaintSidebar(Yr_Mod_SW_Tab_Index(lnk->Class->Fetch_Heap_ID()));
                    }
                }
                if (lnk->Is_Present()) {
                    if (slot->link_reset) {
                        lnk->Reset();
                    } else if (slot->link_ready) {
                        lnk->Forced_Charge(super->House == PlayerPtr);
                    }
                }
                break;
            }
        }
    }

    // Phobos SW.Next chain (recursion-depth guarded, honors SW.Next.RealLaunch)
    if (slot->next_sw_count > 0) {
        static int s_sw_next_depth = 0;
        if (s_sw_next_depth < 4) {
            ++s_sw_next_depth;
            for (int i = 0; i < slot->next_sw_count; ++i) {
                for (int j = 0; j < super->House->SuperWeapon.Count(); ++j) {
                    SuperClass *next = super->House->SuperWeapon[j];
                    if (!next || !next->Class || stricmp(next->Class->Name(), slot->next_sw[i]) != 0) continue;
                    if (!slot->next_real_launch) {
                        bool old_ready = next->IsReady;
                        next->Launch(cell, false);
                        next->IsReady = old_ready;
                    } else if (next->Is_Present() && next->Is_Ready() && !next->IsSuspended) {
                        if (Yr_Mod_SW_Check_Afford_At(next, &cell)) {
                            next->Launch(cell, false);
                            Yr_Mod_SW_Post_Launch(next, cell);
                        }
                    }
                    break;
                }
            }
            --s_sw_next_depth;
        }
    }
}

int Yr_Mod_SW_Psychic_Reveal_Radius(SuperWeaponTypeClass const *sw, int fallback)
{
    if (!ra2port_mod_active() || !sw) return fallback;
    SWExtData *slot = get_sw(sw, false);
    if (!slot || !slot->has_range) return fallback;
    int r = (int)slot->range_x;
    return r == 0 ? fallback : r;
}
