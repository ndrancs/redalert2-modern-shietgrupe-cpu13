// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_ext_registry.hpp (the named-type
// registries of batch B1: armor types from [ArmorTypes]). CI compiles it with g++.
#include "../yr/glue/yr_ext_registry.hpp"
#include "../yr/glue/yr_ext_ini_file.hpp"

#include <cstdio>
#include <cstdlib>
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

// The engine's INIClass in a test: sections of ordered key/value pairs.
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

// The engine's own names, as armor.hh orders them (the real ones at run time).
std::vector<std::string> engine_names()
{
    return {"none", "flak", "plate", "light", "medium", "heavy", "wood", "steel", "concrete", "special_1", "special_2"};
}

// With no [ArmorTypes] the registry is exactly the engine's, in its order.
void test_engine_seed()
{
    MapIni ini;
    int added = load_armor_types(ini, engine_names());
    Enumerable<ArmorType> &armor = registries().armor_types;
    CHECK(added == 0);
    CHECK(armor.size() == engine_names().size());
    for (size_t i = 0; i < engine_names().size(); ++i) {
        CHECK(armor.at(i).name == engine_names()[i]);
        CHECK(armor.at(i).default_index == -1);
    }
}

// [ArmorTypes] entries come after the engine's, in file order, each with the
// index of the armor it inherits. AttachEffect and shield types are named by the
// entry's *value*, as upstream's Enumerable reads them ("0=Haste").
void test_custom_types()
{
    MapIni ini;
    ini.put("ArmorTypes", "alpha", "wood");
    ini.put("ArmorTypes", "beta", "heavy");
    ini.put("ArmorTypes", "gamma", "");
    ini.put("ArmorTypes", "none", "wood");   // reserved: never a type
    int added = load_armor_types(ini, engine_names());
    Enumerable<ArmorType> &armor = registries().armor_types;
    CHECK(added == 3);
    CHECK(armor.size() == engine_names().size() + 3);
    CHECK(armor.find("alpha") != nullptr);
    CHECK(armor.find("alpha")->default_index == 6);   // wood
    CHECK(armor.find("beta")->default_index == 5);    // heavy
    CHECK(armor.find("gamma")->default_index == -1);  // names none
    CHECK(armor.at(engine_names().size()).name == "alpha");
    // Names are matched as _strcmpi matches them.
    CHECK(armor.find("ALPHA") == armor.find("alpha"));
    CHECK(armor.find("Alpha")->default_index == 6);
}

// A named armor that does not exist is no inheritance, not index 0 by accident.
void test_unknown_inherit()
{
    MapIni ini;
    ini.put("ArmorTypes", "alpha", "unobtainium");
    load_armor_types(ini, engine_names());
    CHECK(registries().armor_types.find("alpha")->default_index == -1);
}

// A second load keeps the first load's types (their pointers stay valid for
// live objects) and adds the new ones in place.
void test_reload()
{
    MapIni first;
    first.put("ArmorTypes", "alpha", "light");
    load_armor_types(first, engine_names());
    size_t before = registries().armor_types.size();
    MapIni second;
    second.put("ArmorTypes", "delta", "steel");
    int added = load_armor_types(second, engine_names());
    Enumerable<ArmorType> &armor = registries().armor_types;
    CHECK(added == 1);
    CHECK(armor.find("alpha") != nullptr);
    CHECK(armor.find("delta") != nullptr);
    CHECK(armor.find("delta")->default_index == 7);   // steel
    CHECK(armor.size() == before + 1);
    // The engine's own types are reset by each load, then the section's entries apply.
    CHECK(armor.find("wood")->default_index == -1);
}

// An entry naming an engine armor updates it rather than adding a second one.
void test_engine_update()
{
    MapIni ini;
    ini.put("ArmorTypes", "wood", "heavy");
    size_t before = registries().armor_types.size();
    int added = load_armor_types(ini, engine_names());
    Enumerable<ArmorType> &armor = registries().armor_types;
    CHECK(added == 0);
    CHECK(armor.size() == before);
    CHECK(armor.find("wood")->default_index == 5);
}

// The overlay file: sections and keys case-insensitive, names kept, file order,
// comments and blanks skipped, a repeated key keeping its place and last value.
void test_ini_file()
{
    char const *dir = std::getenv("RUNNER_TEMP");
    if (!dir) dir = std::getenv("TEMP");
    std::string path = std::string(dir ? dir : ".") + "/yr_ext_ini_file_test.ini";
    FILE *file = std::fopen(path.c_str(), "wb");
    CHECK(file != nullptr);
    if (!file) return;
    std::fputs("; a comment\n[MTNK]\nAttachEffect.AttachTypes = Haste, Slow\n"
               "[AttachEffectTypes]\n0=Haste\n1=Slow\n"
               "[Haste]\nDuration=300\nArmorMultiplier=0.5\n\n"
               "  [Haste]  \nDuration = 150   ; the last value wins\n", file);
    std::fclose(file);

    IniFile overlay;
    CHECK(overlay.load(path));
    CHECK(!overlay.empty());
    CHECK(overlay.read("mtnk", "attacheffect.attachtypes") == "Haste, Slow");
    CHECK(overlay.read("MTNK", "Missing").empty());
    CHECK(overlay.read("Missing", "Duration").empty());
    std::vector<std::string> types = overlay.entries("attacheffecttypes");
    CHECK(types.size() == 2 && types[0] == "0" && types[1] == "1");
    CHECK(overlay.read("AttachEffectTypes", "0") == "Haste");
    CHECK(overlay.read("Haste", "Duration") == "150");

    // The extension registries read through it.
    load_attach_effects(overlay);
    Enumerable<AttachEffectType> &effects = registries().attach_effects;
    CHECK(effects.size() == 2);
    CHECK(effects.find("Haste") != nullptr);
    CHECK(effects.find("Haste")->duration == 150);
    CHECK(effects.find("Haste")->armor == 0.5);
    CHECK(effects.find("Slow")->duration == 0);
    CHECK(effects.find("Slow")->armor == 1.0);
    std::vector<std::string> names = split_names("A, B C,,D");
    CHECK(names.size() == 4 && names[0] == "A" && names[3] == "D");

    // [ShieldTypes]: the same per-type section shape.
    IniFile shields;
    std::string shield_path = std::string(dir ? dir : ".") + "/yr_ext_shield_test.ini";
    FILE *shield_file = std::fopen(shield_path.c_str(), "wb");
    CHECK(shield_file != nullptr);
    if (shield_file) {
        std::fputs("[ShieldTypes]\n0=Heavy\n1=Ghost\n[Heavy]\nStrength=400\nArmor=0.8\nRespawn=600\nSelfHeal=yes\n"
                   "[Ghost]\nStrength=50\n", shield_file);
        std::fclose(shield_file);
        CHECK(shields.load(shield_path));
        load_shield_types(shields);
        Enumerable<ShieldType> &types = registries().shield_types;
        CHECK(types.size() == 2);
        CHECK(types.find("Heavy")->strength == 400);
        CHECK(types.find("Heavy")->armor == 0.8);
        CHECK(types.find("Heavy")->respawn == 600);
        CHECK(types.find("Heavy")->self_heal);
        CHECK(types.find("Ghost")->strength == 50);
        CHECK(types.find("Ghost")->armor == 1.0);
        ::remove(shield_path.c_str());
    }

    std::remove(path.c_str());
    IniFile missing;
    CHECK(!missing.load(path));
    CHECK(missing.empty());
}

// The AttachEffect and shield keys added for the Techno subsystem parse into
// the model fields (DiscardOn, Cumulative, Powered, ReceivedDamage, ...).
void test_attach_effect_and_shield_fields()
{
    MapIni ini;
    ini.put("AttachEffectTypes", "0", "Marked");
    ini.put("Marked", "Duration", "120");
    ini.put("Marked", "Cumulative", "yes");
    ini.put("Marked", "Cumulative.MaxCount", "3");
    ini.put("Marked", "CumulativeAnimations", "A, B");
    ini.put("Marked", "CumulativeAnimations.CountIncrement", "2");
    ini.put("Marked", "DiscardOn", "Move, Health");
    ini.put("Marked", "DiscardOn.Health.BelowPercent", "0.5");
    ini.put("Marked", "Powered", "yes");
    ini.put("Marked", "AffectTypes", "MTNK, HTNK");
    ini.put("Marked", "PenetratesIronCurtain", "yes");
    ini.put("ShieldTypes", "0", "Strong");
    ini.put("Strong", "Strength", "200");
    ini.put("Strong", "InitialStrength", "150");
    ini.put("Strong", "Powered", "yes");
    ini.put("Strong", "ReceivedDamage.Minimum", "5");
    ini.put("Strong", "ReceivedDamage.Maximum", "50");
    ini.put("Strong", "AllowTransfer", "yes");
    ini.put("Strong", "SelfHealing", "0.05");
    ini.put("Strong", "Respawn.Rate", "0.5");
    ini.put("Strong", "Respawn", "0.25");

    load_attach_effects(ini);
    load_shield_types(ini);

    AttachEffectType *effect = registries().attach_effects.find("Marked");
    CHECK(effect != nullptr);
    if (effect) {
        CHECK(effect->duration == 120);
        CHECK(effect->cumulative);
        CHECK(effect->cumulative_max_count == 3);
        CHECK(effect->cumulative_animations.size() == 2);
        CHECK(effect->cumulative_animations_count_increment == 2);
        CHECK(discard_has(effect->discard_on, DiscardCondition_Move));
        CHECK(discard_has(effect->discard_on, DiscardCondition_Health));
        CHECK(effect->discard_health_below == 0.5);
        CHECK(effect->powered);
        CHECK(effect->affect_types.size() == 2);
        CHECK(effect->penetrates_iron_curtain);
    }

    ShieldType *shield = registries().shield_types.find("Strong");
    CHECK(shield != nullptr);
    if (shield) {
        CHECK(shield->strength == 200);
        CHECK(shield->initial_strength == 150);
        CHECK(shield->powered);
        CHECK(shield->received_damage_min == 5);
        CHECK(shield->received_damage_max == 50);
        CHECK(shield->allow_transfer == 1);
        CHECK(shield->self_heal_amount > 0.049 && shield->self_heal_amount < 0.051);
        CHECK(shield->respawn == 450);       // 0.5 in-game minutes x 900
        CHECK(shield->respawn_amount > 0.249 && shield->respawn_amount < 0.251);
    }
}

void test_two_pass_and_percent_defaults()
{
    registries().armor_types.clear();
    MapIni ini;
    ini.put("ArmorTypes", "super3", "super2");   // forward reference
    ini.put("ArmorTypes", "super2", "25%");      // literal percent default
    ini.put("ArmorTypes", "immune", "0%");       // literal zero default
    ini.put("ArmorTypes", "selfref", "selfref"); // self reference ignored
    ini.put("ArmorTypes", "decval", "0.75");     // literal numeric default
    int added = load_armor_types(ini, engine_names());
    Enumerable<ArmorType> &armor = registries().armor_types;
    CHECK(added == 5);
    ArmorType *s2 = armor.find("super2");
    ArmorType *s3 = armor.find("super3");
    ArmorType *im = armor.find("immune");
    ArmorType *sr = armor.find("selfref");
    ArmorType *dv = armor.find("decval");
    CHECK(s2 != nullptr && s2->has_default_percent && s2->default_percent > 0.249 && s2->default_percent < 0.251);
    CHECK(s3 != nullptr && !s3->has_default_percent && s3->default_index >= 0 && &armor.at((size_t)s3->default_index) == s2);
    CHECK(im != nullptr && im->has_default_percent && im->default_percent == 0.0);
    CHECK(sr != nullptr && !sr->has_default_percent && sr->default_index == -1);
    CHECK(dv != nullptr && dv->has_default_percent && dv->default_percent > 0.749 && dv->default_percent < 0.751);
}

}  // namespace

int main()
{
    test_engine_seed();
    test_custom_types();
    test_unknown_inherit();
    test_reload();
    test_engine_update();
    test_ini_file();
    test_attach_effect_and_shield_fields();
    test_two_pass_and_percent_defaults();
    if (failures) {
        std::fprintf(stderr, "yr ext registry: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("yr ext registry: all checks passed\n");
    return 0;
}
