// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_house.hpp (the house / production /
// tech-tree policy models). CI compiles it with g++.
#include "../yr/glue/yr_house.hpp"

#include <cstdio>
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

bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

FactoryPlantEntry plant(int index, double bonus, int max = -1)
{
    FactoryPlantEntry entry;
    entry.type_index = index;
    entry.max_count = max;
    for (double &value : entry.cost_bonus) value = bonus;
    return entry;
}

// A plant's cost bonus is applied per category; MaxCount caps plants of one type.
void test_factory_plant()
{
    CHECK(near(factory_plant_multiplier({}, ProductionCategory::Vehicle, "MTNK", 1.0), 1.0));

    auto one = plant(1, 0.8);
    CHECK(near(factory_plant_multiplier({one}, ProductionCategory::Vehicle, "MTNK", 1.0), 0.8));

    // Two plants multiply: 0.8 * 0.5 = 0.4.
    auto half = plant(2, 0.5);
    CHECK(near(factory_plant_multiplier({one, half}, ProductionCategory::Infantry, "E1", 1.0), 0.4));

    // MaxCount 1: only one of the two plants of the same type counts.
    auto capped = plant(3, 0.5, 1);
    auto capped2 = plant(3, 0.8, 1);
    CHECK(near(factory_plant_multiplier({capped, capped2}, ProductionCategory::Vehicle, "MTNK", 1.0), 0.5));

    // AllowTypes / DisallowTypes filter the produced type.
    auto restricted = plant(4, 0.5);
    restricted.allow_types = {"MTNK"};
    CHECK(near(factory_plant_multiplier({restricted}, ProductionCategory::Vehicle, "MTNK", 1.0), 0.5));
    CHECK(near(factory_plant_multiplier({restricted}, ProductionCategory::Vehicle, "FV", 1.0), 1.0));

    auto blocked = plant(5, 0.5);
    blocked.disallow_types = {"FV"};
    CHECK(near(factory_plant_multiplier({blocked}, ProductionCategory::Vehicle, "FV", 1.0), 1.0));

    // The type's own multiplier blends the bonus towards 1.
    CHECK(near(factory_plant_multiplier({one}, ProductionCategory::Vehicle, "MTNK", 0.5), 0.9));
}

AcademyEntry academy(double infantry, double vehicle, double aircraft, double building)
{
    AcademyEntry entry;
    entry.infantry_veterancy = infantry;
    entry.vehicle_veterancy = vehicle;
    entry.aircraft_veterancy = aircraft;
    entry.building_veterancy = building;
    return entry;
}

// The strongest matching academy wins, never lowers the origin, capped.
void test_academy()
{
    auto basic = academy(0.25, 0.5, 0.75, 1.0);

    // Country filter off: nothing changes.
    CHECK(near(academy_veterancy({basic}, ProductionCategory::Infantry, "E1", 0.0, 2.0, false), 0.0));

    CHECK(near(academy_veterancy({basic}, ProductionCategory::Infantry, "E1", 0.0, 2.0, true), 0.25));
    CHECK(near(academy_veterancy({basic}, ProductionCategory::Vehicle, "MTNK", 0.0, 2.0, true), 0.5));
    CHECK(near(academy_veterancy({basic}, ProductionCategory::Naval, "DEST", 0.0, 2.0, true), 0.5));
    CHECK(near(academy_veterancy({basic}, ProductionCategory::Aircraft, "ORCA", 0.0, 2.0, true), 0.75));
    CHECK(near(academy_veterancy({basic}, ProductionCategory::Defense, "GAPOWR", 0.0, 2.0, true), 1.0));

    // The maximum across academies, not the sum.
    auto elite = academy(0.0, 0.0, 0.0, 0.0);
    elite.vehicle_veterancy = 2.0;
    CHECK(near(academy_veterancy({basic, elite}, ProductionCategory::Vehicle, "MTNK", 0.0, 2.0, true), 2.0));
    // Capped by VeteranCap.
    CHECK(near(academy_veterancy({basic, elite}, ProductionCategory::Vehicle, "MTNK", 0.0, 1.5, true), 1.5));
    // Never lowers an already higher origin.
    CHECK(near(academy_veterancy({basic}, ProductionCategory::Infantry, "E1", 1.0, 2.0, true), 1.0));

    // White list and black list.
    auto listed = academy(0.5, 0.5, 0.5, 0.5);
    listed.allow_types = {"E1"};
    listed.ignore_types = {"E2"};
    CHECK(near(academy_veterancy({listed}, ProductionCategory::Infantry, "E1", 0.0, 2.0, true), 0.5));
    CHECK(near(academy_veterancy({listed}, ProductionCategory::Infantry, "E2", 0.0, 2.0, true), 0.0));
    CHECK(near(academy_veterancy({listed}, ProductionCategory::Infantry, "E3", 0.0, 2.0, true), 0.0));
}

PowerEnhancerEntry enhancer(int index, double factor, int amount = 0, int max = -1)
{
    PowerEnhancerEntry entry;
    entry.type_index = index;
    entry.factor = factor;
    entry.amount = amount;
    entry.max_count = max;
    entry.affect_types = {"GAPOWR"};
    return entry;
}

// Output is scaled by the factors (rounded) and Amount is added separately.
void test_power_enhancer()
{
    CHECK(enhance_power({}, "GAPOWR", 100).output == 100);
    CHECK(enhance_power({}, "GAPOWR", 100).amount == 0);

    auto double_it = enhancer(1, 2.0);
    CHECK(enhance_power({double_it}, "GAPOWR", 100).output == 200);

    auto add = enhancer(2, 1.0, 50);
    auto result = enhance_power({double_it, add}, "GAPOWR", 100);
    CHECK(result.output == 200);
    CHECK(result.amount == 50);

    // MaxCount caps the enhancers of one type.
    auto capped = enhancer(3, 2.0, 0, 1);
    CHECK(enhance_power({capped, capped}, "GAPOWR", 100).output == 200);

    // AffectTypes filters.
    auto other = enhancer(4, 2.0);
    other.affect_types = {"GAPOWR2"};
    CHECK(enhance_power({other}, "GAPOWR", 100).output == 100);

    // Range: with a range set, an out-of-range or unknown distance skips it.
    auto ranged = enhancer(5, 2.0);
    ranged.range = 10;
    ranged.distance = 11;
    CHECK(enhance_power({ranged}, "GAPOWR", 100).output == 100);
    ranged.distance = 10;
    CHECK(enhance_power({ranged}, "GAPOWR", 100).output == 200);
    ranged.distance = -1;
    CHECK(enhance_power({ranged}, "GAPOWR", 100).output == 100);

    // An inactive (offline) enhancer contributes nothing.
    auto offline = enhancer(6, 2.0);
    offline.active = false;
    CHECK(enhance_power({offline}, "GAPOWR", 100).output == 100);
}

// Health scales the output; a custom damage factor blends it; never negative.
void test_damage_scaled_power()
{
    CHECK(damage_scaled_power(100, 0.5, 1.0) == 50);
    CHECK(damage_scaled_power(100, 1.0, 1.0) == 100);
    // factor 0.5: scale = 0.5 + 0.5 * health
    CHECK(damage_scaled_power(100, 0.5, 0.5) == 75);
    // factor 0: no damage scaling at all
    CHECK(damage_scaled_power(100, 0.0, 0.0) == 100);
    // A negative scale floors at zero.
    CHECK(damage_scaled_power(100, 0.0, 2.0) == 0);
}

// Excluded factories do not feed the multiple-factory bonus; the count never goes negative.
void test_factory_counts()
{
    FactoryCounts counts;
    counts.war_factories = 3;
    counts.non_mfb_war_factories = 1;
    CHECK(factory_count_without_non_mfb(counts, FactoryKind::WarFactory) == 2);

    counts.non_mfb_war_factories = 5;
    CHECK(factory_count_without_non_mfb(counts, FactoryKind::WarFactory) == 0);

    counts.barracks = 2;
    CHECK(factory_count_without_non_mfb(counts, FactoryKind::Barracks) == 2);

    counts.shipyards = 2;
    counts.non_mfb_shipyards = 2;
    CHECK(factory_count_without_non_mfb(counts, FactoryKind::NavalShipyard) == 0);
}

// Owner / ally switches and the type lists gate grinding.
void test_grinding()
{
    GrindingRules rules;
    CHECK(can_grind(rules, "MTNK", true, false));
    CHECK(can_grind(rules, "MTNK", false, false));  // enemies not gated by the switches

    rules.allow_owner = false;
    CHECK(!can_grind(rules, "MTNK", true, false));

    rules.allow_owner = true;
    rules.allow_allies = false;
    CHECK(!can_grind(rules, "MTNK", false, true));
    rules.allow_allies = true;
    CHECK(can_grind(rules, "MTNK", false, true));

    rules.allow_types = {"MTNK"};
    CHECK(can_grind(rules, "MTNK", true, false));
    CHECK(!can_grind(rules, "FV", true, false));

    rules.disallow_types = {"MTNK"};
    CHECK(!can_grind(rules, "MTNK", true, false));
}

// Allowed list filters, disallowed list skips or prohibits.
void test_adjacent()
{
    AdjacentRules rules;
    CHECK(classify_adjacent(rules, "GAPOWR", true) == Adjacency::Counts);

    rules.allowed = {"GAPOWR"};
    CHECK(classify_adjacent(rules, "GAPOWR", true) == Adjacency::Counts);
    CHECK(classify_adjacent(rules, "GAREFN", true) == Adjacency::Ignored);

    rules.allowed.clear();
    rules.disallowed = {"GAREFN"};
    CHECK(classify_adjacent(rules, "GAREFN", true) == Adjacency::Ignored);
    CHECK(classify_adjacent(rules, "GAREFN", false) == Adjacency::Counts);  // other house

    rules.prohibit = true;
    CHECK(classify_adjacent(rules, "GAREFN", true) == Adjacency::Prohibited);
}

// ExtraLimit raises the limits; the single-limit and multi-limit decisions match Phobos.
void test_build_limit()
{
    BuildLimitGroupRule rule;
    rule.types = {"MTNK"};
    rule.nums = {2};
    rule.type_factors = {1};

    auto owned = [](std::string const &type) { return type == "MTNK" ? 1 : 0; };
    CHECK(build_limit_result(rule, "MTNK", owned, {}, false, false, false) == CanBuild::Buildable);

    auto two_owned = [](std::string const &type) { return type == "MTNK" ? 2 : 0; };
    CHECK(build_limit_result(rule, "MTNK", two_owned, {}, false, false, false) ==
          CanBuild::TemporarilyUnbuildable);
    // Phobos checks and removes over-limit production before its
    // includeQueued fallback, so a queued type cannot bypass this hard limit.
    CHECK(build_limit_result(rule, "MTNK", two_owned, {"MTNK"}, true, false, false) ==
          CanBuild::TemporarilyUnbuildable);

    // ExtraLimit: one owned "FACT" adds 2 to the limit.
    rule.extra_limit_types = {"FACT"};
    rule.extra_limit_nums = {2};
    rule.extra_limit_max_count = {1};
    auto owned_extra = [](std::string const &type) {
        if (type == "MTNK") return 2;
        if (type == "FACT") return 5;  // capped to 1 by ExtraLimit.MaxCount
        return 0;
    };
    CHECK(effective_build_limits(rule, owned_extra) == std::vector<int>{4});
    CHECK(build_limit_result(rule, "MTNK", owned_extra, {}, false, false, false) == CanBuild::Buildable);

    // ExtraLimit.MaxNum caps the raised limit.
    rule.extra_limit_max_num = 3;
    CHECK(effective_build_limits(rule, owned_extra) == std::vector<int>{3});

    // ContentIfAny: any group type at its limit blocks.
    BuildLimitGroupRule any = rule;
    any.extra_limit_types.clear();
    any.extra_limit_nums.clear();
    any.extra_limit_max_count.clear();
    any.extra_limit_max_num = -1;
    any.nums = {1, 1};
    any.types = {"MTNK", "FV"};
    any.type_factors = {1, 1};
    auto any_owned = [](std::string const &type) { return type == "FV" ? 1 : 0; };
    CHECK(build_limit_result(any, "MTNK", any_owned, {}, false, true, false) ==
          CanBuild::TemporarilyUnbuildable);

    // Multi-limit: one group entry under its limit keeps the item buildable
    // (Phobos returns at the first entry below its limit).
    BuildLimitGroupRule multi;
    multi.types = {"MTNK", "FV"};
    multi.nums = {1, 1};
    multi.type_factors = {1, 1};
    auto multi_owned = [](std::string const &type) { return type == "MTNK" ? 1 : 0; };
    CHECK(build_limit_result(multi, "MTNK", multi_owned, {}, false, false, false) ==
          CanBuild::Buildable);
    CHECK(build_limit_result(multi, "FV", multi_owned, {}, false, false, false) ==
          CanBuild::Buildable);
    auto both_owned = [](std::string const &type) { return type.empty() ? 0 : 1; };
    CHECK(build_limit_result(multi, "MTNK", both_owned, {}, false, false, false) ==
          CanBuild::TemporarilyUnbuildable);

    // The full decision preserves Phobos's queue cleanup side effect. At a
    // single shared limit, an item in the group trims only its own queue by
    // the excess divided by the item's factor.
    rule.types = {"MTNK"};
    rule.nums = {2};
    rule.factor = 1;
    auto three_owned = [](std::string const &type) { return type == "MTNK" ? 3 : 0; };
    BuildLimitDecision trim = build_limit_decision(rule, "MTNK", three_owned, {}, false, false, false);
    CHECK(trim.result == CanBuild::TemporarilyUnbuildable);
    CHECK(trim.queue_removal == BuildLimitQueueRemoval::MatchingItem);
    CHECK(trim.queue_removal_count == 1);

    // Multi-limit groups remove all matching production when the current item
    // is outside a fully reached group. Preserve the exact source behavior for
    // both values of NotBuildableIfQueueMatch.
    rule.types = {"MTNK", "FV"};
    rule.nums = {1, 1};
    rule.factor = 1;
    rule.extra_limit_types.clear();
    rule.extra_limit_nums.clear();
    rule.extra_limit_max_count.clear();
    rule.extra_limit_max_num = -1;
    auto all_owned = [](std::string const &) { return 1; };
    BuildLimitDecision keep_queue = build_limit_decision(rule, "TRUCK", all_owned, {}, false, false, false);
    BuildLimitDecision clear_queue = build_limit_decision(rule, "TRUCK", all_owned, {}, false, false, true);
    CHECK(keep_queue.result == CanBuild::TemporarilyUnbuildable);
    CHECK(keep_queue.queue_removal == BuildLimitQueueRemoval::AllMatchingItem);
    CHECK(clear_queue.result == CanBuild::TemporarilyUnbuildable);
    CHECK(clear_queue.queue_removal == BuildLimitQueueRemoval::AllMatchingItem);

    // ContentIfAny removes only enough matching production to make the
    // candidate fit, even when NotBuildableIfQueueMatch is false.
    auto two_group_owned = [](std::string const &type) { return type == "MTNK" ? 2 : 0; };
    BuildLimitDecision content_trim = build_limit_decision(
        rule, "MTNK", two_group_owned, {}, false, true, false);
    CHECK(content_trim.result == CanBuild::TemporarilyUnbuildable);
    CHECK(content_trim.queue_removal == BuildLimitQueueRemoval::MatchingItem);
    CHECK(content_trim.queue_removal_count == 1);
}

void test_prerequisite_alternatives()
{
    auto owned = [](std::string const &name) {
        return name == "GAPILE" || name == "GATECH" ? 1 : 0;
    };
    auto defaults = prerequisite_alternatives(0, false, "", {}, owned);
    CHECK(!defaults.configured && !defaults.replace_default);

    // With only extra lists, a satisfied extra list grants an alternative;
    // if none match, the engine still evaluates its original prerequisite list.
    auto extra = prerequisite_alternatives(2, false, "", {"GAPILE, GATECH", "NAHAND, NATECH"}, owned);
    CHECK(extra.configured && extra.satisfied && !extra.replace_default);
    auto extra_unmet = prerequisite_alternatives(1, false, "", {"NAHAND,NATECH"}, owned);
    CHECK(extra_unmet.configured && !extra_unmet.satisfied && !extra_unmet.replace_default);

    // List0 replaces the stock list; List1 remains a separate OR alternative.
    auto replacement = prerequisite_alternatives(
        1, true, "NAHAND, NATECH", {"YABRCK"}, [](std::string const &name) { return name == "YABRCK" ? 1 : 0; });
    CHECK(replacement.configured && replacement.replace_default && replacement.satisfied);
    auto blocked = prerequisite_alternatives(0, true, "NAHAND", {}, owned);
    CHECK(blocked.replace_default && !blocked.satisfied);

    // Empty lists are satisfied, while unbounded counts and unknown types are
    // marked malformed so the engine adapter can log and mask them.
    auto empty = prerequisite_alternatives(1, false, "", {""}, owned);
    CHECK(empty.satisfied);
    auto too_many = prerequisite_alternatives(33, false, "", {}, owned);
    CHECK(too_many.malformed && !too_many.configured);
    auto unknown = prerequisite_alternatives(
        1, true, "NO_SUCH_BUILDING", {"OTHER"}, [](std::string const &name) {
            return name == "NO_SUCH_BUILDING" ? -1 : 0;
        });
    CHECK(unknown.malformed && unknown.replace_default && !unknown.satisfied);
    auto negative = negative_prerequisites("NATECH, NAWEAP", [](std::string const &name) {
        return name == "NAWEAP" ? 1 : 0;
    });
    CHECK(negative.blocks && !negative.malformed);
    negative = negative_prerequisites("NATECH, NAWEAP", [](std::string const &) { return 0; });
    CHECK(!negative.blocks && !negative.malformed);
    negative = negative_prerequisites("UNKNOWN", [](std::string const &) { return -1; });
    CHECK(!negative.blocks && negative.malformed);
    negative = negative_prerequisites("", [](std::string const &) { return 0; });
    CHECK(!negative.blocks && !negative.malformed);
    auto theaters = required_theaters("SNOW, NEWURBAN", "SNOW");
    CHECK(theaters.configured && theaters.allowed && !theaters.malformed);
    theaters = required_theaters("SNOW, NEWURBAN", "DESERT");
    CHECK(theaters.configured && !theaters.allowed && !theaters.malformed);
    theaters = required_theaters("NOT_A_THEATER", "SNOW");
    CHECK(theaters.malformed && theaters.allowed);
    theaters = required_theaters("", "SNOW");
    CHECK(!theaters.configured && theaters.allowed);
    auto stolen = stolen_tech_prerequisites("1, 11", [](int index) { return index == 1; });
    CHECK(stolen.configured && !stolen.satisfied && !stolen.malformed);
    stolen = stolen_tech_prerequisites("1, 11", [](int) { return true; });
    CHECK(stolen.configured && stolen.satisfied && !stolen.malformed);
    stolen = stolen_tech_prerequisites("-1", [](int) { return false; });
    CHECK(!stolen.configured && stolen.satisfied && !stolen.malformed);
    stolen = stolen_tech_prerequisites("32", [](int) { return true; });
    CHECK(stolen.malformed);
    bool malformed = false;
    CHECK(parse_prerequisite_buildings(" GAPILE, GATECH ", &malformed).size() == 2 && !malformed);
}

void test_factory_owners()
{
    auto resolve = [](std::string const &name) {
        if (name == "Americans") return 0;
        if (name == "Russians") return 1;
        if (name == "YuriCountry") return 2;
        return -1;
    };
    FactoryOwnerPolicy allied = parse_factory_owner_policy(" Americans, Americans ", "", resolve);
    CHECK(!allied.malformed && allied.allowed == std::vector<int>{0});
    FactoryOwnerPolicy invalid = parse_factory_owner_policy("MissingCountry", "", resolve);
    CHECK(invalid.malformed && invalid.allowed.empty());

    auto denied = factory_owner_decision(allied, {1}, 0, false, false);
    CHECK(denied.configured && !denied.allowed);
    auto captured = factory_owner_decision(allied, {0}, 0, false, false);
    CHECK(captured.allowed); // current captor is irrelevant; original owner is 0
    auto permanent = factory_owner_decision(allied, {}, std::uint32_t(1) << 0, false, false);
    CHECK(permanent.allowed); // permanent plan survives loss of its factory
    auto temporary_lost = factory_owner_decision(allied, {}, 0, false, false);
    CHECK(!temporary_lost.allowed); // HasAllPlans is supplied only while the building exists

    FactoryOwnerPolicy forbidden = parse_factory_owner_policy("", "Russians", resolve);
    CHECK(!factory_owner_decision(forbidden, {1}, 0, false, false).allowed);
    CHECK(factory_owner_decision(forbidden, {1, 0}, 0, false, false).allowed);
    CHECK(factory_owner_decision(forbidden, {1}, 0, true, true).allowed); // documented AI building exception
    CHECK(!factory_owner_decision(forbidden, {1}, 0, false, true).allowed); // units remain restricted for AI
    CHECK(factory_owner_decision(invalid, {1}, 0, false, false).allowed); // malformed config is masked
}

}  // namespace

int main()
{
    test_factory_plant();
    test_academy();
    test_power_enhancer();
    test_damage_scaled_power();
    test_factory_counts();
    test_grinding();
    test_adjacent();
    test_build_limit();
    test_prerequisite_alternatives();
    test_factory_owners();

    if (failures) {
        std::fprintf(stderr, "house: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("house: all checks passed\n");
    return 0;
}
