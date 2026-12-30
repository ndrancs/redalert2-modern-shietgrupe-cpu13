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
    ini.put("WH", "AttachEffect.AttachTypes", "AESovMoral,AESecond");
    ini.put("WH", "AttachEffect.DurationOverrides", "50,20");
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
    CHECK(data.attach_effects == (std::vector<std::string>{"AESovMoral", "AESecond"}));
    CHECK(data.attach_duration_overrides == (std::vector<int>{50, 20}));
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

// AffectsBelow/AbovePercent, AffectsVeterancy, AffectsNeutral,
// AffectsInvokerOnly and the pure target/house gates.
void test_target_gate()
{
    MapIni ini;
    ini.put("WH", "AffectsAbovePercent", "25%");
    ini.put("WH", "AffectsBelowPercent", "75%");
    ini.put("WH", "AffectsVeterancy", "veteran,elite");
    ini.put("WH", "AffectsNeutral", "no");
    ini.put("WH", "AffectsInvokerOnly", "yes");
    ini.put("WH", "AffectsInvokerOnly.Reverse", "yes");
    ini.put("WH", "AffectsInvokerOnly.IgnoreInvokerState", "yes");
    ini.put("WH", "AirstrikeTargets", "infantry,units");
    ini.put("WH", "EffectsRequireVerses", "yes");
    ini.put("WH", "AffectsAir", "no");
    WarheadExtData data;
    load_warhead_ext(ini, "WH", data);
    CHECK(data.affects_above_percent == 0.25 && data.affects_below_percent == 0.75);
    CHECK(data.affects_veterancy == (veterancy_flags::veteran | veterancy_flags::elite));
    CHECK(!data.affects_neutral);
    CHECK(data.affects_invoker_only && data.affects_invoker_only_reverse);
    CHECK(data.has_affects_invoker_only_ignore && data.affects_invoker_only_ignore);
    CHECK(data.airstrike_targets == (target_flags::infantry | target_flags::unit));
    CHECK(data.effects_require_verses && !data.affects_air);

    WarheadTargetInfo target;
    target.health_fraction = 0.5;
    target.veterancy = veterancy_flags::veteran;
    target.invoker_exists = true;
    target.is_invoker = false;      // Reverse: only non-invokers pass
    CHECK(can_affect_target(data, target, false));
    target.is_invoker = true;
    CHECK(!can_affect_target(data, target, false));
    target.is_invoker = false;
    target.health_fraction = 0.2;
    CHECK(!can_affect_target(data, target, false));
    target.health_fraction = 0.8;
    CHECK(!can_affect_target(data, target, false));
    target.health_fraction = 0.5;
    target.veterancy = veterancy_flags::rookie;
    CHECK(!can_affect_target(data, target, false));
    target.veterancy = veterancy_flags::elite;
    target.in_air = true;
    CHECK(!can_affect_target(data, target, false));   // EffectsRequireVerses + AffectsAir=no
    target.in_air = false;
    CHECK(can_affect_target(data, target, false));

    // No invoker: the warhead's own key wins over the rules' default.
    target.invoker_exists = false;
    CHECK(can_affect_target(data, target, false));
    data.has_affects_invoker_only_ignore = false;
    CHECK(!can_affect_target(data, target, false));
    CHECK(can_affect_target(data, target, true));
    // Without EffectsRequireVerses the height is not checked.
    data.effects_require_verses = false;
    target.in_air = true;
    CHECK(can_affect_target(data, target, true));

    // The house gate.
    WarheadExtData house;
    CHECK(can_target_house(house, true, false, false, false));    // neutral allowed by default
    house.affects_neutral = false;
    CHECK(!can_target_house(house, true, false, false, false));
    house.has_affects_owner = true;
    house.affects_owner = true;
    CHECK(can_target_house(house, false, true, true, false));     // owner
    CHECK(!can_target_house(house, false, false, true, false));   // ally, engine AffectsAllies off
    CHECK(can_target_house(house, false, false, true, true));     // engine AffectsAllies on
    CHECK(can_target_house(house, false, false, false, false));   // enemy
    house.affects_enemies = false;
    CHECK(!can_target_house(house, false, false, false, false));

    // AffectsOwner absent falls back to AffectsAllies (Phobos's Nullable.Get).
    WarheadExtData fallback;
    CHECK(!fallback.has_affects_owner);
    CHECK(can_target_house(fallback, false, true, true, true));
    CHECK(!can_target_house(fallback, false, true, true, false));

    // Absent keys: the defaults.
    WarheadExtData plain;
    CHECK(plain.affects_below_percent == 1.0 && plain.affects_above_percent == 0.0);
    CHECK(plain.affects_veterancy == veterancy_flags::all && plain.affects_neutral);
    CHECK(!plain.affects_invoker_only && !plain.has_affects_invoker_only_ignore);
    CHECK(plain.airstrike_targets == target_flags::building);
}

void test_explicit_versus_flags()
{
    seed_armor();
    MapIni ini;
    ini.put("FlagWH", "Versus.wood", "0%");
    ini.put("FlagWH", "Versus.wood.ForceFire", "yes");
    ini.put("FlagWH", "Versus.wood.Retaliate", "yes");
    ini.put("FlagWH", "Versus.wood.PassiveAcquire", "no");
    ini.put("FlagWH", "Versus.alpha", "100%");
    ini.put("FlagWH", "Versus.alpha.ForceFire", "no");
    ini.put("FlagWH", "Versus.alpha.PassiveAcquire", "no");
    VersusTable table;
    load_versus(ini, "FlagWH", table);
    // wood (6): explicit overrides over 0%
    CHECK(table.explicit_flag_at(6, 0) == 1 && table.flag_at(6, 0));
    CHECK(table.explicit_flag_at(6, 1) == 1 && table.flag_at(6, 1));
    CHECK(table.explicit_flag_at(6, 2) == 0 && !table.flag_at(6, 2));
    // alpha (11): ForceFire & PassiveAcquire false, Retaliate falls back to 100% -> true
    CHECK(table.explicit_flag_at(11, 0) == 0 && !table.flag_at(11, 0));
    CHECK(table.explicit_flag_at(11, 1) == -1 && table.flag_at(11, 1));
    CHECK(table.explicit_flag_at(11, 2) == 0 && !table.flag_at(11, 2));
    // heavy (5): no overrides, derives from neutral 1.0 -> all true
    CHECK(table.explicit_flag_at(5, 0) == -1 && table.flag_at(5, 0));
    CHECK(table.flag_at(5, 1) && table.flag_at(5, 2));
}

void test_versus_inheritance_and_engine_verses()
{
    registries().armor_types.clear();
    MapIni arm_ini;
    arm_ini.put("ArmorTypes", "sub_heavy", "heavy");
    arm_ini.put("ArmorTypes", "sub_sub_heavy", "sub_heavy");
    arm_ini.put("ArmorTypes", "immune_armor", "0%");
    arm_ini.put("ArmorTypes", "sub_immune", "immune_armor");
    arm_ini.put("ArmorTypes", "cyc_a", "cyc_b");
    arm_ini.put("ArmorTypes", "cyc_b", "cyc_a");
    load_armor_types(arm_ini, {"none", "flak", "plate", "light", "medium", "heavy", "wood", "steel", "concrete", "special_1", "special_2"});

    double engine_verses[11] = {1.0, 0.9, 0.8, 0.7, 0.6, 0.35, 0.5, 0.4, 0.2, 0.0, 0.0};
    MapIni wh_ini;
    wh_ini.put("InheritWH", "Versus.heavy", "0.2");
    wh_ini.put("InheritWH", "Versus.heavy.ForceFire", "no");
    wh_ini.put("InheritWH", "Versus.immune_armor", "50%"); // explicit overrides 0%
    wh_ini.put("InheritWH", "Versus.sub_immune", "0.1");   // explicit overrides parent
    VersusTable t1;
    load_versus(wh_ini, "InheritWH", t1, engine_verses, 11);
    auto idx_of = [](char const *name) {
        auto const &reg = registries().armor_types;
        for (size_t i = 0; i < reg.size(); ++i)
            if (same_name(reg.at(i).name, name)) return (int)i;
        return -1;
    };
    CHECK(t1.at(idx_of("wood")) == 0.5);            // seeded from engine_verses
    CHECK(t1.at(idx_of("heavy")) == 0.2);           // explicit overrides engine_verses
    CHECK(t1.at(idx_of("sub_heavy")) == 0.2);       // inherits explicit heavy
    CHECK(t1.at(idx_of("sub_sub_heavy")) == 0.2);   // chained inheritance
    CHECK(!t1.flag_at(idx_of("sub_heavy"), 0));     // inherits ForceFire=no from heavy
    CHECK(t1.at(idx_of("immune_armor")) == 0.5);    // explicit overrides 0% default
    CHECK(t1.at(idx_of("sub_immune")) == 0.1);      // explicit overrides parent
    CHECK(t1.at(idx_of("cyc_a")) == 1.0);           // cycle terminates cleanly

    MapIni wh_empty;
    VersusTable t2;
    load_versus(wh_empty, "EmptyWH", t2, engine_verses, 11);
    CHECK(t2.at(idx_of("sub_heavy")) == 0.35);      // inherits engine_verses[heavy]
    CHECK(t2.at(idx_of("sub_sub_heavy")) == 0.35);  // chained to engine_verses[heavy]
    CHECK(t2.at(idx_of("immune_armor")) == 0.0);    // 0% default applies
    CHECK(t2.at(idx_of("sub_immune")) == 0.0);      // chained to 0% default

    // AllowZeroDamage=yes parsing + cached armor map invalidation on reload.
    MapIni zd_ini;
    zd_ini.put("ZeroWH", "AllowZeroDamage", "yes");
    zd_ini.put("ZeroWH", "CellSpread.MaxAffect", "5");
    WarheadExtData zd_ext;
    load_warhead_ext(zd_ini, "ZeroWH", zd_ext);
    CHECK(zd_ext.allow_zero_damage);
    CHECK(zd_ext.cell_spread_max_affect == 5);
    CHECK(zd_ext.has_any());

    registries().armor_types.clear();
    MapIni arm_ini2;
    arm_ini2.put("ArmorTypes", "brand_new_armor", "light");
    load_armor_types(arm_ini2, {"none", "flak", "plate", "light", "medium", "heavy", "wood", "steel", "concrete", "special_1", "special_2"});
    MapIni wh_ini2;
    wh_ini2.put("WH2", "Versus.brand_new_armor", "42%");
    VersusTable t3;
    load_versus(wh_ini2, "WH2", t3, engine_verses, 11);
    CHECK(std::fabs(t3.at(11) - 0.42) < 1e-6);
}

}  // namespace

int main()
{
    test_versus();
    test_flags();
    test_combat_model();
    test_target_gate();
    test_explicit_versus_flags();
    test_versus_inheritance_and_engine_verses();
    if (failures) {
        std::fprintf(stderr, "warhead: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("warhead: all checks passed\n");
    return 0;
}
