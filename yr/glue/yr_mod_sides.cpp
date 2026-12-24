// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares extra-side defaults (4th+ sides: Crew, Technician,
// DefaultDisguise, SurvivorDivisor, AI.BaseDefenses, Sidebar.*) and country
// AI.PowerPlants= selection with ParentCountry inheritance.
// Pure C storage (no C++ STL headers) because yr_units_objs defines WIN32
// under NDK libc++.
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "ccini.h"
#include "side.h"
#include "_rules.h"
#include "rules.h"
#include "builtype.h"
#include "infatype.h"
#include "house.h"
#include "houstype.h"
#include "scenario.h"
#include "yr_mod_sides_helpers.hpp"

#include <stdio.h>
#include <string.h>

extern "C" int ra2port_mod_active();

namespace {

static const int kMaxSides = 16;
static const int kMaxCountries = 64;
static const int kMaxDefenses = 32;
static const int kMaxPowerPlants = 16;

struct SideExtData {
    bool initialized;
    InfantryTypeClass const *crew;
    bool has_crew;
    InfantryTypeClass const *technician;
    bool has_technician;
    InfantryTypeClass const *disguise;
    bool has_disguise;
    int survivor_divisor;
    bool has_survivor_divisor;
    TypeList<BuildingTypeClass const *> base_defenses;
    bool has_base_defenses;
    int base_defense_counts[3];
    int base_defense_count_len;
    bool has_base_defense_counts;
    int sidebar_mix_index;
    bool has_sidebar_mix_index;
    bool sidebar_yuri_names;
    bool has_sidebar_yuri_names;
};

struct CountryPowerPlants {
    BuildingTypeClass const *plants[kMaxPowerPlants];
    int count;
    bool has_override;
};

SideExtData g_sides[kMaxSides];
CountryPowerPlants g_power_plants[kMaxCountries];

InfantryTypeClass const *find_infantry(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < InfantryTypes.Count(); ++i) {
        if (InfantryTypes[i] && stricmp(InfantryTypes[i]->Name(), name) == 0) {
            return InfantryTypes[i];
        }
    }
    return NULL;
}

BuildingTypeClass const *find_building(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < BuildingTypes.Count(); ++i) {
        if (BuildingTypes[i] && stricmp(BuildingTypes[i]->Name(), name) == 0) {
            return BuildingTypes[i];
        }
    }
    return NULL;
}

void read_inf_key(CCINIClass const &ini, char const *section, char const *key,
                  InfantryTypeClass const **slot, bool *has_flag)
{
    if (!ini.Is_Present(section, key)) return;
    char buf[128];
    buf[0] = '\0';
    ini.Get_String(section, key, "", buf, sizeof(buf));
    if (!buf[0]) return;
    if (yr_mod_sides::is_clear_token(buf)) {
        *slot = NULL;
        *has_flag = true;
        return;
    }
    InfantryTypeClass const *inf = find_infantry(buf);
    if (inf) {
        *slot = inf;
        *has_flag = true;
    }
}

}  // namespace

void Yr_Mod_Sides_Read_INI(CCINIClass const &ini)
{
    if (!ra2port_mod_active()) return;
    char buf[2048];
    int count = Sides.Count();
    if (count > kMaxSides) count = kMaxSides;
    for (int i = 0; i < count; ++i) {
        SideClass *side = Sides[i];
        if (!side) continue;
        char const *section = side->Name();
        if (!section || !*section) continue;
        SideExtData &sd = g_sides[i];
        sd.initialized = true;

        read_inf_key(ini, section, "Crew", &sd.crew, &sd.has_crew);
        read_inf_key(ini, section, "Technician", &sd.technician, &sd.has_technician);
        read_inf_key(ini, section, "DefaultDisguise", &sd.disguise, &sd.has_disguise);

        if (ini.Is_Present(section, "SurvivorDivisor")) {
            sd.survivor_divisor = ini.Get_Int(section, "SurvivorDivisor", sd.survivor_divisor);
            sd.has_survivor_divisor = true;
        }
        if (ini.Is_Present(section, "Sidebar.MixFileIndex")) {
            sd.sidebar_mix_index = ini.Get_Int(section, "Sidebar.MixFileIndex", sd.sidebar_mix_index);
            sd.has_sidebar_mix_index = true;
        }
        if (ini.Is_Present(section, "Sidebar.YuriFileNames")) {
            sd.sidebar_yuri_names = ini.Get_Bool(section, "Sidebar.YuriFileNames", sd.sidebar_yuri_names);
            sd.has_sidebar_yuri_names = true;
        }
        if (ini.Is_Present(section, "AI.BaseDefenseCounts")) {
            buf[0] = '\0';
            ini.Get_String(section, "AI.BaseDefenseCounts", "", buf, sizeof(buf));
            if (buf[0]) {
                if (yr_mod_sides::is_default_token(buf)) {
                    sd.base_defense_count_len = 0;
                    sd.has_base_defense_counts = false;
                } else {
                    int parsed[3] = {0, 0, 0};
                    int n = yr_mod_sides::parse_defense_counts(buf, parsed);
                    if (n > 0) {
                        for (int k = 0; k < 3; ++k) {
                            sd.base_defense_counts[k] = (k < n) ? parsed[k] : parsed[n - 1];
                        }
                        sd.base_defense_count_len = n;
                        sd.has_base_defense_counts = true;
                    }
                }
            }
        }
        if (ini.Is_Present(section, "AI.BaseDefenses")) {
            buf[0] = '\0';
            ini.Get_String(section, "AI.BaseDefenses", "", buf, sizeof(buf));
            if (buf[0]) {
                if (yr_mod_sides::is_default_token(buf)) {
                    sd.base_defenses.Clear();
                    sd.has_base_defenses = false;
                } else {
                    sd.base_defenses.Clear();
                    if (!yr_mod_sides::is_clear_token(buf)) {
                        char tokens[kMaxDefenses][48];
                        int n = yr_mod_sides::split_csv(buf, tokens, kMaxDefenses);
                        for (int t = 0; t < n; ++t) {
                            BuildingTypeClass const *b = find_building(tokens[t]);
                            if (b) sd.base_defenses.Add(b);
                        }
                    }
                    sd.has_base_defenses = true;
                }
            }
        }
    }
}

void Yr_Mod_Country_Read_PowerPlants(HouseTypeClass *ht, CCINIClass const &ini)
{
    if (!ra2port_mod_active() || !ht) return;
    int idx = static_cast<int>(ht->House);
    if (idx < 0 || idx >= kMaxCountries) return;
    CountryPowerPlants &cp = g_power_plants[idx];

    // Inherit from ParentCountry before applying the country's own override.
    if (ht->ParentCountry && *ht->ParentCountry && !cp.has_override) {
        int pidx = static_cast<int>(HouseTypeClass::From_Name(ht->ParentCountry));
        if (pidx >= 0 && pidx < kMaxCountries && pidx != idx && g_power_plants[pidx].count > 0) {
            cp.count = g_power_plants[pidx].count;
            memcpy(cp.plants, g_power_plants[pidx].plants, sizeof(cp.plants));
        }
    }

    char const *section = ht->Name();
    if (!section || !*section || !ini.Is_Present(section, "AI.PowerPlants")) return;
    char buf[1024];
    buf[0] = '\0';
    ini.Get_String(section, "AI.PowerPlants", "", buf, sizeof(buf));
    if (!buf[0]) return;

    cp.count = 0;
    cp.has_override = true;
    if (yr_mod_sides::is_clear_token(buf)) return;
    char tokens[kMaxPowerPlants][48];
    int n = yr_mod_sides::split_csv(buf, tokens, kMaxPowerPlants);
    for (int t = 0; t < n && cp.count < kMaxPowerPlants; ++t) {
        BuildingTypeClass const *b = find_building(tokens[t]);
        if (b) cp.plants[cp.count++] = b;
    }
}

BuildingTypeClass const *Yr_Mod_Country_Pick_PowerPlant(HouseClass *house)
{
    if (!house || !Rule) return NULL;
    BuildingTypeClass const *candidates[kMaxPowerPlants];
    int count = 0;

    int cidx = house->Class ? static_cast<int>(house->Class->House) : -1;
    if (cidx >= 0 && cidx < kMaxCountries && g_power_plants[cidx].count > 0) {
        for (int i = 0; i < g_power_plants[cidx].count && count < kMaxPowerPlants; ++i) {
            if (g_power_plants[cidx].plants[i]) candidates[count++] = g_power_plants[cidx].plants[i];
        }
    }
    if (count == 0) {
        int act = house->ActLike;
        if (act == 0) {
            if (Rule->GDIPowerPlant) candidates[count++] = Rule->GDIPowerPlant;
        } else if (act == 1) {
            if (Rule->NodRegularPower) candidates[count++] = Rule->NodRegularPower;
            if (Rule->NodAdvancedPower) candidates[count++] = Rule->NodAdvancedPower;
        } else if (act == 2) {
            if (Rule->ThirdPowerPlant) candidates[count++] = Rule->ThirdPowerPlant;
        } else {
            // Safe fallback for 4th+ sides without explicit AI.PowerPlants=
            if (Rule->GDIPowerPlant) candidates[count++] = Rule->GDIPowerPlant;
            else if (Rule->NodRegularPower) candidates[count++] = Rule->NodRegularPower;
            else if (Rule->ThirdPowerPlant) candidates[count++] = Rule->ThirdPowerPlant;
        }
    }
    if (count == 0) return NULL;

    BuildingTypeClass const *buildable[kMaxPowerPlants];
    int bcount = 0;
    for (int i = 0; i < count; ++i) {
        if (house->Can_Build(candidates[i], false, false) != 0) {
            buildable[bcount++] = candidates[i];
        }
    }
    if (bcount == 1) return buildable[0];
    if (bcount > 1) {
        int pick = Scen ? Scen->RandomNumber(0, bcount - 1) : 0;
        if (pick < 0 || pick >= bcount) pick = 0;
        return buildable[pick];
    }
    return candidates[0];
}

TypeList<BuildingTypeClass const *> *Yr_Mod_Side_Base_Defenses(int side)
{
    if (!ra2port_mod_active() || !Rule) return NULL;
    if (side >= 0 && side < kMaxSides && g_sides[side].has_base_defenses) {
        return &g_sides[side].base_defenses;
    }
    if (side == 0) return &Rule->AlliedBaseDefenses;
    if (side == 1) return &Rule->SovietBaseDefenses;
    if (side == 2) return &Rule->ThirdBaseDefenses;
    return &Rule->AlliedBaseDefenses;
}

InfantryTypeClass const *Yr_Mod_Side_Crew(int side)
{
    if (!Rule) return NULL;
    if (side >= 0 && side < kMaxSides && g_sides[side].has_crew) {
        return g_sides[side].crew;
    }
    if (side == 0) return Rule->AlliedCrew;
    if (side == 1) return Rule->SovietCrew;
    if (side == 2) return Rule->ThirdCrew;
    return Rule->AlliedCrew;
}

InfantryTypeClass const *Yr_Mod_Side_Technician(int side)
{
    if (!Rule) return NULL;
    if (side >= 0 && side < kMaxSides && g_sides[side].has_technician) {
        return g_sides[side].technician;
    }
    return Rule->Technician;
}

int Yr_Mod_Side_Base_Defense_Count(int side, int difficulty)
{
    if (!Rule) return 0;
    int d = (difficulty < 0) ? 0 : (difficulty > 2 ? 2 : difficulty);
    if (side >= 0 && side < kMaxSides && g_sides[side].has_base_defense_counts) {
        return g_sides[side].base_defense_counts[d];
    }
    TypeList<int> const *list = &Rule->AlliedBaseDefenseCounts;
    if (side == 1) list = &Rule->SovietBaseDefenseCounts;
    else if (side == 2) list = &Rule->ThirdBaseDefenseCounts;
    if (d < list->Count()) return (*list)[d];
    return list->Count() > 0 ? (*list)[list->Count() - 1] : 0;
}
