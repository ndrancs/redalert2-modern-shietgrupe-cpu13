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
#include "yr_mod_sw_helpers.hpp"

#include <stdio.h>
#include <string.h>

extern "C" int ra2port_mod_active();

namespace {

static const int kMaxSW = 1024;
static const int kMaxList = 32;
static const int kMaxNext = 8;
static const int kMaxBldgSW = 1024;
static const int kMaxSWPerBldg = 32;
static const int kMaxHousesTrack = 32;
static const int kNameLen = 32;

struct NameList {
    char names[kMaxList][kNameLen];
    int count;
};

struct BldgSWData {
    BuildingTypeClass const *btype;
    char sw_names[kMaxSWPerBldg][kNameLen];
    int count;
};

struct SWExtData {
    SuperWeaponTypeClass const *sw;
    bool initial_ready;
    bool show_cameo;
    bool auto_fire;
    bool always_granted;
    bool allow_player;
    bool allow_ai;
    int max_shots;
    int deferment;
    int shots_fired[kMaxHousesTrack];
    int money_amount;
    int sound_index;
    int activation_sound_index;
    AnimTypeClass const *anim;
    char eva_ready[48];
    char eva_activated[48];
    int custom_kind;          // yr_mod_sw::CustomSWKind
    char warhead_name[kNameLen];
    int damage;
    double range_x;
    double range_y;
    bool has_range;
    int protect_duration;
    bool protect_force_shield;
    int sonar_delay;
    int deliver_owner;        // 0=invoker, 1=Neutral, 2=Special, 3=Civilian
    char hs_type[kNameLen];
    NameList hs_buildings;
    NameList designators;
    NameList aux_buildings;
    NameList neg_buildings;
    NameList inhibitors;
    NameList req_houses;
    NameList forbid_houses;
    NameList deliver_types;
    char next_sw[kMaxNext][kNameLen];
    int next_sw_count;
};

SWExtData g_sw[kMaxSW];
int g_sw_count = 0;

BldgSWData g_bldg_sw[kMaxBldgSW];
int g_bldg_sw_count = 0;

SWExtData *get_sw(SuperWeaponTypeClass const *sw, bool create)
{
    if (!sw) return NULL;
    for (int i = 0; i < g_sw_count; ++i) {
        if (g_sw[i].sw == sw) return &g_sw[i];
    }
    if (!create || g_sw_count >= kMaxSW) return NULL;
    SWExtData *slot = &g_sw[g_sw_count++];
    memset(slot, 0, sizeof(*slot));
    slot->sw = sw;
    slot->show_cameo = true;
    slot->allow_player = true;
    slot->allow_ai = true;
    slot->max_shots = -1;
    slot->sound_index = -1;
    slot->activation_sound_index = -1;
    slot->sonar_delay = 60;
    return slot;
}

BldgSWData *get_bldg_sw(BuildingTypeClass const *btype, bool create)
{
    if (!btype) return NULL;
    for (int i = 0; i < g_bldg_sw_count; ++i) {
        if (g_bldg_sw[i].btype == btype) return &g_bldg_sw[i];
    }
    if (!create || g_bldg_sw_count >= kMaxBldgSW) return NULL;
    BldgSWData *slot = &g_bldg_sw[g_bldg_sw_count++];
    memset(slot, 0, sizeof(*slot));
    slot->btype = btype;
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

bool sw_is_inhibited(SWExtData const *slot, HouseClass const *owner, Cell const *target_cell)
{
    if (!slot || !owner || slot->inhibitors.count <= 0) return false;
    for (int i = 0; i < Buildings.Count(); ++i) {
        BuildingClass *b = Buildings[i];
        if (!b || !b->IsActive || b->IsInLimbo || !b->Class || !b->House) continue;
        if (b->House == owner || owner->Is_Ally(b->House)) continue;
        bool match = false;
        for (int j = 0; j < slot->inhibitors.count; ++j) {
            if (stricmp(b->Class->Name(), slot->inhibitors.names[j]) == 0) {
                match = true;
                break;
            }
        }
        if (!match) continue;
        if (!slot->has_range || !target_cell) return true;
        Cell bc = b->Center_Coord().As_Cell();
        if (yr_mod_sw::sw_in_range(bc.X - target_cell->X, bc.Y - target_cell->Y, slot->range_x, slot->range_y)) {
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

void apply_protect_to_list(TechnoClass *t, HouseClass *owner, Cell const &center,
                           double rx, double ry, int duration, bool force_shield)
{
    if (!t || !t->IsActive || t->IsInLimbo || t->Strength <= 0 || !t->House) return;
    if (t->House != owner && !owner->Is_Ally(t->House)) return;
    Cell tc = t->Center_Coord().As_Cell();
    if (!yr_mod_sw::sw_in_range(tc.X - center.X, tc.Y - center.Y, rx, ry)) return;
    t->IronCurtain(duration, owner, force_shield);
}

void apply_sonar_to_list(TechnoClass *t, HouseClass *owner, Cell const &center,
                         double rx, double ry, int delay)
{
    if (!t || !t->IsActive || t->IsInLimbo || t->Strength <= 0 || !t->House) return;
    if (t->House == owner || owner->Is_Ally(t->House)) return;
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
        if (b >= 0) slot->always_granted = (b == 1);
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
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->allow_ai = (b == 1);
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
    read_eva_pair(ini, sec, "SW.EVA.Ready", "EVA.Ready", slot->eva_ready);
    read_eva_pair(ini, sec, "SW.EVA.Activated", "EVA.Activated", slot->eva_activated);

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
    if (slot->custom_kind != (int)yr_mod_sw::SW_KIND_NONE && sw->Action == ACTION_NONE) {
        ((SuperWeaponTypeClass *)sw)->Action = ACTION_PARA_DROP;
    }
}

void Yr_Mod_SW_Reset_Match(void)
{
    for (int i = 0; i < g_sw_count; ++i) {
        memset(g_sw[i].shots_fired, 0, sizeof(g_sw[i].shots_fired));
    }
}

void Yr_Mod_SW_Reset_Rules(void)
{
    g_sw_count = 0;
    g_bldg_sw_count = 0;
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
}

int Yr_Mod_SW_Building_Grants(BuildingTypeClass const *btype, int sw_idx)
{
    if (!ra2port_mod_active() || !btype || sw_idx < 0 || sw_idx >= SuperWeaponTypes.Count()) return 0;
    SuperWeaponTypeClass const *swt = SuperWeaponTypes[sw_idx];
    if (!swt) return 0;
    char const *sw_name = swt->Name();
    if (!sw_name || !*sw_name) return 0;
    BldgSWData *slot = get_bldg_sw(btype, false);
    if (!slot || slot->count <= 0) return 0;
    for (int i = 0; i < slot->count; ++i) {
        if (stricmp(slot->sw_names[i], sw_name) == 0) return 1;
    }
    return 0;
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
    SWExtData *slot = get_sw(sw, false);
    if (!slot) return 1;

    if (slot->always_granted && sw->AuxBuilding != NULL &&
        house->ABQuantity.Value(sw->AuxBuilding->HeapID) <= 0) {
        return 0;
    }

    int hidx = house_shot_slot(house);
    int fired = (hidx >= 0) ? slot->shots_fired[hidx] : 0;
    bool has_aux = slot->aux_buildings.count > 0;
    bool any_aux = has_aux && house_owns_any_active_building(house, slot->aux_buildings);
    bool any_neg = (slot->neg_buildings.count > 0) && house_owns_any_active_building(house, slot->neg_buildings);
    bool has_req = slot->req_houses.count > 0;
    bool in_req = has_req && house_matches_name_list(house, slot->req_houses);
    bool in_forbid = (slot->forbid_houses.count > 0) && house_matches_name_list(house, slot->forbid_houses);
    bool has_des = slot->designators.count > 0;
    bool any_des = has_des && find_house_designator_cell(house, slot->designators, NULL);

    return yr_mod_sw::sw_passes_full_gates(
        house->Is_Human_Player(), slot->allow_player, slot->allow_ai,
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

int Yr_Mod_SW_Check_Afford(SuperClass *super)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return 1;
    if (!Yr_Mod_SW_Is_Available(super->House, super->Class)) return 0;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot) return 1;
    if (sw_is_inhibited(slot, super->House, NULL)) return 0;
    if (slot->money_amount == 0) return 1;

    int avail = (int)super->House->Available_Money();
    if (!yr_mod_sw::can_afford(avail, slot->money_amount)) {
        if (super->House->Is_Human_Player()) {
            VoxClass::Play("EVA_InsufficientFunds");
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
        double rx = slot->has_range ? slot->range_x : 3.0;
        double ry = slot->has_range ? slot->range_y : 3.0;
        for (int i = 0; i < Units.Count(); ++i) apply_protect_to_list(Units[i], super->House, cell, rx, ry, dur, slot->protect_force_shield);
        for (int i = 0; i < Infantry.Count(); ++i) apply_protect_to_list(Infantry[i], super->House, cell, rx, ry, dur, slot->protect_force_shield);
        for (int i = 0; i < Buildings.Count(); ++i) apply_protect_to_list(Buildings[i], super->House, cell, rx, ry, dur, slot->protect_force_shield);
        for (int i = 0; i < Aircraft.Count(); ++i) apply_protect_to_list(Aircraft[i], super->House, cell, rx, ry, dur, slot->protect_force_shield);
    }

    // Ares SonarPulse (uncloak enemy units in range)
    if (slot->custom_kind == (int)yr_mod_sw::SW_KIND_SONAR_PULSE) {
        int delay = slot->sonar_delay > 0 ? slot->sonar_delay : 60;
        double rx = slot->has_range ? slot->range_x : 6.0;
        double ry = slot->has_range ? slot->range_y : 6.0;
        for (int i = 0; i < Units.Count(); ++i) apply_sonar_to_list(Units[i], super->House, cell, rx, ry, delay);
        for (int i = 0; i < Infantry.Count(); ++i) apply_sonar_to_list(Infantry[i], super->House, cell, rx, ry, delay);
        for (int i = 0; i < Buildings.Count(); ++i) apply_sonar_to_list(Buildings[i], super->House, cell, rx, ry, delay);
        for (int i = 0; i < Aircraft.Count(); ++i) apply_sonar_to_list(Aircraft[i], super->House, cell, rx, ry, delay);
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

    // Track SW.Shots per house and revoke once exhausted.
    int hidx = house_shot_slot(super->House);
    if (hidx >= 0) {
        ++slot->shots_fired[hidx];
        if (slot->max_shots > 0 && slot->shots_fired[hidx] >= slot->max_shots) {
            super->Lose();
            super->House->IsRecalcNeeded = true;
        }
    }

    // Phobos SW.Next chain (recursion-depth guarded)
    if (slot->next_sw_count > 0) {
        static int s_sw_next_depth = 0;
        if (s_sw_next_depth < 4) {
            ++s_sw_next_depth;
            for (int i = 0; i < slot->next_sw_count; ++i) {
                for (int j = 0; j < super->House->SuperWeapon.Count(); ++j) {
                    SuperClass *next = super->House->SuperWeapon[j];
                    if (next && next->Class && stricmp(next->Class->Name(), slot->next_sw[i]) == 0) {
                        next->Launch(cell, false);
                        break;
                    }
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
