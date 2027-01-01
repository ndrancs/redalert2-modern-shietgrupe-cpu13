// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for the extension layer's C bridge (ra2port/yr_ext_host.h
// and port/src/yr_ext_host.cpp), the way a YR unit reaches it: an INI of
// ordered key/value pairs and opaque engine pointers. CI compiles it with g++.
#include "ra2port/yr_ext_host.h"
#include "ra2port/ext_activation.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <utility>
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

void put(std::string const &section, std::string const &key, std::string const &value);
char const *test_read(void *, char const *section, char const *key);
int test_entries(void *, char const *section, char const *(*emit)(void *, char const *), void *context);
char const *test_armor_name(int index);

struct BuildLimitFixture {
    std::map<std::string, int> owned;
    std::map<std::string, int> deployed;
    std::map<std::string, int> upgrade_count;
    std::set<std::string> queued;
    std::vector<std::pair<std::string, int>> removals;
    std::string unsupported_name;
};

struct PrerequisiteFixture { std::set<std::string> owned; };

int prerequisite_owned(void *opaque, char const *name)
{
    if (!name || !*name) return -1;
    PrerequisiteFixture *fixture = (PrerequisiteFixture *)opaque;
    if (std::string(name) == "UNKNOWN") return -1;
    return fixture->owned.count(name) ? 1 : 0;
}

int factory_owner_resolve(void *, char const *name)
{
    if (!name) return -1;
    if (std::string(name) == "Americans") return 0;
    if (std::string(name) == "Russians") return 1;
    return -1;
}

void test_factory_owners_bridge()
{
    int type = 86;
    int origins[] = {1};
    CHECK(!yr_ext_factory_owners_configured(&type));
    yr_ext_ini_store(&type, "factoryOWNERS", "Americans");
    CHECK(yr_ext_factory_owners_configured(&type));
    yr_ext_ini_store(&type, "FactoryOwners.Forbidden", "");
    yr_ext_ini_store(&type, "FactoryOwners.Forbidden", nullptr);
    CHECK(yr_ext_factory_owners_configured(&type));
    CHECK(yr_ext_factory_owners_allowed(&type, origins, 1, 0, 0, 0,
                                        factory_owner_resolve, nullptr) == 0);
    origins[0] = 0;
    CHECK(yr_ext_factory_owners_allowed(&type, origins, 1, 0, 0, 0,
                                        factory_owner_resolve, nullptr) == 1);
    yr_ext_ini_store(&type, "FactoryOwners", nullptr);
    yr_ext_ini_store(&type, "FactoryOwners.Forbidden", "Russians");
    origins[0] = 1;
    CHECK(yr_ext_factory_owners_allowed(&type, origins, 1, 0, 0, 0,
                                        factory_owner_resolve, nullptr) == 0);
    CHECK(yr_ext_factory_owners_allowed(&type, origins, 1, 0, 1, 1,
                                        factory_owner_resolve, nullptr) == 1);
    CHECK(yr_ext_factory_owners_allowed(&type, origins, 1, 0, 0, 1,
                                        factory_owner_resolve, nullptr) == 0);
    yr_ext_ini_store(&type, "FactoryOwners.Forbidden", "UnknownCountry");
    CHECK(yr_ext_factory_owners_allowed(&type, origins, 1, 0, 0, 0,
                                        factory_owner_resolve, nullptr) == -1);
    yr_ext_ini_store(&type, "FactoryOwners.Forbidden", nullptr);

    CHECK(!yr_ext_factory_owners_configured(&type));
    int building = 87, building_type = 88, captured_house = 89;
    CHECK(yr_ext_building_factory_owner_register(&building, 0) == 0);
    CHECK(yr_ext_building_factory_owner_register(&building, 1) == 0); // capture never rewrites origin
    CHECK(yr_ext_building_factory_owner(&building) == 0);
    CHECK(yr_ext_building_factory_owner_capture(&building, &building_type, &captured_house) == 0);
    yr_ext_ini_store(&building_type, "FactoryOwners.Permanent", "yes");
    CHECK(yr_ext_building_factory_owner_capture(&building, &building_type, &captured_house) == 1);
    CHECK(yr_ext_house_factory_plan_mask(&captured_house) == 1u);
    yr_ext_building_factory_owner_forget(&building);
    CHECK(yr_ext_building_factory_owner(&building) == -1);
    yr_ext_ini_store(&building_type, "FactoryOwners.Permanent", nullptr);
}

int build_limit_owned(void *opaque, char const *name, int include_deploy,
                      char const *const *targets, int target_count, int *supported)
{
    BuildLimitFixture *fixture = (BuildLimitFixture *)opaque;
    std::string key = name ? name : "";
    if (key == fixture->unsupported_name) {
        if (supported) *supported = 0;
        return 0;
    }
    if (supported) *supported = 1;
    if (target_count > 0) {
        if (!targets || !targets[0] || std::string(targets[0]) != "GAPOWR") {
            if (supported) *supported = 0;
            return 0;
        }
        return fixture->upgrade_count[key];
    }
    int count = fixture->owned[key];
    if (include_deploy) count += fixture->deployed[key];
    return count;
}

int build_limit_queued(void *opaque, char const *name, int *supported)
{
    BuildLimitFixture *fixture = (BuildLimitFixture *)opaque;
    if (supported) *supported = 1;
    return fixture->queued.count(name ? name : "") ? 1 : 0;
}

int build_limit_remove(void *opaque, char const *name, int count)
{
    BuildLimitFixture *fixture = (BuildLimitFixture *)opaque;
    fixture->removals.push_back(std::make_pair(name ? name : "", count));
    return 1;
}

void test_build_limit_group_bridge()
{
    put("General", "BuildLimitGroup.ContentIfAnyMatch", "no");
    put("General", "BuildLimitGroup.NotBuildableIfQueueMatch", "no");
    put("ITEM", "BuildLimitGroup.Types", "MTNK,FV");
    put("ITEM", "BuildLimitGroup.Nums", "3");
    put("MTNK", "BuildLimitGroup.Factor", "2");
    put("FV", "BuildLimitGroup.Factor", "1");
    put("UPG", "PowersUp.Buildings", "GAPOWR");
    put("ITEM2", "BuildLimitGroup.Types", "UPG");
    put("ITEM2", "BuildLimitGroup.Nums", "1");
    put("UPG2", "PowersUpBuilding", "GAPOWR");
    put("ITEM3", "BuildLimitGroup.Types", "UPG2");
    put("ITEM3", "BuildLimitGroup.Nums", "1");

    yr_ext_load_rules(test_read, test_entries, test_armor_name, 11, nullptr);
    int item_key = 70, item2_key = 71, item3_key = 74, fv_key = 72, upg_key = 73, upg2_key = 75;
    yr_ext_cache_type(&item_key, "ITEM");
    yr_ext_cache_type(&item2_key, "ITEM2");
    yr_ext_cache_type(&item3_key, "ITEM3");
    yr_ext_cache_type(&fv_key, "FV");
    yr_ext_cache_type(&upg_key, "UPG");
    yr_ext_cache_type(&upg2_key, "UPG2");
    yr_ext_build_limit_add_powerup_target(&upg2_key, "GAPOWR");

    BuildLimitFixture fixture;
    fixture.deployed["MTNK"] = 1;
    int handled = 0;
    CHECK(yr_ext_build_limit_group(&item_key, &fixture, build_limit_owned,
                                   build_limit_queued, build_limit_remove, 0, &handled) == 1);
    CHECK(handled == 1); // deployed group type contributes two (Factor=2), below 3
    fixture.deployed["MTNK"] = 2;
    CHECK(yr_ext_build_limit_group(&item_key, &fixture, build_limit_owned,
                                   build_limit_queued, build_limit_remove, 0, &handled) == -1);
    CHECK(handled == 1);
    CHECK(fixture.removals.size() == 1 && fixture.removals[0].first == "ITEM" &&
          fixture.removals[0].second == -1);

    fixture.upgrade_count["UPG"] = 1;
    CHECK(yr_ext_build_limit_group(&item2_key, &fixture, build_limit_owned,
                                   build_limit_queued, build_limit_remove, 0, &handled) == -1);
    CHECK(handled == 1); // PowersUp.Buildings uses installed-upgrade count
    fixture.upgrade_count["UPG2"] = 1;
    CHECK(yr_ext_build_limit_group(&item3_key, &fixture, build_limit_owned,
                                   build_limit_queued, build_limit_remove, 0, &handled) == -1);
    CHECK(handled == 1); // validated legacy PowersUpBuilding also uses installed upgrades

    fixture.unsupported_name = "MTNK";
    CHECK(yr_ext_build_limit_group(&item_key, &fixture, build_limit_owned,
                                   build_limit_queued, build_limit_remove, 0, &handled) == 0);
    CHECK(handled == 0); // unknown engine input is masked, not guessed
}

void test_general_bool_bridge()
{
    put("General", "EngineerAlwaysCaptureTech", "no");
    CHECK(yr_ext_general_bool("EngineerAlwaysCaptureTech", 1) == 0);
    put("General", "EngineerAlwaysCaptureTech", "yes");
    CHECK(yr_ext_general_bool("EngineerAlwaysCaptureTech", 0) == 1);
    put("General", "EngineerAlwaysCaptureTech", "invalid");
    CHECK(yr_ext_general_bool("EngineerAlwaysCaptureTech", 0) == 0);
    CHECK(yr_ext_general_bool("MissingGeneralBoolean", 1) == 1);
    CHECK(yr_ext_general_bool(nullptr, 0) == 0);
}

void test_prerequisite_alternatives_bridge()
{
    int key = 79;
    PrerequisiteFixture fixture;
    yr_ext_ini_store(&key, "Prerequisite.Lists", "1");
    yr_ext_ini_store(&key, "Prerequisite.List1", "GAPILE, GATECH");
    CHECK(yr_ext_ini_has(&key, "Prerequisite.List1") == 1);
    fixture.owned = {"GAPILE", "GATECH"};
    CHECK(yr_ext_prerequisite_alternatives(&key, &fixture, prerequisite_owned) == 1);
    fixture.owned = {"GAPILE"};
    CHECK(yr_ext_prerequisite_alternatives(&key, &fixture, prerequisite_owned) == 0);

    // List0 replaces vanilla prerequisites; an empty but present List0 is a
    // valid always-satisfied list and must not be mistaken for absence.
    yr_ext_ini_store(&key, "Prerequisite.List0", "GAPILE");
    fixture.owned.clear();
    CHECK(yr_ext_prerequisite_alternatives(&key, &fixture, prerequisite_owned) == -1);
    yr_ext_ini_store(&key, "Prerequisite.List0", "");
    CHECK(yr_ext_ini_has(&key, "Prerequisite.List0") == 1);
    CHECK(yr_ext_prerequisite_alternatives(&key, &fixture, prerequisite_owned) == 1);

    yr_ext_ini_store(&key, "Prerequisite.List0", "UNKNOWN");
    CHECK(yr_ext_prerequisite_alternatives(&key, &fixture, prerequisite_owned) == -1);
    yr_ext_ini_store(&key, "Prerequisite.Lists", nullptr);
    yr_ext_ini_store(&key, "Prerequisite.List0", nullptr);
    yr_ext_ini_store(&key, "Prerequisite.List1", nullptr);
}

void test_negative_prerequisite_bridge()
{
    int key = 80;
    PrerequisiteFixture fixture;
    yr_ext_ini_store(&key, "Prerequisite.Negative", "NATECH, NAWEAP");
    fixture.owned = {"GAPILE"};
    CHECK(yr_ext_negative_prerequisites(&key, &fixture, prerequisite_owned) == 0);
    fixture.owned.insert("NAWEAP");
    CHECK(yr_ext_negative_prerequisites(&key, &fixture, prerequisite_owned) == 1);
    yr_ext_ini_store(&key, "Prerequisite.Negative", "UNKNOWN");
    CHECK(yr_ext_negative_prerequisites(&key, &fixture, prerequisite_owned) == -1);
    yr_ext_ini_store(&key, "Prerequisite.Negative", "");
    CHECK(yr_ext_negative_prerequisites(&key, &fixture, prerequisite_owned) == 0);
    yr_ext_ini_store(&key, "Prerequisite.Negative", nullptr);
}

void test_required_theater_bridge()
{
    int key = 81;
    yr_ext_ini_store(&key, "Prerequisite.RequiredTheaters", "SNOW, NEWURBAN");
    CHECK(yr_ext_required_theater(&key, "SNOW") == 1);
    CHECK(yr_ext_required_theater(&key, "DESERT") == 0);
    yr_ext_ini_store(&key, "Prerequisite.RequiredTheaters", "UNKNOWN");
    CHECK(yr_ext_required_theater(&key, "SNOW") == -1);
    yr_ext_ini_store(&key, "Prerequisite.RequiredTheaters", "");
    CHECK(yr_ext_required_theater(&key, "SNOW") == 1);
    yr_ext_ini_store(&key, "Prerequisite.RequiredTheaters", nullptr);
}

void test_stolen_tech_prerequisite_bridge()
{
    int type_key = 82, house_key = 83;
    yr_ext_ini_store(&type_key, "Prerequisite.StolenTechs", "1, 11");
    CHECK(yr_ext_prerequisite_stolen_techs(&type_key, &house_key) == -1);
    CHECK(yr_ext_house_mark_stolen_tech(&house_key, 1) == 1);
    CHECK(yr_ext_house_has_stolen_tech(&house_key, 1) == 1);
    CHECK(yr_ext_prerequisite_stolen_techs(&type_key, &house_key) == -1);
    CHECK(yr_ext_house_mark_stolen_tech(&house_key, 11) == 1);
    CHECK(yr_ext_prerequisite_stolen_techs(&type_key, &house_key) == 1);
    CHECK(yr_ext_house_mark_stolen_tech(&house_key, 32) == 0);
    CHECK(yr_ext_house_has_stolen_tech(&house_key, -1) == -1);
    yr_ext_ini_store(&type_key, "Prerequisite.StolenTechs", "-1");
    CHECK(yr_ext_prerequisite_stolen_techs(&type_key, &house_key) == 0);
    yr_ext_ini_store(&type_key, "Prerequisite.StolenTechs", "invalid");
    CHECK(yr_ext_prerequisite_stolen_techs(&type_key, &house_key) == -2);
    yr_ext_ini_store(&type_key, "Prerequisite.StolenTechs", nullptr);

    int building_type = 84, thief_house = 85;
    yr_ext_ini_store(&building_type, "SpyEffect.StolenTechIndex", "2, 31");
    CHECK(yr_ext_building_steal_tech(&building_type, &thief_house) == 0);
    yr_ext_ini_store(&building_type, "SpyEffect.Custom", "yes");
    CHECK(yr_ext_building_steal_tech(&building_type, &thief_house) == 2);
    CHECK(yr_ext_house_has_stolen_tech(&thief_house, 2) == 1);
    CHECK(yr_ext_house_has_stolen_tech(&thief_house, 31) == 1);
    yr_ext_ini_store(&building_type, "SpyEffect.StolenTechIndex", "32");
    CHECK(yr_ext_building_steal_tech(&building_type, &thief_house) == -1);
    yr_ext_ini_store(&building_type, "SpyEffect.StolenTechIndex", nullptr);
    yr_ext_ini_store(&building_type, "SpyEffect.Custom", nullptr);
}

// The engine's INI in a test: sections of ordered key/value pairs.
std::map<std::string, std::map<std::string, std::string>> sections;
std::map<std::string, std::vector<std::string>> order;

void put(std::string const &section, std::string const &key, std::string const &value)
{
    sections[section][key] = value;
    order[section].push_back(key);
}

char const *test_read(void *, char const *section, char const *key)
{
    static std::string value;
    value = sections[section][key];
    return value.c_str();
}

int test_entries(void *, char const *section, char const *(*emit)(void *, char const *), void *context)
{
    int count = 0;
    for (std::string const &key : order[section]) {
        emit(context, key.c_str());
        ++count;
    }
    return count;
}

char const *test_armor_name(int index)
{
    static char const *names[] = {"none", "flak", "plate", "light", "medium", "heavy",
                                  "wood", "steel", "concrete", "special_1", "special_2"};
    return index >= 0 && index < 11 ? names[index] : "";
}

// Stands in for a TechnoTypeClass pointer.
int mtnk_key = 0, htnk_key = 1, apoc_key = 2, plain_key = 3, conv_key = 4, spd_key = 5, crit_key = 6;
// Stands in for a BulletTypeClass pointer.
int bullet_key = 0;
// Stand in for WeaponTypeClass and WarheadTypeClass pointers.
int rad_weapon_key = 10, rad_weapon2_key = 11, fire_once_weapon_key = 12, rad_warhead_key = 20;
int rof_type_key = 30, disarm_type_key = 31, adv_shield_type_key = 32, init_hp_type_key = 33, discard_type_key = 34, curley_type_key = 35;
int crit_wh_key = 40, pen_wh_key = 41, brk_wh_key = 42, ae_wh_key = 43, rm_wh_key = 44, house_wh_key = 45;
int parabola_bullet_key = 50, bombard_bullet_key = 51;

void one_attach_effect()
{
    void *techno = (void *)1;
    yr_ext_techno_init(techno, &mtnk_key, "MTNK");
    CHECK(yr_ext_techno_damage(techno, nullptr, 100) == 50);
    CHECK(yr_ext_techno_damage(techno, nullptr, 101) == 50);   // (int)(101 * 0.5) = 50
    // Three frames: it expires, and damage is whole again.
    for (int frame = 0; frame < 3; ++frame) yr_ext_techno_ai(techno, &mtnk_key, "MTNK");
    CHECK(yr_ext_techno_damage(techno, nullptr, 100) == 100);
    // A reused address does not inherit the old effects once destroyed.
    yr_ext_techno_init(techno, &mtnk_key, "MTNK");
    CHECK(yr_ext_techno_damage(techno, nullptr, 100) == 50);
    yr_ext_techno_destroy(techno);
    CHECK(yr_ext_techno_damage(techno, nullptr, 100) == 100);
}

void one_shield()
{
    void *techno = (void *)4;
    yr_ext_techno_init(techno, &htnk_key, "HTNK");
    CHECK(yr_ext_techno_damage(techno, nullptr, 30) == 0);     // absorbed, 70 left
    CHECK(yr_ext_techno_damage(techno, nullptr, 100) == 30);   // breaks: 30 through
    CHECK(yr_ext_techno_damage(techno, nullptr, 10) == 10);    // broken: nothing to absorb
    for (int frame = 0; frame < 2; ++frame) yr_ext_techno_ai(techno, &htnk_key, "HTNK");
    CHECK(yr_ext_techno_damage(techno, nullptr, 30) == 0);     // respawned
    yr_ext_techno_destroy(techno);
    CHECK(yr_ext_techno_damage(techno, nullptr, 30) == 30);
}

// A reset is a full teardown: a live techno's shield points into the type
// registry, so the objects must be cleared before the types they point at.
// A stale entry would be a read of the freed ShieldType on the next damage
// (AddressSanitizer reports it in CI's sanitizer run).
void reset_releases_state()
{
    // The BuildLimit fixture performs a fresh rules load near the end of the
    // suite. Recreate the engine's per-type cache before using HTNK here.
    yr_ext_cache_type(&htnk_key, "HTNK");
    void *techno = (void *)77;
    yr_ext_techno_init(techno, &htnk_key, "HTNK");
    CHECK(yr_ext_techno_damage(techno, nullptr, 30) == 0);   // the shield is live
    ra2port::ext_reset();
    ra2port::ext_configure(true, false);
    yr_ext_load_rules(test_read, test_entries, test_armor_name, 11, nullptr);
    yr_ext_cache_type(&htnk_key, "HTNK");
    // The old pointer has no shield any more: the damage passes untouched.
    CHECK(yr_ext_techno_damage(techno, nullptr, 30) == 30);
}

// The extension state lives in the game's save stream as one length-prefixed
// block (docs/PHOBOS-PERSISTENCE.md): written from the live tables by stable
// id and type name, read back into them after the engine re-created the objects.
void save_and_load()
{
    void *techno = (void *)21;
    yr_ext_techno_init(techno, &htnk_key, "HTNK");   // the Test shield + Power effect
    CHECK(yr_ext_techno_damage(techno, nullptr, 30) == 0);

    auto id_of = [](void *object, void *) -> unsigned long long { return (unsigned long long)(uintptr_t)object; };
    auto find = [](unsigned long long id, void *) -> void * { return (void *)(uintptr_t)id; };
    auto type_of = [](void *, void *) -> char const * { return "HTNK"; };
    auto write = [](void *context, void const *data, int size) -> int {
        ((std::string *)context)->append((char const *)data, size);
        return 1;
    };
    auto read = [](void *context, void *data, int size) -> int {
        std::string &in = *(std::string *)context;
        if ((int)in.size() < size) return 0;
        in.copy((char *)data, size);
        in.erase(0, size);
        return 1;
    };

    // No RadSite state in this check: the site callbacks are the empty case.
    auto site_id = [](void *, void *) -> unsigned long long { return 0; };
    auto cell_xy = [](void *, int *, int *, void *) -> int { return 0; };
    auto site_of = [](unsigned long long, void *) -> void * { return nullptr; };
    auto cell_at = [](int, int, void *) -> void * { return nullptr; };
    auto house_id = [](void *house, void *) -> unsigned long long { return (unsigned long long)(uintptr_t)house; };
    auto house_of = [](unsigned long long id, void *) -> void * { return (void *)(uintptr_t)id; };
    int house = 22;
    CHECK(yr_ext_house_mark_stolen_tech(&house, 11) == 1);
    int building = 23, building_type = 24;
    CHECK(yr_ext_building_factory_owner_register(&building, 0) == 0);
    yr_ext_ini_store(&building_type, "FactoryOwners.Permanent", "yes");
    CHECK(yr_ext_building_factory_owner_capture(&building, &building_type, &house) == 1);

    std::string block;
    CHECK(yr_ext_save_write(id_of, type_of, site_id, cell_xy, house_id, write, &block) > 4);
    // A load begins: the per-object tables are empty, as after Clear_Scenario.
    yr_ext_save_begin();
    CHECK(yr_ext_house_has_stolen_tech(&house, 11) == 0);
    CHECK(yr_ext_building_factory_owner(&building) == -1);
    CHECK(yr_ext_techno_damage(techno, nullptr, 30) == 30);
    std::string remaining = block;
    CHECK(yr_ext_save_read(find, type_of, site_of, cell_at, house_of, read, &remaining) > 0);
    CHECK(yr_ext_house_has_stolen_tech(&house, 11) == 1);
    CHECK(yr_ext_house_factory_plan_mask(&house) == 1u);
    CHECK(yr_ext_building_factory_owner(&building) == 0);
    // The saved shield (70 hp left) is back and absorbs again.
    CHECK(yr_ext_techno_damage(techno, nullptr, 30) == 0);
    // A saved block whose owner type no longer matches is refused as a whole.
    yr_ext_save_begin();
    std::string again = block;
    auto other_type = [](void *, void *) -> char const * { return "MTNK"; };
    CHECK(yr_ext_save_read(find, other_type, site_of, cell_at, house_of, read, &again) == 0);
    CHECK(yr_ext_techno_damage(techno, nullptr, 30) == 30);
    // An object the save names but that no longer exists: refused, nothing changed.
    auto no_object = [](unsigned long long, void *) -> void * { return nullptr; };
    std::string third = block;
    CHECK(yr_ext_save_read(no_object, type_of, site_of, cell_at, house_of, read, &third) == 0);
    yr_ext_techno_destroy(techno);
    yr_ext_ini_store(&building_type, "FactoryOwners.Permanent", nullptr);
}

// A bullet type with Trajectory=Straight drives the per-bullet table: Unlimbo
// aims the launch velocity, AI counts the fuse and adds gravity back, and the
// entry is erased on detonation, before a load's in-place reconstruction, and on
// destruction (a reused address inherits nothing).
void bullet_trajectory()
{
    void *bullet = (void *)51;
    double vx = 1, vy = 2, vz = 3;
    // A type without Trajectory= leaves the velocity alone.
    yr_ext_bullet_unlimbo(bullet, &plain_key, 0, 0, 0, 100, 0, 0, 0, &vx, &vy, &vz);
    CHECK(vx == 1 && vy == 2 && vz == 3);
    // [120MM]: Trajectory=Straight, Speed=50, DetonationDistance=10.
    yr_ext_bullet_unlimbo(bullet, &bullet_key, 0, 0, 0, 100, 0, 0, 0, &vx, &vy, &vz);
    CHECK(std::fabs(vx - 50.0) < 1e-9 && vy == 0 && vz == 0);

    int tx = 100, ty = 0, tz = 0;
    vx = 50; vy = 0; vz = 0;
    CHECK(yr_ext_bullet_ai(bullet, 0, 0, 0, 100, 0, 0, 6.0, &tx, &ty, &tz, &vx, &vy, &vz) == 0);
    CHECK(std::fabs(vz - 6.0) < 1e-9);   // the engine's gravity added back
    CHECK(tx == 100 && ty == 0 && tz == 0);
    // 10 leptons away is not inside the arrival distance; 5 is.
    vx = 50; vz = 0;
    CHECK(yr_ext_bullet_ai(bullet, 90, 0, 0, 100, 0, 0, 0, &tx, &ty, &tz, &vx, &vy, &vz) == 0);
    vx = 50; vz = 0;
    CHECK(yr_ext_bullet_ai(bullet, 95, 0, 0, 100, 0, 0, 0, &tx, &ty, &tz, &vx, &vy, &vz) == 1);
    // Erased on detonation.
    vx = 7; vy = 8; vz = 9;
    CHECK(yr_ext_bullet_ai(bullet, 95, 0, 0, 100, 0, 0, 0, &tx, &ty, &tz, &vx, &vy, &vz) == 0);
    CHECK(vx == 7 && vy == 8 && vz == 9);

    // A load erases before the in-place reconstruction and re-creates after it.
    yr_ext_bullet_load_begin(bullet);
    vx = 50; vy = 0; vz = 0;
    CHECK(yr_ext_bullet_ai(bullet, 0, 0, 0, 100, 0, 0, 0, &tx, &ty, &tz, &vx, &vy, &vz) == 0);
    yr_ext_bullet_load_end(bullet, &bullet_key, 0, 0, 0, 100, 0, 0);
    vx = 50; vy = 0; vz = 0;
    CHECK(yr_ext_bullet_ai(bullet, 0, 0, 0, 100, 0, 0, 0, &tx, &ty, &tz, &vx, &vy, &vz) == 0);

    // Destroyed: the table has no entry for the address any more.
    yr_ext_bullet_destroy(bullet);
    vx = 7; vy = 8; vz = 9;
    CHECK(yr_ext_bullet_ai(bullet, 0, 0, 0, 100, 0, 0, 0, &tx, &ty, &tz, &vx, &vy, &vz) == 0);
    CHECK(vx == 7 && vy == 8 && vz == 9);
}

// The AttachEffect speed multiplier is applied to the engine's own final speed.
void speed_multiplier()
{
    void *techno = (void *)31;
    yr_ext_techno_init(techno, &spd_key, "SPD");
    CHECK(yr_ext_techno_speed(techno, 100) == 200);
    CHECK(yr_ext_techno_speed(techno, 0) == 0);
    yr_ext_techno_destroy(techno);
    CHECK(yr_ext_techno_speed(techno, 100) == 100);
}

// A target type's own ImmuneToCrit blocks the warhead's crit bonus, like a
// shield's does.
void type_immune_to_crit()
{
    void *ordinary = (void *)61;
    yr_ext_techno_init(ordinary, &plain_key, "GAPOWR");
    CHECK(yr_ext_techno_damage_ex(ordinary, nullptr, &crit_wh_key, 100, 0) == 140);   // CritWH: +40
    yr_ext_techno_destroy(ordinary);
    void *immune = (void *)62;
    yr_ext_techno_init(immune, &crit_key, "CRITIMM");
    CHECK(yr_ext_techno_damage_ex(immune, nullptr, &crit_wh_key, 100, 0) == 100);
    yr_ext_techno_destroy(immune);
}

void shield_then_armor()
{
    void *techno = (void *)5;
    yr_ext_techno_init(techno, &apoc_key, "APOC");
    // The 40-point shield takes what it can, then the effect halves the rest:
    CHECK(yr_ext_techno_damage(techno, nullptr, 100) == 30);   // (100 - 40) * 0.5
    CHECK(yr_ext_techno_damage(techno, nullptr, 10) == 5);     // shield broken, armor only
}

// An in-place type conversion (Ares's Convert.Water/Land, a transformation)
// replaces the old type's own AttachEffect at the next update; effects from
// other sources and the type's shield are handled once, not duplicated
// (PLANTOMODS M1).
void type_conversion()
{
    void *techno = (void *)8;
    yr_ext_techno_init(techno, &mtnk_key, "MTNK");     // Haste: armor x0.5
    CHECK(yr_ext_techno_damage(techno, nullptr, 100) == 50);
    // The same pointer, now the other type: Haste goes and ConvBuff stays out
    // of damage (firepower only); a second equivalent update adds nothing.
    yr_ext_techno_ai(techno, &conv_key, "CONV");
    CHECK(yr_ext_techno_damage(techno, nullptr, 100) == 100);
    yr_ext_techno_ai(techno, &conv_key, "CONV");
    CHECK(yr_ext_techno_damage(techno, nullptr, 100) == 100);
    // The shield follows the type: HTNK's type has one, the next does not.
    void *second = (void *)9;
    yr_ext_techno_init(second, &htnk_key, "HTNK");
    CHECK(yr_ext_techno_damage(second, nullptr, 30) == 0);
    yr_ext_techno_ai(second, &plain_key, "GAPOWR");
    CHECK(yr_ext_techno_damage(second, nullptr, 30) == 30);
    yr_ext_techno_destroy(second);
    yr_ext_techno_destroy(techno);
}

// A warhead's Versus for the extension armor types, and the armor index lookup
// that keeps the engine's own indices meaning what they mean.
void warhead_versus()
{
    int warhead_key = 0;   // stands in for a WarheadTypeClass pointer
    yr_ext_cache_warhead(&warhead_key, "VersusWH");
    CHECK(yr_ext_armor_index("alpha") == 11);        // the first type after the engine's 11
    CHECK(yr_ext_armor_index("ALPHA") == 11);        // case-insensitive, as _strcmpi
    CHECK(yr_ext_armor_index("wood") == -1);         // an engine armor: its own path
    CHECK(yr_ext_armor_index("none") == -1);
    CHECK(yr_ext_armor_index("unobtainium") == -1);
    CHECK(yr_ext_armor_count() == 12);
    CHECK(std::string(yr_ext_armor_name(11)) == "alpha");
    CHECK(std::string(yr_ext_armor_name(6)) == "wood");
    CHECK(std::string(yr_ext_armor_name(12)) == "");
    CHECK(yr_ext_warhead_versus(&warhead_key, 11) == 0.25);
    int force_fire = -1, retaliate = -1, passive_acquire = -1;
    yr_ext_versus_flags(0.02, &force_fire, &retaliate, &passive_acquire);
    CHECK(force_fire == 1 && retaliate == 1 && passive_acquire == 0);
    yr_ext_versus_flags(0.0, &force_fire, &retaliate, &passive_acquire);
    CHECK(force_fire == 0 && retaliate == 0 && passive_acquire == 0);
    CHECK(yr_ext_warhead_versus(&warhead_key, 6) == 1.0);    // no Versus.wood: neutral
    CHECK(yr_ext_warhead_versus(&warhead_key, 12) == 1.0);   // beyond the table
    CHECK(yr_ext_warhead_versus((void *)123, 11) == 1.0);    // an unknown warhead
}

// The hits a radiation damage call produces, for the checks.
struct RadHits {
    int count = 0;
    int types[8] = {};
    int damage[8] = {};
    void *warheads[8] = {};
    void *houses[8] = {};
    void *invokers[8] = {};
};

void collect_rad_hit(void *context, int type, int damage, void *warhead, void *house, void *invoker)
{
    RadHits *hits = (RadHits *)context;
    if (hits->count >= 8) return;
    hits->types[hits->count] = type;
    hits->damage[hits->count] = damage;
    hits->warheads[hits->count] = warhead;
    hits->houses[hits->count] = house;
    hits->invokers[hits->count] = invoker;
    ++hits->count;
}

// Multi-type radiation fields: a site takes its weapon's RadType; its delays,
// colour and damage follow that type, and the cell keeps one entry per site.
void radiation()
{
    void *site = (void *)101, *site2 = (void *)102, *cell = (void *)201;
    RadHits hits;
    // No type yet: every seam is the engine's value.
    CHECK(yr_ext_radsite_level_delay(site, 5) == 5);
    int red = 1, green = 2, blue = 3;
    double light = 1.0, tint = 1.0;
    yr_ext_radsite_activate_color(site, &red, &green, &blue, &light, &tint);
    CHECK(red == 1 && green == 2 && blue == 3 && light == 1.0 && tint == 1.0);
    CHECK(yr_ext_radsite_damage(cell, 0, collect_rad_hit, &hits) == 0);
    CHECK(hits.count == 0);

    // [RADW] RadType=Hot.
    yr_ext_radsite_set_type(site, &rad_weapon_key, (void *)301, (void *)302);
    yr_ext_radsite_set_type(site2, &rad_weapon_key, (void *)303, (void *)304);
    CHECK(yr_ext_radsite_level_delay(site, 5) == 7);
    CHECK(yr_ext_radsite_light_delay(site, 5) == 9);
    CHECK(yr_ext_radsite_duration_multiple(site, 100) == 50);   // the type's own
    CHECK(yr_ext_radsite_duration_multiple(cell, 100) == 100);  // no site: the engine's
    yr_ext_radsite_activate_color(site, &red, &green, &blue, &light, &tint);
    CHECK(red == 255 && green == 128 && blue == 0);
    CHECK(light == 1.0 && tint == 1.0);   // the defaults this test passed

    // Two sites radiate the cell; each entry is capped at LevelMax (20).
    yr_ext_radsite_update(site, cell, 0, 15);
    yr_ext_radsite_update(site2, cell, 0, 5);
    // Frame 5 is due for RadApplicationDelay=5: 15*0.5 and (20-15 capped) 5*0.5.
    hits = RadHits{};
    CHECK(yr_ext_radsite_damage(cell, 5, collect_rad_hit, &hits) == 1);
    CHECK(hits.count == 2);
    CHECK(hits.damage[0] == 7 && hits.damage[1] == 2);
    CHECK(hits.warheads[0] == &rad_warhead_key && hits.warheads[1] == &rad_warhead_key);
    // RadHasOwner/RadHasInvoker: each hit carries its own site's house and invoker.
    CHECK(hits.houses[0] == (void *)301 && hits.invokers[0] == (void *)302);
    CHECK(hits.houses[1] == (void *)303 && hits.invokers[1] == (void *)304);
    // Another frame is not due: typed radiation here, nothing applies, but the
    // engine's own damage is still replaced (1).
    hits = RadHits{};
    CHECK(yr_ext_radsite_damage(cell, 1, collect_rad_hit, &hits) == 1);
    CHECK(hits.count == 0);

    // Deactivate subtracts from the site's entry; Decrease assigns.
    yr_ext_radsite_update(site, cell, 1, 5);
    hits = RadHits{};
    CHECK(yr_ext_radsite_damage(cell, 5, collect_rad_hit, &hits) == 1);
    CHECK(hits.count == 2 && hits.damage[0] == 5 && hits.damage[1] == 2);
    // Decrease assigns amount / LevelSteps * stepCount, stepCount from the
    // site's RadTimeLeft and the type's LevelDelay (7): (int)(4 / 2 * 2) = 4.
    yr_ext_radsite_decrease(site, cell, 4.0, 2, 14, 5);
    hits = RadHits{};
    CHECK(yr_ext_radsite_damage(cell, 5, collect_rad_hit, &hits) == 1);
    CHECK(hits.count == 2 && hits.damage[0] == 2 && hits.damage[1] == 2);   // 5 and 4, x0.5

    // Forgetting a site erases every cell entry it made, and then the cell's
    // last entry: the engine's own damage path is back (0).
    yr_ext_radsite_forget(site);
    hits = RadHits{};
    CHECK(yr_ext_radsite_damage(cell, 5, collect_rad_hit, &hits) == 1);
    CHECK(hits.count == 1);
    yr_ext_radsite_forget(site2);
    CHECK(yr_ext_radsite_damage(cell, 5, collect_rad_hit, &hits) == 0);

    // A weapon without RadType gives the site no type: no-op again.
    void *site3 = (void *)103;
    yr_ext_radsite_set_type(site3, &plain_key, NULL, NULL);
    CHECK(yr_ext_radsite_level_delay(site3, 5) == 5);
    // The default "Radiation" type reads the engine's own [Radiation] values,
    // which are the defaults passed in (level delay 4 here).
    yr_ext_radsite_set_type(site3, &rad_weapon2_key, NULL, NULL);
    CHECK(yr_ext_radsite_level_delay(site3, 5) == 4);
    yr_ext_radsite_forget(site3);
}

// The attacker's firepower multiplier applies before the target's shield and armor.
void firepower_then_target()
{
    void *shooter = (void *)6;
    void *victim = (void *)7;
    yr_ext_techno_init(shooter, &htnk_key, "HTNK");   // Power attached: firepower x2
    yr_ext_techno_init(victim, &mtnk_key, "MTNK");    // Haste attached: armor x0.5
    // 100 -> firepower x2 = 200 -> the target's armor x0.5 = 100.
    CHECK(yr_ext_techno_damage(victim, shooter, 100) == 100);
    // The same hit without the shooter: the target's armor only.
    CHECK(yr_ext_techno_damage(victim, nullptr, 100) == 50);
}

}  // namespace

int main(int argc, char **argv)
{
    // With "off" the extension layer is left at its default (disabled) and must
    // be inert: the CI runs this binary both ways.
    bool off = argc > 1 && std::string(argv[1]) == "off";
    if (off) {
        yr_ext_load_rules(test_read, test_entries, test_armor_name, 11, nullptr);
        CHECK(yr_ext_armor_index("alpha") == -1);
        CHECK(yr_ext_warhead_versus((void *)1, 11) == 1.0);
        CHECK(yr_ext_techno_damage((void *)1, nullptr, 100) == 100);
        CHECK(yr_ext_techno_damage_ex((void *)1, nullptr, &crit_wh_key, 100, 0) == 100);
        CHECK(yr_ext_warhead_has_crit(&crit_wh_key) == 0);
        CHECK(yr_ext_techno_rof((void *)1, 60) == 60);
        CHECK(yr_ext_techno_weapons_disabled((void *)1) == 0);
        CHECK(yr_ext_warhead_affects_house(&house_wh_key, 1, 1) == 1);
        CHECK(yr_ext_warhead_nonprovocative(&house_wh_key) == 0);
        CHECK(yr_ext_warhead_transact_money(&house_wh_key) == 0);
        CHECK(yr_ext_type_initial_strength(&init_hp_type_key) == 0);
        // The trajectory bridge is inert too: no type data, no state.
        double vx = 7, vy = 8, vz = 9;
        yr_ext_bullet_unlimbo((void *)1, &bullet_key, 0, 0, 0, 100, 0, 0, 0, &vx, &vy, &vz);
        CHECK(vx == 7 && vy == 8 && vz == 9);
        // The radiation bridge: no defaults, no type, no state.
        int red = 1, green = 2, blue = 3;
        double light = 1.0, tint = 1.0;
        yr_ext_radsite_set_type((void *)1, &rad_weapon_key, NULL, NULL);
        CHECK(yr_ext_radsite_level_delay((void *)1, 5) == 5);
        yr_ext_radsite_activate_color((void *)1, &red, &green, &blue, &light, &tint);
        CHECK(red == 1 && green == 2 && blue == 3 && light == 1.0 && tint == 1.0);
        RadHits off_hits;
        CHECK(yr_ext_radsite_damage((void *)1, 0, collect_rad_hit, &off_hits) == 0);
        CHECK(off_hits.count == 0);

        // Explicit activation (PLANTOMODS M0.2): the host's configuration wins over
        // the legacy variable, and reset forgets it.
        put("ArmorTypes", "alpha", "wood");
        ra2port::ext_configure(false, false);
        CHECK(ra2port::ext_configured());
        {
            int minimum = -1, maximum = -1;
            yr_ext_weapon_rof_random_delay(&rad_weapon_key, &minimum, &maximum);
            CHECK(minimum == 0 && maximum == 2); // disabled layer preserves the engine draw
        }
        yr_ext_load_rules(test_read, test_entries, test_armor_name, 11, nullptr);
        CHECK(yr_ext_armor_index("alpha") == -1);
        ra2port::ext_configure(true, false);
        yr_ext_load_rules(test_read, test_entries, test_armor_name, 11, nullptr);
        CHECK(yr_ext_armor_index("alpha") >= 0);
        // Reset returns to the legacy variable (unset here): off again. A type only
        // the reset-time load offers is not registered.
        ra2port::ext_reset();
        CHECK(!ra2port::ext_configured());
        put("ArmorTypes", "beta", "wood");
        yr_ext_load_rules(test_read, test_entries, test_armor_name, 11, nullptr);
        CHECK(yr_ext_armor_index("beta") == -1);
        if (failures) {
            std::fprintf(stderr, "yr ext host (off): %d check(s) failed\n", failures);
            return 1;
        }
        std::printf("yr ext host (off): inert as expected\n");
        return 0;
    }
    // The extension layer is off by default: the test turns it on as a mod would.
#ifdef _WIN32
    _putenv_s("RA2_NATIVE_EXTENSIONS", "on");
#else
    setenv("RA2_NATIVE_EXTENSIONS", "on", 1);
#endif
    put("ArmorTypes", "alpha", "wood");
    put("AttachEffectTypes", "0", "Haste");
    put("AttachEffectTypes", "1", "Power");
    put("Haste", "Duration", "3");
    put("Haste", "ArmorMultiplier", "0.5");
    put("Power", "FirepowerMultiplier", "2");
    put("MTNK", "AttachEffect.AttachTypes", "Haste");
    put("MTNK", "HarvesterDumpRate", "7.5");
    put("MTNK", "HarvesterLoadRate", "3.5");
    put("120MM", "Gravity", "4.0");
    put("120MM", "AAOnly", "yes");
    put("120MM", "ClusterScatter.Min", "120");
    put("120MM", "ClusterScatter.Max", "320");
    put("120MM", "MissileSafetyAltitude", "150");
    put("ShieldTypes", "0", "Test");
    put("Test", "Strength", "100");
    put("Test", "Respawn", "2");
    put("HTNK", "ShieldType", "Test");
    put("HTNK", "AttachEffect.AttachTypes", "Power");
    put("Power", "FirepowerMultiplier", "2");
    put("ShieldTypes", "1", "Weak");
    put("Weak", "Strength", "40");
    put("APOC", "ShieldType", "Weak");
    put("APOC", "AttachEffect.AttachTypes", "Haste");
    put("AttachEffectTypes", "2", "ConvBuff");
    put("ConvBuff", "Duration", "100");
    put("ConvBuff", "FirepowerMultiplier", "3");
    put("CONV", "AttachEffect.AttachTypes", "ConvBuff");
    put("VersusWH", "Versus.alpha", "25%");
    put("AttachEffectTypes", "3", "Fast");
    put("Fast", "Duration", "100");
    put("Fast", "SpeedMultiplier", "2");
    put("SPD", "AttachEffect.AttachTypes", "Fast");
    put("CRITIMM", "ImmuneToCrit", "yes");
    // A bullet type with a straight trajectory (the first cut).
    put("120MM", "Trajectory", "Straight");
    put("120MM", "Trajectory.Speed", "50");
    put("120MM", "Trajectory.Straight.DetonationDistance", "10");
    // Radiation: the default type, and a custom one with its own fields.
    put("RadiationTypes", "0", "Radiation");
    put("RadiationTypes", "1", "Hot");
    // Per-type application delays, not the one global delay (Phobos's switch).
    put("Radiation", "UseGlobalRadApplicationDelay", "no");
    put("Hot", "RadLevelMax", "20");
    put("Hot", "RadLevelFactor", "0.5");
    put("Hot", "RadLevelDelay", "7");
    put("Hot", "RadLightDelay", "9");
    put("Hot", "RadApplicationDelay", "5");
    put("Hot", "RadColor", "255,128,0");
    put("Hot", "RadSiteWarhead", "RadWH");
    put("Hot", "RadDurationMultiple", "50");
    put("Hot", "RadHasOwner", "yes");
    put("Hot", "RadHasInvoker", "yes");
    put("RADW", "RadType", "Hot");
    put("RADW", "ChargeTurret.Delays", "10,20");
    put("CombatDamage", "ROF.RandomDelay", "4,6");
    put("RADW", "ROF.RandomDelay", "8,10");
    put("RADW", "DiskLaser.Radius", "144");
    put("RADW", "Bolt.Duration", "5");
    put("RADW2", "RadType", "Radiation");

    // ROFMultiplier, DisableWeapons, advanced Shield, and Warhead combat extensions.
    put("AttachEffectTypes", "4", "RapidFire");
    put("RapidFire", "Duration", "5");
    put("RapidFire", "ROFMultiplier", "0.5");
    put("RapidFire", "Group", "7");
    put("ROFU", "AttachEffect.AttachTypes", "RapidFire");

    put("AttachEffectTypes", "5", "Disarm");
    put("Disarm", "Duration", "4");
    put("Disarm", "DisableWeapons", "yes");
    put("Disarm", "Animation", "RING1");
    put("DISU", "AttachEffect.AttachTypes", "Disarm");

    put("AttachEffectTypes", "6", "Flee");
    put("Flee", "DiscardOn", "Move");
    put("DISC", "AttachEffect.AttachTypes", "Flee");

    put("BPLN", "CurleyShuffle", "yes");

    put("ShieldTypes", "2", "Aegis");
    put("Aegis", "Strength", "50");
    put("Aegis", "AbsorbPercent", "80%");
    put("Aegis", "PassPercent", "20%");
    put("Aegis", "AbsorbOverDamage", "yes");
    put("Aegis", "ImmuneToCrit", "yes");
    put("Aegis", "SelfHealing", "5");
    put("Aegis", "SelfHealing.Rate", "2");
    put("Aegis", "HitAnim", "RING1");
    put("Aegis", "BreakAnim", "RING2");
    put("Aegis", "Pips", "20,21,22");
    put("Aegis", "Pips.Building", "30,31,32");
    put("Aegis", "Pips.Building.Empty", "33");
    put("Aegis", "BracketDelta", "4");
    put("AEGS", "ShieldType", "Aegis");

    put("CritWH", "Crit.Chance", "25%");
    put("CritWH", "Crit.ExtraDamage", "40");
    put("PenWH", "Shield.Penetrate", "yes");
    put("BrkWH", "Shield.Break", "yes");
    put("AttachWH", "AttachEffect.AttachTypes", "Disarm");
    put("AttachWH", "AttachEffect.Duration", "3");
    put("RemoveWH", "AttachEffect.RemoveTypes", "Disarm");
    put("RemoveWH", "AttachEffect.RemoveGroups", "7");

    put("HouseWH", "AffectsEnemies", "no");
    put("HouseWH", "AffectsOwner", "no");
    put("HouseWH", "Nonprovocative", "yes");
    put("HouseWH", "TransactMoney", "250");
    put("HouseWH", "Crit.Chance", "100%");
    put("HouseWH", "Crit.ExtraDamage", "50");
    put("HouseWH", "Crit.Affects", "infantry,units");
    put("InitStrengthParent", "InitialStrength", "180");
    put("INITHP", "$Inherits", "InitStrengthParent");

    put("PARA", "Trajectory", "Parabola");
    put("PARA", "Trajectory.Speed", "50");
    put("PARA", "Trajectory.Parabola.OpenFireMode", "Speed");
    put("PARA", "Trajectory.Parabola.DetonationAngle", "0");
    put("PARA", "Trajectory.Parabola.DetonationDistance", "20");

    put("BOMB", "Trajectory", "Bombard");
    put("BOMB", "Trajectory.Speed", "100");
    put("BOMB", "Trajectory.Bombard.Height", "200");
    put("BOMB", "Trajectory.Bombard.FallPercent", "0.5");
    put("BOMB", "Trajectory.Bombard.FallSpeed", "100");
    put("BOMB", "Trajectory.Bombard.DetonationDistance", "30");
    put("FIREONCE", "FireOnce.ResetSequence", "no");

    // The engine's [Radiation] values: level max 10, delays 4, application 3,
    // factor 1, red. The overlay file is not in play in this test.
    yr_ext_rad_defaults(10, 4, 4, 3, 100, 1.0, 1.0, 1.0, 255, 0, 0, 1, "RadWH");

    // The rules load pass, then each techno type the units enumerate.
    yr_ext_load_rules(test_read, test_entries, test_armor_name, 11, nullptr);
    test_general_bool_bridge();
    yr_ext_cache_type(&mtnk_key, "MTNK");
    yr_ext_cache_type(&htnk_key, "HTNK");
    yr_ext_cache_type(&apoc_key, "APOC");
    yr_ext_cache_type(&plain_key, "GAPOWR");
    yr_ext_cache_type(&conv_key, "CONV");
    yr_ext_cache_type(&spd_key, "SPD");
    yr_ext_cache_type(&crit_key, "CRITIMM");
    yr_ext_cache_bullet_type(&bullet_key, "120MM");
    yr_ext_cache_weapon_type(&rad_weapon_key, "RADW");
    yr_ext_cache_weapon_type(&rad_weapon2_key, "RADW2");
    yr_ext_cache_weapon_type(&fire_once_weapon_key, "FIREONCE");
    {
        int minimum = 0, maximum = 0;
        yr_ext_weapon_rof_random_delay(&rad_weapon_key, &minimum, &maximum);
        CHECK(minimum == 8 && maximum == 10); // weapon override
        yr_ext_weapon_rof_random_delay(&rad_weapon2_key, &minimum, &maximum);
        CHECK(minimum == 4 && maximum == 6); // CombatDamage fallback
        yr_ext_weapon_rof_random_delay(nullptr, &minimum, &maximum);
        CHECK(minimum == 4 && maximum == 6);
    }
    CHECK(yr_ext_weapon_disk_laser_radius(&rad_weapon_key, 240.0) == 144.0);
    CHECK(yr_ext_weapon_disk_laser_radius(&rad_weapon2_key, 240.0) == 240.0);
    yr_ext_ebolt_create((void *)0x1234, &rad_weapon_key);
    CHECK(yr_ext_ebolt_lifetime((void *)0x1234, 99) == 16);
    yr_ext_ebolt_destroy((void *)0x1234);
    CHECK(yr_ext_ebolt_lifetime((void *)0x1234, 99) == 99);
    yr_ext_cache_warhead(&rad_warhead_key, "RadWH");
    yr_ext_cache_type(&rof_type_key, "ROFU");
    yr_ext_cache_type(&disarm_type_key, "DISU");
    yr_ext_cache_type(&adv_shield_type_key, "AEGS");
    yr_ext_cache_warhead(&crit_wh_key, "CritWH");
    yr_ext_cache_warhead(&pen_wh_key, "PenWH");
    yr_ext_cache_warhead(&brk_wh_key, "BrkWH");
    yr_ext_cache_warhead(&ae_wh_key, "AttachWH");
    yr_ext_cache_warhead(&rm_wh_key, "RemoveWH");
    yr_ext_cache_warhead(&house_wh_key, "HouseWH");
    yr_ext_cache_type(&init_hp_type_key, "INITHP");
    yr_ext_cache_type(&discard_type_key, "DISC");
    yr_ext_cache_type(&curley_type_key, "BPLN");
    yr_ext_cache_bullet_type(&parabola_bullet_key, "PARA");
    yr_ext_cache_bullet_type(&bombard_bullet_key, "BOMB");

    one_attach_effect();
    one_shield();
    save_and_load();
    speed_multiplier();
    shield_then_armor();
    firepower_then_target();
    type_conversion();
    warhead_versus();
    bullet_trajectory();
    radiation();

    // A Phobos extended trigger event stays tripped; the engine answers the rest.
    CHECK(yr_ext_event_persistable(600) == 1);   // the shield-broken event
    CHECK(yr_ext_event_persistable(10) == -1);    // an engine event: no answer

    // ChargeTurret.Delays: the burst shot's charge time, the last entry repeating.
    CHECK(yr_ext_weapon_charge_turret(&rad_weapon_key, 0, 99) == 10);
    CHECK(yr_ext_weapon_charge_turret(&rad_weapon_key, 1, 99) == 20);
    CHECK(yr_ext_weapon_charge_turret(&rad_weapon_key, 5, 99) == 20);
    CHECK(yr_ext_weapon_charge_turret(&mtnk_key, 0, 99) == 99);   // no delays: the engine's

    // FireOnce.ResetSequence is a one-shot infantry side-table flag. It is
    // consumed once and cleared with the techno to avoid pointer reuse leaks.
    {
        void *infantry = (void *)0x620;
        CHECK(yr_ext_weapon_fire_once_reset_sequence(&rad_weapon_key) == 1);
        CHECK(yr_ext_weapon_fire_once_reset_sequence(&fire_once_weapon_key) == 0);
        CHECK(yr_ext_infantry_mark_fire_once(infantry, &rad_weapon_key) == 0);
        CHECK(yr_ext_infantry_mark_fire_once(infantry, &fire_once_weapon_key) == 1);
        CHECK(yr_ext_infantry_consume_fire_once_skip(infantry) == 1);
        CHECK(yr_ext_infantry_consume_fire_once_skip(infantry) == 0);
        CHECK(yr_ext_infantry_mark_fire_once(infantry, &fire_once_weapon_key) == 1);
        yr_ext_techno_destroy(infantry);
        CHECK(yr_ext_infantry_consume_fire_once_skip(infantry) == 0);
    }

    // ROFMultiplier and DisableWeapons on AttachEffect.
    {
        void *u = (void *)80;
        yr_ext_techno_init(u, &rof_type_key, "ROFU");
        CHECK(yr_ext_techno_rof(u, 60) == 30);
        CHECK(yr_ext_techno_weapons_disabled(u) == 0);
        yr_ext_techno_destroy(u);

        void *d = (void *)81;
        yr_ext_techno_init(d, &disarm_type_key, "DISU");
        CHECK(yr_ext_techno_weapons_disabled(d) == 1);
        for (int f = 0; f < 4; ++f) {
            yr_ext_techno_ai(d, &disarm_type_key, "DISU");
            if (f == 0) {
                // The Animation= of the attached effect is queued once for the glue.
                int remove = 0;
                char anim_name[64];
                void *anim = NULL;
                CHECK(yr_ext_pending_anim_count() == 1);
                CHECK(yr_ext_pending_anim_take(&remove, anim_name, sizeof(anim_name), &anim) == d);
                CHECK(remove == 0 && std::string(anim_name) == "RING1" && anim == NULL);
                yr_ext_pending_anim_created(d, "RING1", (void *)0x1234);
            }
        }
        CHECK(yr_ext_techno_weapons_disabled(d) == 0);
        // The effect expired: the anim it made is queued for deletion.
        {
            int remove = 0;
            char anim_name[64];
            void *anim = NULL;
            CHECK(yr_ext_pending_anim_count() == 1);
            CHECK(yr_ext_pending_anim_take(&remove, anim_name, sizeof(anim_name), &anim) == d);
            CHECK(remove == 1 && anim == (void *)0x1234);
        }
        yr_ext_techno_destroy(d);
    }

    // DiscardOn=Move: the engine snapshot comes from the glue; the host drops the
    // matching effect, and keeps it when the condition does not match.
    {
        void *walker = (void *)86;
        yr_ext_techno_init(walker, &discard_type_key, "DISC");
        CHECK(yr_ext_techno_has_effects(walker));
        CHECK(yr_ext_techno_discard(walker, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.0, "", "", 1, 0, "", 0, 0) == 0);
        CHECK(yr_ext_techno_discard(walker, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1.0, "", "", 1, 0, "", 0, 0) == 1);
        CHECK(!yr_ext_techno_has_effects(walker));
        yr_ext_techno_destroy(walker);
    }

    // Warhead Crit, Shield.Penetrate, Shield.Break, Shield advanced options, and Warhead AttachEffect.
    {
        CHECK(yr_ext_warhead_has_crit(&crit_wh_key) == 1);
        CHECK(yr_ext_warhead_has_crit(&pen_wh_key) == 0);

        void *victim = (void *)82;
        yr_ext_techno_init(victim, &plain_key, "GAPOWR");
        // Crit triggers when roll < 2500 (25%), does not when roll >= 2500.
        CHECK(yr_ext_techno_damage_ex(victim, nullptr, &crit_wh_key, 100, 2499) == 140);
        CHECK(yr_ext_techno_damage_ex(victim, nullptr, &crit_wh_key, 100, 2500) == 100);

        // Warhead attaches Disarm for 3 frames, then RemoveWH removes it.
        CHECK(yr_ext_techno_weapons_disabled(victim) == 0);
        CHECK(yr_ext_techno_damage_ex(victim, nullptr, &ae_wh_key, 10, 10000) == 10);
        CHECK(yr_ext_techno_weapons_disabled(victim) == 1);
        CHECK(yr_ext_techno_damage_ex(victim, nullptr, &rm_wh_key, 10, 10000) == 10);
        CHECK(yr_ext_techno_weapons_disabled(victim) == 0);
        yr_ext_techno_destroy(victim);

        // RemoveGroups clears RapidFire (group 7).
        void *rofu = (void *)83;
        yr_ext_techno_init(rofu, &rof_type_key, "ROFU");
        CHECK(yr_ext_techno_rof(rofu, 60) == 30);
        CHECK(yr_ext_techno_damage_ex(rofu, nullptr, &rm_wh_key, 10, 10000) == 10);
        CHECK(yr_ext_techno_rof(rofu, 60) == 60);
        yr_ext_techno_destroy(rofu);

        // Aegis shield: AbsorbPercent=80%, PassPercent=20%, AbsorbOverDamage=yes, ImmuneToCrit=yes, SelfHealing=5/2f.
        void *aegis = (void *)84;
        yr_ext_techno_init(aegis, &adv_shield_type_key, "AEGS");
        // ImmuneToCrit blocks CritWH extra damage: 20 damage -> 16 absorbed (34 left), 4 pass-through.
        CHECK(yr_ext_techno_damage_ex(aegis, nullptr, &crit_wh_key, 20, 0) == 4);
        {
            // The shield absorbed part of the hit: its HitAnim is queued once.
            int remove = 0;
            char anim_name[64];
            void *anim = NULL;
            CHECK(yr_ext_pending_anim_count() == 1);
            CHECK(yr_ext_pending_anim_take(&remove, anim_name, sizeof(anim_name), &anim) == aegis);
            CHECK(remove == 2 && std::string(anim_name) == "RING1" && anim == NULL);
        }
        {
            // The shield bar: 34/50 is above ConditionYellow (0.5), so the first
            // frame; the building bar has its own frames and empty frame.
            int filled = 0, frame = 0, empty = 0, delta = 0;
            CHECK(yr_ext_shield_pips(aegis, 0, 17, 0.5, 0.25, &filled, &frame, &empty, &delta) == 1);
            CHECK(frame == 20 && filled == 12 && delta == 4);
            CHECK(yr_ext_shield_pips(aegis, 1, 10, 0.5, 0.25, &filled, &frame, &empty, &delta) == 1);
            CHECK(frame == 30 && empty == 33);
            // A techno with no shield has no bar.
            CHECK(yr_ext_shield_pips(victim, 0, 17, 0.5, 0.25, &filled, &frame, &empty, &delta) == 0);
        }
        // SelfHealing=5 every 2 frames: 1 frame -> no heal, 2nd frame -> +5 (39 left).
        yr_ext_techno_ai(aegis, &adv_shield_type_key, "AEGS");
        yr_ext_techno_ai(aegis, &adv_shield_type_key, "AEGS");
        // Shield.Penetrate bypasses the shield completely (all 25 through, shield untouched).
        CHECK(yr_ext_techno_damage_ex(aegis, nullptr, &pen_wh_key, 25, 10000) == 25);
        // AbsorbOverDamage=yes: 100 damage -> 80 to shield (breaks 39 hp shield, 0 spill), 20 pass-through.
        CHECK(yr_ext_techno_damage_ex(aegis, nullptr, nullptr, 100, 10000) == 20);
        {
            // The absorb emptied the shield: its BreakAnim is queued.
            int remove = 0;
            char anim_name[64];
            void *anim = NULL;
            CHECK(yr_ext_pending_anim_count() == 1);
            CHECK(yr_ext_pending_anim_take(&remove, anim_name, sizeof(anim_name), &anim) == aegis);
            CHECK(remove == 2 && std::string(anim_name) == "RING2" && anim == NULL);
        }
        {
            // The shield is broken: the lowest frame and no filled pips.
            int filled = 0, frame = 0, empty = 0, delta = 0;
            CHECK(yr_ext_shield_pips(aegis, 0, 17, 0.5, 0.25, &filled, &frame, &empty, &delta) == 1);
            CHECK(frame == 22 && filled == 0);
        }
        yr_ext_techno_destroy(aegis);

        // Shield.Break shatters an active shield and lets full damage through.
        void *brk = (void *)85;
        yr_ext_techno_init(brk, &htnk_key, "HTNK");
        CHECK(yr_ext_techno_damage_ex(brk, nullptr, &brk_wh_key, 30, 10000) == 30);
        // Shield is now broken, so next hit goes straight through too.
        CHECK(yr_ext_techno_damage_ex(brk, nullptr, nullptr, 15, 10000) == 15);
        yr_ext_techno_destroy(brk);

        // Warhead AffectsEnemies/AffectsOwner, Nonprovocative, TransactMoney, Crit.Affects, InitialStrength.
        CHECK(yr_ext_warhead_affects_house(&house_wh_key, 1, 1) == 0);   // owner blocked
        CHECK(yr_ext_warhead_affects_house(&house_wh_key, 0, 1) == 1);   // ally allowed
        CHECK(yr_ext_warhead_affects_house(&house_wh_key, 0, 0) == 0);   // enemy blocked
        CHECK(yr_ext_warhead_nonprovocative(&house_wh_key) == 1);
        CHECK(yr_ext_warhead_transact_money(&house_wh_key) == 250);
        CHECK(yr_ext_warhead_crit_affects(&house_wh_key, 0) == 1);       // infantry
        CHECK(yr_ext_warhead_crit_affects(&house_wh_key, 1) == 1);       // units
        CHECK(yr_ext_warhead_crit_affects(&house_wh_key, 2) == 0);       // buildings excluded
        CHECK(yr_ext_warhead_crit_affects(&house_wh_key, 3) == 0);       // aircraft excluded
        CHECK(yr_ext_type_initial_strength(&init_hp_type_key) == 180);
    }

    // AnimType XDrawOffset / Crater.DestroyTiberium cache: a named value is
    // kept, an empty one clears it, and the [General] default fills a gap.
    {
        int anim_key = 1;
        yr_ext_cache_anim_type(&anim_key, "12", "", "", "", "", "");
        CHECK(yr_ext_anim_x_offset(&anim_key, 0) == 12);
        yr_ext_cache_anim_type(&anim_key, "-3", "", "", "", "", "");
        CHECK(yr_ext_anim_x_offset(&anim_key, 0) == -3);
        yr_ext_cache_anim_type(&anim_key, "", "", "", "", "", "");
        CHECK(yr_ext_anim_x_offset(&anim_key, 0) == 0);   // back to the engine's
        CHECK(yr_ext_anim_crater_destroy_tiberium(&anim_key, 1) == 1);   // no value: the default
        put("General", "AnimCraterDestroyTiberium", "false");
        CHECK(yr_ext_anim_crater_destroy_tiberium(&anim_key, 1) == 0);   // the rules default
        yr_ext_cache_anim_type(&anim_key, "", "true", "", "", "", "");
        CHECK(yr_ext_anim_crater_destroy_tiberium(&anim_key, 0) == 1);   // the type wins
        yr_ext_cache_anim_type(&anim_key, "", "false", "", "", "", "");
        CHECK(yr_ext_anim_crater_destroy_tiberium(&anim_key, 1) == 0);
        yr_ext_cache_anim_type(&anim_key, "", "", "", "", "", "");
        CHECK(yr_ext_anim_crater_destroy_tiberium(&anim_key, 1) == 0);   // the rules default again
        sections["General"].erase("AnimCraterDestroyTiberium");
        CHECK(yr_ext_anim_detached_report(&anim_key) == -1);            // no value
        yr_ext_cache_anim_type(&anim_key, "", "", "42", "", "", "");
        CHECK(yr_ext_anim_detached_report(&anim_key) == 42);            // the type's voice
        yr_ext_cache_anim_type(&anim_key, "", "", "", "96", "", "");
        CHECK(yr_ext_anim_tiled_interval(&anim_key, 30) == 96);         // a positive override
        CHECK(yr_ext_anim_tiled_align_to_center(&anim_key, 15) == 15);  // absent: the engine's
        yr_ext_cache_anim_type(&anim_key, "", "", "", "0", "true", "");
        CHECK(yr_ext_anim_tiled_interval(&anim_key, 30) == 30);         // 0 means the engine's
        CHECK(yr_ext_anim_tiled_align_to_center(&anim_key, 15) == 0);   // centered
        CHECK(yr_ext_anim_theater_palette(&anim_key, 1) == 1);          // absent: theater
        yr_ext_cache_anim_type(&anim_key, "", "", "", "", "", "false");
        CHECK(yr_ext_anim_theater_palette(&anim_key, 1) == 0);          // the type keeps its own
        yr_ext_cache_anim_type(&anim_key, "", "", "", "", "", "");
        CHECK(yr_ext_anim_detached_report(&anim_key) == -1);            // cleared
        CHECK(yr_ext_anim_tiled_align_to_center(&anim_key, 15) == 15);
        CHECK(yr_ext_anim_theater_palette(&anim_key, 1) == 1);
        yr_ext_ini_store(&anim_key, "HideIfNoOre.Threshold", "-5");
        CHECK(yr_ext_anim_hide_if_no_ore(&anim_key) == 5);              // the absolute threshold
        yr_ext_ini_store(&anim_key, "HideIfNoOre.Threshold", "0");
        CHECK(yr_ext_anim_hide_if_no_ore(&anim_key) == 0);
        CHECK(yr_ext_anim_extra_shadow(&anim_key) == 1);                // default on
        yr_ext_ini_store(&anim_key, "ExtraShadow", "no");
        CHECK(yr_ext_anim_extra_shadow(&anim_key) == 0);
        yr_ext_ini_store(&anim_key, "ExtraShadow", "");
        CHECK(yr_ext_anim_extra_shadow(&anim_key) == 1);
    }

    // [General] FixRepairStepCost gates the repair cost's floating-point fix.
    CHECK(yr_ext_repair_step_cost(1000, 105, 10, 10) == 1000);   // the engine's
    put("General", "FixRepairStepCost", "true");
    CHECK(yr_ext_fix_repair_step_cost() == 1);
    CHECK(yr_ext_repair_step_cost(1000, 105, 10, 10) == 952);     // fixed
    sections["General"].erase("FixRepairStepCost");
    CHECK(yr_ext_fix_repair_step_cost() == 0);

    // TechnoType DrainMoney* through the generic INI table.
    yr_ext_ini_store(&mtnk_key, "DrainMoneyAmount", "40");
    yr_ext_ini_store(&mtnk_key, "DrainMoneyFrameDelay", "0");
    CHECK(yr_ext_techno_drain_money_amount(&mtnk_key, 100) == 40);
    CHECK(yr_ext_techno_drain_money_frame_delay(&mtnk_key, 7) == 7);   // 0 keeps the fallback
    yr_ext_ini_store(&mtnk_key, "DrainMoneyFrameDelay", "3");
    CHECK(yr_ext_techno_drain_money_frame_delay(&mtnk_key, 7) == 3);
    yr_ext_ini_store(&mtnk_key, "DrainMoneyAmount", "");
    yr_ext_ini_store(&mtnk_key, "DrainMoneyFrameDelay", "");
    CHECK(yr_ext_techno_drain_money_amount(&mtnk_key, 100) == 100);

    // UnitType DefaultMirageDisguises through the generic INI table.
    {
        int mirage_key = 5;
        char name[16];
        CHECK(yr_ext_default_mirage_disguise_count(&mirage_key) == 0);
        CHECK(!yr_ext_default_mirage_disguise(&mirage_key, 0, name, sizeof name));
        yr_ext_ini_store(&mirage_key, "DefaultMirageDisguises", "TREE01, TREE02,TREE03");
        CHECK(yr_ext_default_mirage_disguise_count(&mirage_key) == 3);
        CHECK(yr_ext_default_mirage_disguise(&mirage_key, 1, name, sizeof name) &&
              std::string(name) == "TREE02");
        CHECK(yr_ext_default_mirage_disguise(&mirage_key, 4, name, sizeof name) &&
              std::string(name) == "TREE02");   // wraps
        CHECK(yr_ext_default_mirage_disguise(&mirage_key, -1, name, sizeof name) &&
              std::string(name) == "TREE03");
        yr_ext_ini_store(&mirage_key, "DefaultMirageDisguises", "");
    }

    // BuildingType Occupied/Bunker ROF multipliers through the generic INI table.
    {
        int building_key = 6;
        CHECK(yr_ext_techno_occupy_rof_multiplier(&building_key, 1.0) == 1.0);
        yr_ext_ini_store(&building_key, "BuildingOccupyROFMult", "0.75");
        yr_ext_ini_store(&building_key, "BuildingBunkerROFMult", "2.0");
        CHECK(yr_ext_techno_occupy_rof_multiplier(&building_key, 1.0) == 0.75);
        CHECK(yr_ext_techno_bunker_rof_multiplier(&building_key, 1.0) == 2.0);
        CHECK(yr_ext_techno_occupy_rof_multiplier(&plain_key, 1.0) == 1.0);
        yr_ext_ini_store(&building_key, "BuildingOccupyROFMult", "");
        yr_ext_ini_store(&building_key, "BuildingBunkerROFMult", "");
    }

    // BuildingType ConsideredVehicle: absent is -1, else the override.
    {
        int bt_key = 7;
        CHECK(yr_ext_building_considered_vehicle(&bt_key) == -1);
        yr_ext_ini_store(&bt_key, "ConsideredVehicle", "yes");
        CHECK(yr_ext_building_considered_vehicle(&bt_key) == 1);
        yr_ext_ini_store(&bt_key, "ConsideredVehicle", "no");
        CHECK(yr_ext_building_considered_vehicle(&bt_key) == 0);
        yr_ext_ini_store(&bt_key, "ConsideredVehicle", "");
    }

    // AnimType Layer.UseObjectLayer: absent is -1, else the choice.
    {
        int layer_key = 8;
        CHECK(yr_ext_anim_use_object_layer(&layer_key) == -1);
        yr_ext_ini_store(&layer_key, "Layer.UseObjectLayer", "yes");
        CHECK(yr_ext_anim_use_object_layer(&layer_key) == 1);
        yr_ext_ini_store(&layer_key, "Layer.UseObjectLayer", "no");
        CHECK(yr_ext_anim_use_object_layer(&layer_key) == 0);
        yr_ext_ini_store(&layer_key, "Layer.UseObjectLayer", "");
    }

    // TerrainType IsPassable: the type wins, else the [General] default for
    // tiberium trees or ordinary terrain.
    {
        int terrain_key = 9;
        CHECK(yr_ext_terrain_passable(&terrain_key, 0) == 0);
        put("General", "Terrain.IsPassable", "yes");
        CHECK(yr_ext_terrain_passable(&terrain_key, 0) == 1);
        CHECK(yr_ext_terrain_passable(&terrain_key, 1) == 0);   // tiberium trees: own default
        yr_ext_ini_store(&terrain_key, "IsPassable", "no");
        CHECK(yr_ext_terrain_passable(&terrain_key, 0) == 0);   // the type wins
        sections["General"].erase("Terrain.IsPassable");
        yr_ext_ini_store(&terrain_key, "IsPassable", "");
    }

    // TechnoType UseDisguiseMovementSpeed: the type wins, else [General].
    {
        int speed_key = 10;
        CHECK(yr_ext_techno_use_disguise_speed(&speed_key) == 0);
        put("General", "UseDisguiseMovementSpeed", "yes");
        CHECK(yr_ext_techno_use_disguise_speed(&speed_key) == 1);
        yr_ext_ini_store(&speed_key, "UseDisguiseMovementSpeed", "no");
        CHECK(yr_ext_techno_use_disguise_speed(&speed_key) == 0);
        sections["General"].erase("UseDisguiseMovementSpeed");
        yr_ext_ini_store(&speed_key, "UseDisguiseMovementSpeed", "");
    }

    // FactoryPlant.MaxCount caps how many plants of one type count.
    {
        int plant_key = 11;
        CHECK(yr_ext_factory_plant_max_count(&plant_key, -1) == -1);
        yr_ext_ini_store(&plant_key, "FactoryPlant.MaxCount", "1");
        CHECK(yr_ext_factory_plant_max_count(&plant_key, -1) == 1);
        yr_ext_cost_multipliers_begin();
        CHECK(yr_ext_factory_plant_counts(7, 1) == 1);    // the first counts
        CHECK(yr_ext_factory_plant_counts(7, 1) == 0);    // the second is over the cap
        CHECK(yr_ext_factory_plant_counts(8, -1) == 1);   // another type
        CHECK(yr_ext_factory_plant_counts(8, -1) == 1);   // uncapped
        yr_ext_cost_multipliers_begin();
        CHECK(yr_ext_factory_plant_counts(7, 1) == 1);    // the counts were cleared
        CHECK(yr_ext_factory_plant_is_restricted(&plant_key) == 0);
        yr_ext_ini_store(&plant_key, "FactoryPlant.AllowTypes", "MTNK, HTNK");
        yr_ext_ini_store(&plant_key, "FactoryPlant.DisallowTypes", "HTNK");
        CHECK(yr_ext_factory_plant_is_restricted(&plant_key) == 1);
        CHECK(yr_ext_factory_plant_applies(&plant_key, "MTNK") == 1);
        CHECK(yr_ext_factory_plant_applies(&plant_key, "htnk") == 0);
        CHECK(yr_ext_factory_plant_applies(&plant_key, "FV") == 0);
        yr_ext_ini_store(&mtnk_key, "FactoryPlant.Multiplier", "0.5");
        CHECK(std::abs(yr_ext_techno_factory_plant_multiplier(&mtnk_key) - 0.5) < 1e-9);
        yr_ext_ini_store(&mtnk_key, "FactoryPlant.Multiplier", "invalid");
        CHECK(std::abs(yr_ext_techno_factory_plant_multiplier(&mtnk_key) - 1.0) < 1e-9);
        yr_ext_ini_store(&plant_key, "FactoryPlant.AllowTypes", "");
        yr_ext_ini_store(&plant_key, "FactoryPlant.DisallowTypes", "");
        yr_ext_ini_store(&plant_key, "FactoryPlant.MaxCount", "");
        yr_ext_ini_store(&mtnk_key, "FactoryPlant.Multiplier", "");
    }

    // BuildingType Units_RepairRate through the generic INI table.
    yr_ext_ini_store(&mtnk_key, "Units_RepairRate", "2.5");
    CHECK(yr_ext_building_units_repair_rate(&mtnk_key, 1.0) == 2.5);
    yr_ext_ini_store(&mtnk_key, "Units_RepairRate", "");
    CHECK(yr_ext_building_units_repair_rate(&mtnk_key, 1.0) == 1.0);

    // [General] AttackMove.IgnoreWeaponCheck.
    CHECK(yr_ext_attack_move_ignore_weapon_check() == 0);
    put("General", "AttackMove.IgnoreWeaponCheck", "yes");
    CHECK(yr_ext_attack_move_ignore_weapon_check() == 1);
    sections["General"].erase("AttackMove.IgnoreWeaponCheck");

    // AircraftType CurleyShuffle: the type's override, else the rules value.
    CHECK(yr_ext_aircraft_curley_shuffle(&curley_type_key, 0) == 1);
    CHECK(yr_ext_unit_harvester_dump_rate(&mtnk_key, 1.0) == 7.5);
    CHECK(yr_ext_unit_harvester_load_rate(&mtnk_key, 1.0) == 3.5);
    CHECK(yr_ext_unit_harvester_load_rate(&plain_key, 2.0) == 2.0);
    CHECK(yr_ext_bullet_gravity(&bullet_key, 6.0, 0) == 4.0);
    CHECK(yr_ext_bullet_gravity(&bullet_key, 6.0, 1) == 2.0);
    CHECK(yr_ext_bullet_gravity(&plain_key, 6.0, 0) == 6.0);
    int scatter_min = -1, scatter_max = -1;
    yr_ext_bullet_cluster_scatter_bounds(&bullet_key, &scatter_min, &scatter_max);
    CHECK(scatter_min == 120 && scatter_max == 320);
    yr_ext_bullet_cluster_scatter_bounds(&plain_key, &scatter_min, &scatter_max);
    CHECK(scatter_min == 256 && scatter_max == 512);
    CHECK(yr_ext_bullet_aa_only(&bullet_key) == 1);
    CHECK(yr_ext_bullet_aa_only(&plain_key) == 0);
    CHECK(yr_ext_bullet_safety_altitude(&bullet_key, 30) == 150);
    CHECK(yr_ext_bullet_safety_altitude(&plain_key, 30) == 30);
    CHECK(yr_ext_unit_harvester_dump_rate(&plain_key, 2.0) == 2.0);
    CHECK(yr_ext_aircraft_curley_shuffle(&plain_key, 1) == 1);

    // Parallel AI queue tracking: one factory per category, cleared on exit.
    {
        void *house = (void *)87, *factory = (void *)88, *other = (void *)89;
        CHECK(yr_ext_house_factory_claim(house, 1, factory) == 1);
        CHECK(yr_ext_house_factory_claim(house, 1, other) == 0);   // already taken
        CHECK(yr_ext_house_factory_claim(house, 2, other) == 1);   // another category
        yr_ext_house_factory_clear(house, 1, other);                // does not match: kept
        CHECK(yr_ext_house_factory_claim(house, 1, other) == 0);
        yr_ext_house_factory_clear(house, 1, factory);
        CHECK(yr_ext_house_factory_claim(house, 1, other) == 1);
        yr_ext_house_factory_clear(house, 1, other);
        yr_ext_house_factory_clear(house, 2, other);
        void *other_house = (void *)90;
        CHECK(yr_ext_house_factory_claim(house, 1, factory) == 1);
        CHECK(yr_ext_house_factory_claim(house, 2, factory) == 1);
        CHECK(yr_ext_house_factory_claim(other_house, 3, factory) == 1);
        yr_ext_house_factory_destroyed(factory);
        CHECK(yr_ext_house_factory_claim(house, 1, other) == 1);
        CHECK(yr_ext_house_factory_claim(house, 2, other) == 1);
        CHECK(yr_ext_house_factory_claim(other_house, 3, other) == 1);
        yr_ext_house_factory_clear(house, 1, other);
        yr_ext_house_factory_clear(house, 2, other);
        yr_ext_house_factory_clear(other_house, 3, other);
    }

    // The generic INI table: stored by key, typed on read, erased on empty.
    {
        int ini_key = 2;
        yr_ext_ini_store(&ini_key, "Alpha", "12");
        yr_ext_ini_store(&ini_key, "Beta", "2.5");
        yr_ext_ini_store(&ini_key, "Gamma", "yes");
        yr_ext_ini_store(&ini_key, "Delta", "text");
        CHECK(yr_ext_ini_int(&ini_key, "Alpha", 0) == 12);
        CHECK(yr_ext_ini_double(&ini_key, "Beta", 0.0) == 2.5);
        CHECK(yr_ext_ini_bool(&ini_key, "Gamma", 0) == 1);
        CHECK(std::string(yr_ext_ini_string(&ini_key, "Delta")) == "text");
        CHECK(yr_ext_ini_int(&ini_key, "Missing", 7) == 7);
        yr_ext_ini_store(&ini_key, "Alpha", "");
        CHECK(yr_ext_ini_int(&ini_key, "Alpha", 0) == 0);
    }

    // Parabola and Bombard trajectories via the bullet C bridge.
    {
        void *pb = (void *)90;
        double vx = 0, vy = 0, vz = 0;
        yr_ext_bullet_unlimbo_ex(pb, &parabola_bullet_key, 0, 0, 0, 500, 0, 0, 0, 6.0, &vx, &vy, &vz);
        CHECK(vx > 49.0 && vx < 51.0);
        CHECK(vz > 30.0);  // launched upward into a ballistic arc
        int tx = 500, ty = 0, tz = 0;
        // While climbing (vz > 0), DetonationAngle=0 does not detonate and gravity is NOT cancelled.
        double vz_before = vz;
        CHECK(yr_ext_bullet_ai(pb, 50, 0, 30, 500, 0, 0, 6.0, &tx, &ty, &tz, &vx, &vy, &vz) == 0);
        CHECK(std::abs(vz - vz_before) < 1e-6);
        // Once falling (vz < 0), DetonationAngle=0 triggers detonation.
        vz = -1.0;
        CHECK(yr_ext_bullet_ai(pb, 250, 0, 100, 500, 0, 0, 6.0, &tx, &ty, &tz, &vx, &vy, &vz) == 1);
        yr_ext_bullet_destroy(pb);

        void *bb = (void *)91;
        vx = vy = vz = 0;
        yr_ext_bullet_unlimbo_ex(bb, &bombard_bullet_key, 0, 0, 0, 400, 0, 0, 0, 6.0, &vx, &vy, &vz);
        CHECK(vx > 0.0 && vz > 0.0);  // climbing toward middle (200, 0, 200)
        // Reach middle -> switches to falling leg toward (400, 0, 0).
        CHECK(yr_ext_bullet_ai(bb, 200, 0, 200, 400, 0, 0, 6.0, &tx, &ty, &tz, &vx, &vy, &vz) == 0);
        CHECK(vx > 0.0 && vz < 0.0);  // now diving toward target
        // Arrive near target -> detonates.
        CHECK(yr_ext_bullet_ai(bb, 390, 0, 10, 400, 0, 0, 6.0, &tx, &ty, &tz, &vx, &vy, &vz) == 1);
        yr_ext_bullet_destroy(bb);
    }

    // A type that attaches nothing, and an unknown type, are no-ops.
    void *plain = (void *)3;
    yr_ext_techno_init(plain, &plain_key, "GAPOWR");
    CHECK(yr_ext_techno_damage(plain, nullptr, 100) == 100);
    yr_ext_techno_init(plain, (void const *)999, "UNKNOWN");
    CHECK(yr_ext_techno_damage(plain, nullptr, 100) == 100);

    type_immune_to_crit();
    test_build_limit_group_bridge();
    // The alternative tree can unlock while a negative tech still blocks production.
    {
        int unit = 718;
        PrerequisiteFixture f;
        yr_ext_ini_store(&unit, "Prerequisite.Lists", "1");
        yr_ext_ini_store(&unit, "Prerequisite.List0", "LAB,POWER");
        yr_ext_ini_store(&unit, "Prerequisite.List1", "FIELDLAB");
        yr_ext_ini_store(&unit, "Prerequisite.Negative", "LOCK");
        f.owned = {"LAB"};
        CHECK(yr_ext_prerequisite_alternatives(&unit, &f, prerequisite_owned) == -1);
        f.owned = {"FIELDLAB", "LOCK"};
        CHECK(yr_ext_prerequisite_alternatives(&unit, &f, prerequisite_owned) == 1);
        CHECK(yr_ext_negative_prerequisites(&unit, &f, prerequisite_owned) == 1);
        f.owned = {"LAB", "POWER"};
        CHECK(yr_ext_prerequisite_alternatives(&unit, &f, prerequisite_owned) == 1);
        CHECK(yr_ext_negative_prerequisites(&unit, &f, prerequisite_owned) == 0);
        for (const char *key : {"Prerequisite.Lists", "Prerequisite.List0", "Prerequisite.List1", "Prerequisite.Negative"})
            yr_ext_ini_store(&unit, key, nullptr);
    }
    test_prerequisite_alternatives_bridge();
    test_negative_prerequisite_bridge();
    test_required_theater_bridge();
    test_stolen_tech_prerequisite_bridge();
    test_factory_owners_bridge();

    // Last: a reset tears the shared state down, so nothing after it may
    // depend on the registries loaded above.
    reset_releases_state();

    // Ares inline AttachEffect.* on TechnoType & Warhead (including ArmorMultiplier inversion).
    {
        auto saved_sections = sections;
        sections.clear();
        put("ARESUNIT", "AttachEffect.Duration", "-1");
        put("ARESUNIT", "AttachEffect.Animation", "BUFFANIM");
        put("ARESUNIT", "AttachEffect.SpeedMultiplier", "1.5");
        put("ARESUNIT", "AttachEffect.FirepowerMultiplier", "2.0");
        put("ARESUNIT", "AttachEffect.ArmorMultiplier", "2.0");   // halves incoming damage in Ares
        put("ARESUNIT", "AttachEffect.ROFMultiplier", "0.5");

        put("ARESWH", "AttachEffect.Duration", "5");
        put("ARESWH", "AttachEffect.Animation", "DEBUFFANIM");
        put("ARESWH", "AttachEffect.ArmorMultiplier", "0.5");     // doubles incoming damage in Ares
        put("ARESWH", "AttachEffect.Cumulative", "yes");

        // Phobos AttachTypes must take precedence and not double-synthesize.
        put("AttachEffectTypes", "0", "PhobosOnly");
        put("PhobosOnly", "Duration", "10");
        put("PhobosOnly", "FirepowerMultiplier", "3.0");
        put("PhobosOnly", "WeaponRange.Multiplier", "1.5");
        put("PhobosOnly", "WeaponRange.ExtraRange", "20");
        put("PHOBOSUNIT", "AttachEffect.AttachTypes", "PhobosOnly");
        put("PHOBOSUNIT", "AttachEffect.Duration", "10");
        put("PHOBOSUNIT", "AttachEffect.FirepowerMultiplier", "2.0");

        int ares_u_key = 501, ares_wh_key = 502, phobos_u_key = 503, plain_u_key = 504;
        yr_ext_load_rules(test_read, test_entries, test_armor_name, 11, nullptr);
        yr_ext_cache_type(&ares_u_key, "ARESUNIT");
        yr_ext_cache_type(&phobos_u_key, "PHOBOSUNIT");
        yr_ext_cache_type(&plain_u_key, "PLAINUNIT");
        yr_ext_cache_warhead(&ares_wh_key, "ARESWH");
        yr_ext_source_release();

        void *au = (void *)510;
        void *pu = (void *)511;
        void *pl = (void *)512;
        yr_ext_techno_init(au, &ares_u_key, "ARESUNIT");
        yr_ext_techno_init(pu, &phobos_u_key, "PHOBOSUNIT");
        yr_ext_techno_init(pl, &plain_u_key, "PLAINUNIT");

        CHECK(yr_ext_techno_speed(au, 10) == 15);
        CHECK(yr_ext_techno_rof(au, 20) == 10);
        CHECK(yr_ext_techno_weapon_range(au, 100) == 100);
        CHECK(yr_ext_techno_weapon_range(pu, 100) == 170);
        CHECK(yr_ext_techno_weapon_range(pu, -512) == -512);
        CHECK(yr_ext_techno_damage(au, nullptr, 100) == 50);      // Ares ArmorMultiplier=2.0 -> 0.5x dmg
        CHECK(yr_ext_techno_damage(pl, au, 100) == 200);          // FirepowerMultiplier=2.0 -> 2.0x dmg
        CHECK(yr_ext_techno_damage(pl, pu, 50) == 150);
        CHECK(yr_ext_techno_damage(pl, pu, 100) == 300);          // Phobos AttachTypes wins (not 600!)

        // Zero-damage Ares warhead hit applies debuff + queues DEBUFFANIM.
        while (yr_ext_pending_anim_count() > 0) {
            yr_ext_pending_anim_take(nullptr, nullptr, 0, nullptr);
        }
        yr_ext_warhead_apply_ares_effects(pl, &ares_wh_key);
        CHECK(yr_ext_techno_damage(pl, nullptr, 100) == 200);     // Ares ArmorMultiplier=0.5 -> 2.0x dmg
        CHECK(yr_ext_pending_anim_count() == 1);
        char anim_name[64] = {};
        int rem = -1;
        void *got = yr_ext_pending_anim_take(&rem, anim_name, sizeof(anim_name), nullptr);
        CHECK(got == pl && rem == 0 && std::string(anim_name) == "DEBUFFANIM");

        // Second cumulative application stacks (0.5^-2 = 4.0x dmg).
        yr_ext_warhead_apply_ares_effects(pl, &ares_wh_key);
        CHECK(yr_ext_techno_damage(pl, nullptr, 100) == 400);

        yr_ext_techno_destroy(au);
        yr_ext_techno_destroy(pu);
        yr_ext_techno_destroy(pl);
        sections = std::move(saved_sections);
    }

    // Wave 49 (B36): preload [ArmorTypes] BEFORE Rule->Initialize populates ini_values(),
    // reload [RadiationTypes] without clearing ini_values(), case-insensitive INI keys,
    // Prerequisite.StolenTechs enforcement, and Versus.<stock_armor>= cached override.
    {
        auto saved_sections = sections;
        sections.clear();
        put("ArmorTypes", "custom_plate", "heavy");
        put("MODWH", "Versus.none", "25%");
        put("MODWH", "Versus.custom_plate", "175%");
        put("RadiationTypes", "CustomRad", "RadLevelMax=250");
        put("CustomRad", "RadLevelMax", "250");

        yr_ext_load_rules(test_read, test_entries, test_armor_name, 11, nullptr);
        CHECK(yr_ext_has_rules_source() == 1);

        int custom_idx = yr_ext_armor_index("custom_plate");
        CHECK(custom_idx >= 11);
        CHECK(yr_ext_armor_index("CUSTOM_PLATE") == custom_idx);

        int mod_unit = 601, mod_house = 602, mod_wh = 603;
        yr_ext_ini_store(&mod_unit, "Prerequisite.StolenTechs", "3");
        CHECK(yr_ext_ini_has(&mod_unit, "prerequisite.stolentechs") == 1);
        CHECK(std::string(yr_ext_ini_string(&mod_unit, "PREREQUISITE.STOLENTECHS")) == "3");

        // Reload rad types after Rule->Initialize: must preserve ini_values() and armor types.
        yr_ext_rad_defaults(500, 15, 15, 15, 1, 0.01, 0.01, 0.01, 0, 255, 0, 1, "RadWh");
        yr_ext_reload_rad_types();
        CHECK(yr_ext_armor_index("custom_plate") == custom_idx);
        CHECK(yr_ext_ini_has(&mod_unit, "Prerequisite.StolenTechs") == 1);
        CHECK(yr_ext_prerequisite_stolen_techs(&mod_unit, &mod_house) == -1);
        CHECK(yr_ext_house_mark_stolen_tech(&mod_house, 3) == 1);
        CHECK(yr_ext_prerequisite_stolen_techs(&mod_unit, &mod_house) == 1);

        double base_verses[11];
        for (int i = 0; i < 11; ++i) base_verses[i] = 1.0;
        yr_ext_cache_warhead_ex(&mod_wh, "MODWH", base_verses, 11);
        double got_none = 0.0, got_custom = 0.0;
        CHECK(yr_ext_warhead_versus_cached(&mod_wh, 0, &got_none) == 1);
        CHECK(std::fabs(got_none - 0.25) < 1e-6);
        CHECK(yr_ext_warhead_versus_cached(&mod_wh, custom_idx, &got_custom) == 1);
        CHECK(std::fabs(got_custom - 1.75) < 1e-6);
        CHECK(yr_ext_armor_index("MISSING_PLATE") < 0);
        CHECK(yr_ext_armor_index("Custom_Plate") == custom_idx);

        // AllowZeroDamage=yes & CellSpread.MaxAffect= bridge checks (Wave 50/51).
        int zero_wh = 604;
        put("ZEROWH", "AllowZeroDamage", "yes");
        put("ZEROWH", "CellSpread.MaxAffect", "3");
        yr_ext_cache_warhead_ex(&zero_wh, "ZEROWH", base_verses, 11);
        CHECK(yr_ext_warhead_allow_zero_damage(&zero_wh) == 1);
        CHECK(yr_ext_warhead_allow_zero_damage(&mod_wh) == 0);
        CHECK(yr_ext_warhead_cell_spread_max_affect(&zero_wh) == 3);
        CHECK(yr_ext_warhead_cell_spread_max_affect(&mod_wh) == -1);

        // LaserDuration= & LaserOuterColor= bridge checks (Wave 51).
        int laser_wpn = 605;
        put("LASERWPN", "LaserDuration", "24");
        put("LASERWPN", "LaserOuterColor", "10,120,255");
        yr_ext_cache_weapon_type(&laser_wpn, "LASERWPN");
        int lr = 0, lg = 0, lb = 0;
        CHECK(yr_ext_weapon_laser_duration(&laser_wpn, 15) == 24);
        CHECK(yr_ext_weapon_laser_outer_color(&laser_wpn, &lr, &lg, &lb) == 1);
        CHECK(lr == 10 && lg == 120 && lb == 255);

        yr_ext_source_release();
        CHECK(yr_ext_has_rules_source() == 0);
        sections = std::move(saved_sections);
    }

    if (failures) {
        std::fprintf(stderr, "yr ext host: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("yr ext host: all checks passed\n");
    return 0;
}
