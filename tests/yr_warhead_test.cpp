// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_warhead.hpp (the warhead side of the
// armor extensions: Versus tables aligned with the armor registry). CI compiles
// it with g++.
#include "../yr/glue/yr_warhead.hpp"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace {

int failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

using namespace yr_ext;

struct MapIni : IniSource {
    std::map<std::string, std::map<std::string, std::string>> sections;
    std::map<std::string, std::vector<std::string>> order;
    std::string read(std::string const &section, std::string const &key) const override
    {
        auto s = sections.find(section);
        if (s == sections.end()) return "";
        auto k = s->second.find(key);
        return k == s->second.end() ? "" : k->second;
    }
    std::vector<std::string> entries(std::string const &section) const override
    {
        auto it = order.find(section);
        return it == order.end() ? std::vector<std::string>{} : it->second;
    }
    void put(std::string const &section, std::string const &key, std::string const &value)
    {
        sections[section][key] = value;
        order[section].push_back(key);
    }
};

// The armor registry as the engine seeds it (armor.hh's order).
void seed_armor()
{
    MapIni ini;
    ini.put("ArmorTypes", "alpha", "wood");
    load_armor_types(ini, {"none", "flak", "plate", "light", "medium", "heavy", "wood", "steel", "concrete", "special_1", "special_2"});
}

// Every armor starts neutral; the INI's Versus entries override by name,
// percent as a fraction, and a bad value keeps the neutral one.
void test_versus()
{
    seed_armor();
    MapIni ini;
    ini.put("TestWH", "Versus.wood", "25%");
    ini.put("TestWH", "Versus.alpha", "0.5");
    ini.put("TestWH", "Versus.heavy", "twice");
    ini.put("TestWH", "Versus.missing", "3");
    VersusTable table;
    load_versus(ini, "TestWH", table);
    CHECK(table.values.size() == registries().armor_types.size());
    CHECK(table.at(6) == 0.25);      // wood
    CHECK(table.at(11) == 0.5);      // alpha, the first custom type
    CHECK(table.at(5) == 1.0);       // heavy: a bad value is neutral
    CHECK(table.at(0) == 1.0);       // none: absent is neutral
    CHECK(table.at(-1) == 1.0);      // out of range is neutral too
    // A second load starts from neutral again.
    MapIni empty;
    load_versus(empty, "OtherWH", table);
    CHECK(table.at(6) == 1.0 && table.at(11) == 1.0);
}

// The targeting flags derived from a versus value when no explicit Ares flags
// exist (PLANTOMODS M1): the game's thresholds, including the values just either
// side of each boundary.
void test_flags()
{
    VersusFlags full = versus_flags(1.0);
    CHECK(full.force_fire && full.retaliate && full.passive_acquire);
    VersusFlags tiny = versus_flags(0.005);
    CHECK(tiny.force_fire && !tiny.retaliate && !tiny.passive_acquire);
    VersusFlags edge = versus_flags(0.02);
    CHECK(edge.force_fire && edge.retaliate && !edge.passive_acquire);
    VersusFlags zero = versus_flags(0.0);
    CHECK(!zero.force_fire && !zero.retaliate && !zero.passive_acquire);
    // The engine's own CanFire test is only "== 0", so a negative multiplier may
    // still fire (healing/negative damage); no explicit flag exists to say otherwise.
    VersusFlags negative = versus_flags(-1.0);
    CHECK(negative.force_fire && !negative.retaliate && !negative.passive_acquire);
}

// The wider warhead model: the remaining Phobos keys are parsed, and the pure
// decisions (crit health window, house multipliers, air/ground, splash index)
// follow the upstream formulas.
void test_combat_model()
{
    MapIni ini;
    ini.put("WH", "SplashList", "SplashA,SplashB");
    ini.put("WH", "SplashList.PickRandom", "yes");
    ini.put("WH", "AnimList.CreateAll", "yes");
    ini.put("WH", "AffectsAir", "no");
    ini.put("WH", "CellSpread.Cylinder", "yes");
    ini.put("WH", "PenetratesIronCurtain", "yes");
    ini.put("WH", "RemoveDisguise", "yes");
    ini.put("WH", "RemoveMindControl", "yes");
    ini.put("WH", "RemoveMindControl.Silent", "yes");
    ini.put("WH", "RemoveParasite", "yes");
    ini.put("WH", "RemoveParasite.Allow", "Inf1,Inf2");
    ini.put("WH", "DecloakDamagedTargets", "yes");
    ini.put("WH", "Crit.Chance", "0.25");
    ini.put("WH", "Crit.AffectsAbovePercent", "25%");
    ini.put("WH", "Crit.AffectsBelowPercent", "75%");
    ini.put("WH", "Crit.Warhead", "CritWH");
    ini.put("WH", "Crit.Warhead.FullDetonation", "yes");
    ini.put("WH", "ReturnWarhead", "ReturnWH");
    ini.put("WH", "ReturnWarhead.Damage", "40");
    ini.put("WH", "ReturnWarhead.Chance", "50%");
    ini.put("WH", "Rocker.AmplitudeMultiplier", "1.5");
    ini.put("WH", "Rocker.AmplitudeOverride", "8");
    ini.put("WH", "DamageOwnerMultiplier", "0.5");
    ini.put("WH", "DamageAlliesMultiplier", "0.75");
    ini.put("WH", "DamageEnemiesMultiplier", "2.0");
    ini.put("WH", "DamageEnemiesMultiplier.Berzerk", "3.0");
    ini.put("WH", "AllowDamageOnSelf", "yes");
    ini.put("WH", "MergeBuildingDamage", "no");

    WarheadExtData data;
    load_warhead_ext(ini, "WH", data);
    CHECK(data.splash_list.size() == 2 && data.splash_pick_random && data.anim_create_all);
    CHECK(!data.affects_air && data.affects_ground && data.cell_spread_cylinder);
    CHECK(data.penetrates_iron_curtain && data.remove_disguise && data.remove_mind_control);
    CHECK(data.has_remove_mind_control_silent && data.remove_mind_control_silent);
    CHECK(data.has_remove_parasite && data.remove_parasite &&
          (data.remove_parasite_allow == std::vector<std::string>{"Inf1", "Inf2"}));
    CHECK(data.has_decloak_damaged_targets && data.decloak_damaged_targets);
    CHECK(data.crit_chance == 0.25 && data.crit_warhead == "CritWH" && data.crit_warhead_full_detonation);
    CHECK(data.crit_affects_above_percent == 0.25 && data.crit_affects_below_percent == 0.75);
    CHECK(data.return_warhead == "ReturnWH" && data.return_warhead_damage == 40 &&
          data.return_warhead_chance == 0.5);
    CHECK(data.rocker_amplitude_multiplier == 1.5 && data.has_rocker_amplitude_override &&
          data.rocker_amplitude_override == 8);
    CHECK(data.has_allow_damage_on_self && data.allow_damage_on_self);
    CHECK(data.has_merge_building_damage && !data.merge_building_damage);
    CHECK(data.has_any());

    // The crit health window: [above, below], both inclusive.
    CHECK(!crit_health_allowed(data, 0.2));
    CHECK(crit_health_allowed(data, 0.25));
    CHECK(crit_health_allowed(data, 0.5));
    CHECK(crit_health_allowed(data, 0.75));
    CHECK(!crit_health_allowed(data, 0.8));

    // The relation multipliers, berzerk switched by the attacker's state.
    CHECK(house_damage_multiplier(data, true, false, false, false) == 0.5);
    CHECK(house_damage_multiplier(data, false, true, false, false) == 0.75);
    CHECK(house_damage_multiplier(data, false, false, true, false) == 2.0);
    CHECK(house_damage_multiplier(data, false, false, true, true) == 3.0);
    CHECK(house_damage_multiplier(data, false, false, false, false) == 1.0);
    CHECK(house_damage_multiplier(WarheadExtData{}, true, false, false, false) == 1.0);

    // Height and splash.
    CHECK(!affects_height(data, true) && affects_height(data, false));
    CHECK(affects_height(WarheadExtData{}, true));
    data.splash_list = {"A", "B", "C"};
    data.splash_pick_random = false;
    // min(3*35-1, damage)/35: 104 -> 2, 0 -> 0, 200 -> 2.
    CHECK(splash_anim_index(data, 0, 3, 0) == 0);
    CHECK(splash_anim_index(data, 104, 3, 0) == 2);
    CHECK(splash_anim_index(data, 200, 3, 0) == 2);
    data.splash_pick_random = true;
    CHECK(splash_anim_index(data, 104, 3, 7) == 1);
    CHECK(splash_anim_index(data, 104, 0, 0) == -1);

    // Absent keys: the defaults.
    MapIni empty;
    WarheadExtData plain;
    load_warhead_ext(empty, "WH", plain);
    CHECK(plain.affects_air && plain.affects_ground);
    CHECK(!plain.has_allow_damage_on_self && plain.merge_building_damage);
    CHECK(plain.damage_owner_multiplier == 1.0 && !plain.has_any());
}

}  // namespace

int main()
{
    test_versus();
    test_flags();
    test_combat_model();
    if (failures) {
        std::fprintf(stderr, "warhead: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("warhead: all checks passed\n");
    return 0;
}
