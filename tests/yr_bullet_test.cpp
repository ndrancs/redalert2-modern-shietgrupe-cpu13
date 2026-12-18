// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_bullet.hpp (the BulletType extension
// model): INI parsing and the pure gravity/scatter/retarget/terrain decisions.
// CI compiles it with g++.
#include "../yr/glue/yr_bullet.hpp"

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
    std::string read(std::string const &section, std::string const &key) const override
    {
        auto s = sections.find(section);
        if (s == sections.end()) return "";
        auto k = s->second.find(key);
        return k == s->second.end() ? "" : k->second;
    }
    std::vector<std::string> entries(std::string const &) const override { return {}; }
    void put(std::string const &section, std::string const &key, std::string const &value)
    {
        sections[section][key] = value;
    }
};

void test_load()
{
    MapIni ini;
    ini.put("B", "Armor", "custom_armor");
    ini.put("B", "AAOnly", "yes");
    ini.put("B", "Gravity", "0.5");
    ini.put("B", "Interceptable", "yes");
    ini.put("B", "Interceptable.DeleteOnIntercept", "yes");
    ini.put("B", "SubjectToLand", "no");
    ini.put("B", "SubjectToLand.Detonate", "no");
    ini.put("B", "SubjectToWater", "yes");
    ini.put("B", "ClusterScatter.Min", "100");
    ini.put("B", "ClusterScatter.Max", "200");
    ini.put("B", "Splits", "yes");
    ini.put("B", "RetargetSelf", "no");
    ini.put("B", "Parachuted", "yes");
    ini.put("B", "Parachuted.FallRate", "3");
    ini.put("B", "ZAdjust", "-10");
    ini.put("B", "MissileSafetyAltitude", "100");
    ini.put("B", "BallisticScatter.Min", "64");
    BulletExtData data;
    load_bullet_ext(ini, "B", data);
    CHECK(data.has_armor && data.armor == "custom_armor");
    CHECK(data.aa_only);
    CHECK(data.has_gravity && data.gravity == 0.5);
    CHECK(data.has_interceptable && data.interceptable && data.interceptable_delete_on_intercept);
    CHECK(data.has_subject_to_land && !data.subject_to_land && !data.subject_to_land_detonate);
    CHECK(data.has_subject_to_water && data.subject_to_water && data.subject_to_water_detonate);
    CHECK(data.cluster_scatter_min == 100 && data.cluster_scatter_max == 200);
    CHECK(data.splits);
    CHECK(!data.retarget_self);
    CHECK(data.parachuted && data.parachuted_fall_rate == 3);
    CHECK(data.z_adjust == -10);
    CHECK(data.has_missile_safety_altitude && data.missile_safety_altitude == 100);
    CHECK(data.has_ballistic_scatter_min && data.ballistic_scatter_min == 64);

    // Absent keys keep the engine/Phobos defaults.
    MapIni empty;
    BulletExtData plain;
    load_bullet_ext(empty, "B", plain);
    CHECK(!plain.has_gravity && !plain.has_armor && !plain.aa_only);
    CHECK(plain.cluster_scatter_min == 256 && plain.cluster_scatter_max == 512);
    CHECK(plain.subject_to_land_detonate && plain.subject_to_water_detonate);
    CHECK(plain.retarget_self && plain.retarget_self_probability == 0.5);
    CHECK(plain.parachuted_fall_rate == 1 && plain.splits_target_cell_range == 3);
}

void test_gravity()
{
    BulletExtData data;
    CHECK(adjusted_gravity(data, 6.0, false) == 6.0);   // the rules' gravity
    CHECK(adjusted_gravity(data, 6.0, true) == 3.0);    // a floater falls half as fast
    data.has_gravity = true;
    data.gravity = 2.0;
    CHECK(adjusted_gravity(data, 6.0, false) == 2.0);
    CHECK(adjusted_gravity(data, 6.0, true) == 1.0);
}

void test_scatter_and_retarget()
{
    BulletExtData data;
    CHECK(cluster_scatter(data, 0.0) == 256);   // the range's first value
    CHECK(cluster_scatter(data, 0.999) >= 511 && cluster_scatter(data, 0.999) <= 512);
    data.cluster_scatter_min = data.cluster_scatter_max = 400;
    CHECK(cluster_scatter(data, 0.5) == 400);
    data.cluster_scatter_min = 500;
    data.cluster_scatter_max = 100;
    CHECK(cluster_scatter(data, 0.5) == 500);   // inverted: the minimum

    BulletExtData retarget;
    CHECK(retarget_self(retarget, 0.4));         // default probability 0.5
    CHECK(!retarget_self(retarget, 0.6));
    retarget.retarget_self = false;
    CHECK(!retarget_self(retarget, 0.0));
    retarget.retarget_self = true;
    retarget.retarget_self_probability = 1.0;
    CHECK(retarget_self(retarget, 1.0));
}

void test_terrain_subjects()
{
    BulletExtData data;
    bool detonate = true;
    // No type keys: the rules' defaults decide.
    CHECK(subject_to_terrain(data, true, false, true, false, &detonate) && detonate);
    CHECK(!subject_to_terrain(data, true, false, false, false, &detonate) && !detonate);
    CHECK(subject_to_terrain(data, false, true, true, true, &detonate) && detonate);
    // A type key overrides the rules' default; Detonate is independent.
    data.has_subject_to_land = true;
    data.subject_to_land = true;
    data.subject_to_land_detonate = false;
    CHECK(subject_to_terrain(data, true, false, false, false, &detonate) && !detonate);
    data.subject_to_land = false;
    CHECK(!subject_to_terrain(data, true, false, true, false, &detonate) && !detonate);
}

void test_airburst_extras()
{
    MapIni ini;
    ini.put("B", "Airburst.TargetAsSource.SkipHeight", "yes");
    ini.put("B", "Splits.TargetingDistance", "640");
    ini.put("B", "Splits.TargetingDistance.Cylindrical", "yes");
    ini.put("B", "AirburstWeapon.ApplyFirepowerMult", "yes");
    ini.put("B", "AirburstWeapon.SourceScatterMin", "10");
    ini.put("B", "AirburstWeapon.SourceScatterMax", "30");
    ini.put("B", "AirburstWeapon.UseFiringEffects", "no");
    ini.put("B", "AirburstWeapon.HeadToTarget", "yes");
    ini.put("B", "AirburstWeapon.RadialFireSegments", "4");
    BulletExtData data;
    load_bullet_ext(ini, "B", data);
    CHECK(data.has_airburst_target_as_source_skip_height && data.airburst_target_as_source_skip_height);
    CHECK(data.splits_targeting_distance == 640 && data.has_splits_targeting_distance_cylindrical &&
          data.splits_targeting_distance_cylindrical);
    CHECK(data.has_airburst_weapon_apply_firepower && data.airburst_weapon_apply_firepower);
    CHECK(data.airburst_weapon_source_scatter_min == 10 && data.airburst_weapon_source_scatter_max == 30);
    CHECK(data.has_airburst_weapon_use_firing_effects && !data.airburst_weapon_use_firing_effects);
    CHECK(data.has_airburst_weapon_head_to_target && data.airburst_weapon_head_to_target);
    CHECK(data.airburst_weapon_radial_fire_segments == 4);
    CHECK(airburst_source_scatter(data, 0.0) == 10);
    CHECK(airburst_source_scatter(data, 0.5) == 20);
    CHECK(airburst_source_scatter(data, 1.0) == 30);

    BulletExtData plain;
    CHECK(plain.splits_targeting_distance == 1280);
    CHECK(airburst_source_scatter(plain, 0.5) == 0);
    plain.airburst_weapon_source_scatter_min = 50;
    plain.airburst_weapon_source_scatter_max = 10;   // inverted: the minimum
    CHECK(airburst_source_scatter(plain, 0.5) == 50);
}

}  // namespace

int main()
{
    test_load();
    test_gravity();
    test_scatter_and_retarget();
    test_terrain_subjects();
    test_airburst_extras();
    if (failures) {
        std::fprintf(stderr, "bullet ext: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("bullet ext: all checks passed\n");
    return 0;
}
