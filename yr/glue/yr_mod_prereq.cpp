// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares [GenericPrerequisites] and [General] Prerequisite<Group> /
// Prerequisite<Group>Alternate support with installed-upgrade fallback.
// Every entry point is gated on ra2port_mod_active() so vanilla RA2/YR is
// unchanged. Pure C storage (no C++ STL headers) because yr_units_objs defines
// WIN32 under NDK libc++.
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "ccini.h"
#include "builtype.h"
#include "unittype.h"
#include "infatype.h"
#include "airctype.h"
#include "techtype.h"
#include "building.h"
#include "house.h"
#include "houstype.h"
#include "side.h"
#include "mission.h"
#include "_rules.h"
#include "rules.h"
#include "yr_mod_prereq_helpers.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" int ra2port_mod_active();

namespace {

static const int kMaxGroups = 512;  // 6 built-ins (-1..-6) + up to 506 custom (-7..-512)
static const int kMaxMembers = 64;
static const int kMaxAlts = 32;

enum AltKind {
    ALT_NONE = 0,
    ALT_BUILDING,
    ALT_UNIT,
    ALT_INFANTRY,
    ALT_AIRCRAFT,
};

struct AltEntry {
    int kind;
    int heap_id;
};

struct PrereqGroup {
    int id;  // negative code: -1..-6 built-in, -7.. custom
    char name[32];
    int members[kMaxMembers];
    int member_count;
    AltEntry alts[kMaxAlts];
    int alt_count;
};

PrereqGroup g_groups[kMaxGroups];
int g_group_count = 0;

static const int kMaxNegPrereqTypes = 4096;
static const int kNegPrereqHashMask = 8191;
static const int kMaxNegTokens = 16;

struct NegPrereqEntry {
    TechnoTypeClass const *type;
    char names[kMaxNegTokens][32];
    int raw_count;
    bool resolved;
    int entries[kMaxNegTokens];   // >= 0 building heap id, < 0 prereq group id
    int entry_count;
    AltEntry alts[kMaxNegTokens];
    int alt_count;
};

NegPrereqEntry g_neg_prereq[kMaxNegPrereqTypes];
int g_neg_prereq_hash[kNegPrereqHashMask + 1];  // 1-based index into g_neg_prereq, 0 = empty
int g_neg_prereq_count = 0;

static inline unsigned prereq_ptr_hash(void const *p)
{
    uintptr_t v = (uintptr_t)p;
    v ^= v >> 16;
    return (unsigned)((v >> 4) * 2654435761u);
}

NegPrereqEntry *find_neg_prereq(TechnoTypeClass const *type, bool create)
{
    if (!type) return NULL;
    if (!create && g_neg_prereq_count == 0) return NULL;
    unsigned idx = prereq_ptr_hash(type) & kNegPrereqHashMask;
    while (g_neg_prereq_hash[idx] != 0) {
        int slot_i = g_neg_prereq_hash[idx] - 1;
        if (g_neg_prereq[slot_i].type == type) return &g_neg_prereq[slot_i];
        idx = (idx + 1u) & kNegPrereqHashMask;
    }
    if (!create || g_neg_prereq_count >= kMaxNegPrereqTypes) return NULL;
    int slot_i = g_neg_prereq_count++;
    g_neg_prereq_hash[idx] = slot_i + 1;
    NegPrereqEntry *e = &g_neg_prereq[slot_i];
    memset(e, 0, sizeof(*e));
    e->type = type;
    return e;
}

void init_builtins()
{
    if (g_group_count > 0) return;
    static const char *const kBuiltins[6] = {
        "POWER", "FACTORY", "BARRACKS", "RADAR", "TECH", "PROC"
    };
    memset(g_groups, 0, sizeof(g_groups));
    for (int i = 0; i < 6; ++i) {
        g_groups[i].id = -(i + 1);
        strncpy(g_groups[i].name, kBuiltins[i], sizeof(g_groups[i].name) - 1);
    }
    g_group_count = 6;
}

int find_group_slot(char const *name)
{
    if (!name || !*name) return -1;
    init_builtins();
    for (int i = 0; i < g_group_count; ++i) {
        if (yr_mod_prereq::equals_ignore_case(g_groups[i].name, name)) {
            return i;
        }
    }
    return -1;
}

int find_or_add_group_slot(char const *name)
{
    if (!name || !*name) return -1;
    int slot = find_group_slot(name);
    if (slot >= 0) return slot;
    if (g_group_count >= kMaxGroups) return -1;
    slot = g_group_count++;
    memset(&g_groups[slot], 0, sizeof(g_groups[slot]));
    g_groups[slot].id = -(slot + 1);
    strncpy(g_groups[slot].name, name, sizeof(g_groups[slot].name) - 1);
    return slot;
}

int resolve_building_id(char const *name)
{
    if (!name || !*name) return -1;
    for (int i = 0; i < BuildingTypes.Count(); ++i) {
        if (BuildingTypes[i] && yr_mod_prereq::equals_ignore_case(BuildingTypes[i]->Name(), name)) {
            return i;
        }
    }
    return -1;
}

AltEntry resolve_alt(char const *name)
{
    AltEntry e = {ALT_NONE, -1};
    if (!name || !*name) return e;
    for (int i = 0; i < BuildingTypes.Count(); ++i) {
        if (BuildingTypes[i] && yr_mod_prereq::equals_ignore_case(BuildingTypes[i]->Name(), name)) {
            e.kind = ALT_BUILDING;
            e.heap_id = BuildingTypes[i]->HeapID;
            return e;
        }
    }
    for (int i = 0; i < UnitTypes.Count(); ++i) {
        if (UnitTypes[i] && yr_mod_prereq::equals_ignore_case(UnitTypes[i]->Name(), name)) {
            e.kind = ALT_UNIT;
            e.heap_id = UnitTypes[i]->HeapID;
            return e;
        }
    }
    for (int i = 0; i < InfantryTypes.Count(); ++i) {
        if (InfantryTypes[i] && yr_mod_prereq::equals_ignore_case(InfantryTypes[i]->Name(), name)) {
            e.kind = ALT_INFANTRY;
            e.heap_id = InfantryTypes[i]->HeapID;
            return e;
        }
    }
    for (int i = 0; i < AircraftTypes.Count(); ++i) {
        if (AircraftTypes[i] && yr_mod_prereq::equals_ignore_case(AircraftTypes[i]->Name(), name)) {
            e.kind = ALT_AIRCRAFT;
            e.heap_id = AircraftTypes[i]->HeapID;
            return e;
        }
    }
    return e;
}

void add_members_csv(PrereqGroup &g, char const *csv, bool replace)
{
    if (!csv || !*csv) return;
    if (replace) {
        g.member_count = 0;
        g.alt_count = 0;
    }
    char tokens[kMaxMembers][48];
    int n = yr_mod_prereq::split_comma_tokens(csv, tokens, kMaxMembers);
    for (int i = 0; i < n; ++i) {
        int b = resolve_building_id(tokens[i]);
        if (b >= 0) {
            if (g.member_count < kMaxMembers) {
                bool dup = false;
                for (int j = 0; j < g.member_count; ++j) {
                    if (g.members[j] == b) { dup = true; break; }
                }
                if (!dup) g.members[g.member_count++] = b;
            }
        } else if (g.alt_count < kMaxAlts) {
            AltEntry alt = resolve_alt(tokens[i]);
            if (alt.kind != ALT_NONE && alt.heap_id >= 0) {
                bool dup = false;
                for (int j = 0; j < g.alt_count; ++j) {
                    if (g.alts[j].kind == alt.kind && g.alts[j].heap_id == alt.heap_id) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) g.alts[g.alt_count++] = alt;
            }
        }
    }
}

void add_alts_csv(PrereqGroup &g, char const *csv, bool replace)
{
    if (!csv || !*csv) return;
    if (replace) g.alt_count = 0;
    char tokens[kMaxAlts][48];
    int n = yr_mod_prereq::split_comma_tokens(csv, tokens, kMaxAlts);
    for (int i = 0; i < n && g.alt_count < kMaxAlts; ++i) {
        AltEntry alt = resolve_alt(tokens[i]);
        if (alt.kind != ALT_NONE && alt.heap_id >= 0) {
            bool dup = false;
            for (int j = 0; j < g.alt_count; ++j) {
                if (g.alts[j].kind == alt.kind && g.alts[j].heap_id == alt.heap_id) {
                    dup = true;
                    break;
                }
            }
            if (!dup) g.alts[g.alt_count++] = alt;
        }
    }
}

bool house_owns_building_or_upgrade(HouseClass const *house, int bindex)
{
    if (!house || bindex < 0 || bindex >= BuildingTypes.Count()) return false;
    BuildingTypeClass *btype = BuildingTypes[bindex];
    if (!btype) return false;
    if (house->ABQuantity.Value(bindex) > 0) return true;
    if (btype->PowersUpBuilding[0] != '\0') {
        for (int i = house->Buildings.Count() - 1; i >= 0; --i) {
            BuildingClass *b = house->Buildings[i];
            if (!b || b->House != house || b->IsInLimbo || !b->IsOn) continue;
            if (b->Get_Mission() == MISSION_DECONSTRUCTION || b->MissionQueue == MISSION_DECONSTRUCTION) continue;
            for (int slot = 0; slot < BUILDING_UPGRADE_MAX; ++slot) {
                if (b->Upgrades[slot] == btype) return true;
            }
        }
    }
    return false;
}

}  // namespace

void Yr_Mod_Prereq_Reset()
{
    g_group_count = 0;
    g_neg_prereq_count = 0;
    memset(g_neg_prereq_hash, 0, sizeof(g_neg_prereq_hash));
    init_builtins();
}

void Yr_Mod_Prereq_Read_Techno(TechnoTypeClass const *type, CCINIClass const &ini)
{
    if (!ra2port_mod_active() || !type) return;
    char const *sec = type->Name();
    if (!sec || !*sec || !ini.Is_Present(sec, "Prerequisite.Negative")) return;
    char buf[512];
    buf[0] = '\0';
    ini.Get_String(sec, "Prerequisite.Negative", "", buf, sizeof(buf));
    if (!buf[0]) return;
    char tokens[kMaxNegTokens][48];
    int n = yr_mod_prereq::split_comma_tokens(buf, tokens, kMaxNegTokens);
    if (n <= 0) return;
    NegPrereqEntry *e = find_neg_prereq(type, true);
    if (!e) return;
    e->raw_count = 0;
    e->resolved = false;
    e->entry_count = 0;
    e->alt_count = 0;
    for (int i = 0; i < n && e->raw_count < kMaxNegTokens; ++i) {
        if (!tokens[i][0]) continue;
        strncpy(e->names[e->raw_count], tokens[i], 31);
        e->names[e->raw_count][31] = '\0';
        ++e->raw_count;
    }
}

int Yr_Mod_Prereq_Resolve_Any_Group(char const *token);
int Yr_Mod_Prereq_House_Has_Entry(HouseClass const *house, int entry_id);

int Yr_Mod_Prereq_Is_Negative_Blocked(HouseClass const *house, TechnoTypeClass const *type)
{
    if (!ra2port_mod_active() || !house || !type || g_neg_prereq_count == 0) return 0;
    NegPrereqEntry *e = find_neg_prereq(type, false);
    if (!e || e->raw_count <= 0) return 0;
    if (!e->resolved) {
        e->entry_count = 0;
        e->alt_count = 0;
        for (int i = 0; i < e->raw_count; ++i) {
            char const *tok = e->names[i];
            int grp = Yr_Mod_Prereq_Resolve_Any_Group(tok);
            if (grp < 0) {
                if (e->entry_count < kMaxNegTokens) e->entries[e->entry_count++] = grp;
                continue;
            }
            int bid = resolve_building_id(tok);
            if (bid >= 0) {
                if (e->entry_count < kMaxNegTokens) e->entries[e->entry_count++] = bid;
                continue;
            }
            AltEntry alt = resolve_alt(tok);
            if (alt.kind != ALT_NONE && alt.heap_id >= 0 && e->alt_count < kMaxNegTokens) {
                e->alts[e->alt_count++] = alt;
            }
        }
        e->resolved = true;
    }
    for (int i = 0; i < e->entry_count; ++i) {
        if (Yr_Mod_Prereq_House_Has_Entry(house, e->entries[i])) return 1;
    }
    for (int i = 0; i < e->alt_count; ++i) {
        AltEntry const &alt = e->alts[i];
        switch (alt.kind) {
        case ALT_BUILDING:
            if (house_owns_building_or_upgrade(house, alt.heap_id)) return 1;
            break;
        case ALT_UNIT:
            if (house->AUQuantity.Value(alt.heap_id) > 0) return 1;
            break;
        case ALT_INFANTRY:
            if (house->AIQuantity.Value(alt.heap_id) > 0) return 1;
            break;
        case ALT_AIRCRAFT:
            if (house->AAQuantity.Value(alt.heap_id) > 0) return 1;
            break;
        default:
            break;
        }
    }
    return 0;
}

void Yr_Mod_Prereq_Read_INI(CCINIClass const &ini)
{
    if (!ra2port_mod_active()) return;
    init_builtins();

    char buf[2048];
    // 1. Register any custom groups declared under [GenericPrerequisites] or
    //    via [General] Prerequisite<Name> / Prerequisite<Name>Alternate.
    int entry_count = ini.Entry_Count("GenericPrerequisites");
    for (int i = 0; i < entry_count; ++i) {
        char const *key = ini.Get_Entry("GenericPrerequisites", i);
        if (!key || !*key) continue;
        find_or_add_group_slot(key);
    }
    int gen_count = ini.Entry_Count("General");
    for (int i = 0; i < gen_count; ++i) {
        char const *key = ini.Get_Entry("General", i);
        if (!key || !*key) continue;
        char grp[48];
        if (yr_mod_prereq::extract_general_prereq_group(key, grp, sizeof(grp))) {
            find_or_add_group_slot(grp);
        }
    }

    // 2. Load [General] Prerequisite<Name>, [GenericPrerequisites] <Name>,
    //    and [General] Prerequisite<Name>Alternate for every group.
    for (int i = 0; i < g_group_count; ++i) {
        PrereqGroup &g = g_groups[i];
        char gen_key[64];
        char alt_key[80];
        yr_mod_prereq::format_general_key(g.name, gen_key, sizeof(gen_key));
        yr_mod_prereq::format_general_alt_key(g.name, alt_key, sizeof(alt_key));

        if (ini.Is_Present("General", gen_key)) {
            buf[0] = '\0';
            ini.Get_String("General", gen_key, "", buf, sizeof(buf));
            if (buf[0] != '\0') add_members_csv(g, buf, true);
        }
        if (ini.Is_Present("GenericPrerequisites", g.name)) {
            buf[0] = '\0';
            ini.Get_String("GenericPrerequisites", g.name, "", buf, sizeof(buf));
            if (buf[0] != '\0') add_members_csv(g, buf, true);
        }
        if (ini.Is_Present("General", alt_key)) {
            buf[0] = '\0';
            ini.Get_String("General", alt_key, "", buf, sizeof(buf));
            if (buf[0] != '\0') add_alts_csv(g, buf, false);
        }
    }
}

int Yr_Mod_Prereq_Find_Group(char const *token)
{
    if (!ra2port_mod_active() || !token || !*token) return 0;
    int slot = find_group_slot(token);
    if (slot < 6) return 0;  // built-ins (-1..-6) are handled by ccini.cpp directly
    return g_groups[slot].id;
}

int Yr_Mod_Prereq_Resolve_Any_Group(char const *token)
{
    if (!ra2port_mod_active() || !token || !*token) return 0;
    int slot = find_group_slot(token);
    if (slot < 0) return 0;
    return g_groups[slot].id;
}

int Yr_Mod_Prereq_House_Has_Group(HouseClass const *house, int group_id)
{
    if (!ra2port_mod_active() || !house || group_id >= 0) return 0;
    init_builtins();
    int slot = (-group_id) - 1;
    if (slot < 0 || slot >= g_group_count) return 0;
    PrereqGroup const &g = g_groups[slot];
    for (int i = 0; i < g.member_count; ++i) {
        if (house_owns_building_or_upgrade(house, g.members[i])) return 1;
    }
    for (int i = 0; i < g.alt_count; ++i) {
        AltEntry const &alt = g.alts[i];
        switch (alt.kind) {
        case ALT_BUILDING:
            if (house_owns_building_or_upgrade(house, alt.heap_id)) return 1;
            break;
        case ALT_UNIT:
            if (house->AUQuantity.Value(alt.heap_id) > 0) return 1;
            break;
        case ALT_INFANTRY:
            if (house->AIQuantity.Value(alt.heap_id) > 0) return 1;
            break;
        case ALT_AIRCRAFT:
            if (house->AAQuantity.Value(alt.heap_id) > 0) return 1;
            break;
        default:
            break;
        }
    }
    return 0;
}

int Yr_Mod_Prereq_AI_Has_Group(int group_id, BuildingTypeClass const *const *owned, int owned_count)
{
    if (!ra2port_mod_active() || group_id >= 0 || !owned || owned_count <= 0) return 0;
    init_builtins();
    int slot = (-group_id) - 1;
    if (slot < 0 || slot >= g_group_count) return 0;
    PrereqGroup const &g = g_groups[slot];
    for (int i = 0; i < g.member_count; ++i) {
        int bidx = g.members[i];
        if (bidx < 0 || bidx >= BuildingTypes.Count()) continue;
        BuildingTypeClass const *btype = BuildingTypes[bidx];
        if (!btype) continue;
        for (int j = 0; j < owned_count; ++j) {
            if (owned[j] == btype) return 1;
        }
    }
    return 0;
}

int Yr_Mod_Prereq_House_Has_Entry(HouseClass const *house, int entry_id)
{
    if (!ra2port_mod_active() || !house) return 0;
    if (entry_id >= 0) {
        return house_owns_building_or_upgrade(house, entry_id) ? 1 : 0;
    }
    if (Rule) {
        TypeList<int> const *group = NULL;
        switch (entry_id) {
        case -1: group = &Rule->PrerequisitePower; break;
        case -2: group = &Rule->PrerequisiteFactory; break;
        case -3: group = &Rule->PrerequisiteBarracks; break;
        case -4: group = &Rule->PrerequisiteRadar; break;
        case -5: group = &Rule->PrerequisiteTech; break;
        case -6: group = &Rule->PrerequisiteProc; break;
        default: break;
        }
        if (group) {
            for (int j = 0; j < group->Count(); ++j) {
                if (house_owns_building_or_upgrade(house, (*group)[j])) return 1;
            }
            if (entry_id == -6 && Rule->PrerequisiteProcAlternate &&
                house->AUQuantity.Value(Rule->PrerequisiteProcAlternate->HeapID) > 0) {
                return 1;
            }
        }
    }
    return Yr_Mod_Prereq_House_Has_Group(house, entry_id);
}

int Yr_Mod_Owner_From_Name(char const *text)
{
    if (!ra2port_mod_active() || !text || !*text) return 0;
    char trimmed[64];
    char const *b = text;
    while (*b && yr_mod_prereq::is_space_ascii(*b)) ++b;
    size_t len = strlen(b);
    while (len > 0 && yr_mod_prereq::is_space_ascii(b[len - 1])) --len;
    if (len == 0 || len >= sizeof(trimmed)) return 0;
    memcpy(trimmed, b, len);
    trimmed[len] = '\0';

    int mask = 0;
    HousesType h = HouseTypeClass::From_Name(trimmed);
    if (h >= HOUSE_FIRST && h < 32) {
        mask |= (1 << h);
    }
    if (mask == 0) {
        for (int s = 0; s < SideClass::Array.Count(); ++s) {
            SideClass *sc = SideClass::Array[s];
            if (!sc) continue;
            if (yr_mod_prereq::equals_ignore_case(sc->Name(), trimmed)) {
                for (int j = 0; j < sc->Houses.Count(); ++j) {
                    int hidx = sc->Houses[j];
                    if (hidx >= 0 && hidx < 32) mask |= (1 << hidx);
                }
                break;
            }
        }
    }
    return mask;
}
