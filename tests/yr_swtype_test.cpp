// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_swtype.hpp (the superweapon extensions'
// pure model): INI load, weighted rolls, inhibitors/designators, launch sites,
// availability, LimboKill, SW.Next/SW.Link, ShowTimer, UseWeeds, messages and
// the EMPulse range. CI compiles it with g++.
#include "../yr/glue/yr_swtype.hpp"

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

struct TestIni : IniSource {
    std::map<std::string, std::string> values;
    std::string read(std::string const &section, std::string const &key) const override
    {
        auto found = values.find(section + "." + key);
        return found == values.end() ? std::string() : found->second;
    }
    std::vector<std::string> entries(std::string const &) const override { return {}; }
};

TechnoPresence make_techno()
{
    TechnoPresence techno;
    techno.is_alive = true;
    techno.health = 100;
    return techno;
}

void test_defaults()
{
    SWTypeExtData data;
    CHECK(data.type_id.empty());
    CHECK(data.money_amount == 0);
    CHECK(!data.use_ai_targeting && !data.auto_fire && data.manual_fire);
    CHECK(data.show_cameo && !data.unstoppable && data.allow_player);
    CHECK(data.allow_ai.empty() && data.inhibitors.empty() && !data.any_inhibitor);
    CHECK(data.designators.empty() && !data.any_designator);
    CHECK(data.range_minimum == -1.0 && data.range_maximum == -1.0);
    CHECK(data.required_houses == 0xFFFFFFFFu && data.forbidden_houses == 0u);
    CHECK(data.tech_level == 0 && !data.initial_ready && data.max_count == -1 && data.shots == -1);
    CHECK(data.message_color_scheme == -1 && !data.message_firer_color);
    CHECK(data.limbo_kill_affects_house == AffectedHouse::Owner);
    CHECK(data.sw_next_real_launch && !data.sw_next_ignore_inhibitors && data.sw_next_ignore_designators);
    CHECK(data.show_timer_priority == 0 && !data.show_timer_percentage_set);
    CHECK(data.detonate_warhead_full && !data.detonate_at_firer && !data.detonate_damage_set);
    CHECK(data.show_designator_range && data.tab_index == 1);
    CHECK(!data.sidebar_allow_set && data.sidebar_required_houses == 0xFFFFFFFFu);
    CHECK(!data.use_weeds && data.use_weeds_amount == -1 && !data.use_weeds_storage_timer);
    CHECK(data.use_weeds_readiness_animation_percentage == 0.9);
    CHECK(!data.empulse_target_self && !data.empulse_suspend_others);
    CHECK(!data.sw_link_grant && !data.sw_link_ready && !data.sw_link_reset);
    CHECK(data.eva_activated_owner.empty());
}

void test_load()
{
    TestIni ini;
    ini.values["SW.Type"] = "TestSW";
    ini.values["SW.Money.Amount"] = "500";
    ini.values["SW.EVA.Impatient"] = "EVA_Impatient";
    ini.values["SW.SW.AllowAI"] = "yes,no,yes";
    ini.values["SW.SW.Inhibitors"] = "PDPLANE,MTNK";
    ini.values["SW.SW.RangeMinimum"] = "2.5";
    ini.values["SW.SW.RangeMaximum"] = "7.5";
    ini.values["SW.SW.Shots"] = "2";
    ini.values["SW.SW.AllowPlayer"] = "no";
    ini.values["SW.SW.RequiredHouses"] = "Americans,British";
    ini.values["SW.SW.ForbiddenHouses"] = "Soviet";
    ini.values["SW.ShowTimer.Percentage"] = "yes";
    ini.values["SW.Detonate.Damage"] = "75";
    ini.values["SW.LimboKill.AffectsHouse"] = "Allies,Enemies";
    ini.values["SW.LimboDelivery.RandomWeights0"] = "1,2";
    ini.values["SW.LimboDelivery.RandomWeights1"] = "3";
    ini.values["SW.LimboDelivery.RandomWeights"] = "9";
    ini.values["SW.SW.Next"] = "Nuke,Chrono";
    ini.values["SW.SW.Next.IgnoreDesignators"] = "no";
    ini.values["SW.SuperWeaponSidebar.Allow"] = "yes";
    ini.values["SW.UseWeeds"] = "yes";
    ini.values["SW.UseWeeds.Amount"] = "120";
    ini.values["SW.EMPulse.Cannons"] = "GAPOWR";
    ini.values["SW.Message.Color"] = "4";
    ini.values["SW.TabIndex"] = "2";
    ini.values["SW.Message.Activated.Owner"] = "Hello";

    SWTypeExtData data;
    load_swtype_ext(ini, "SW", data);
    CHECK(data.type_id == "TestSW");
    CHECK(data.money_amount == 500);
    CHECK(data.eva_impatient == "EVA_Impatient");
    CHECK(data.allow_ai.size() == 3 && data.allow_ai[0] && !data.allow_ai[1] && data.allow_ai[2]);
    CHECK(data.inhibitors.size() == 2 && data.inhibitors[1] == "MTNK");
    CHECK(data.range_minimum == 2.5 && data.range_maximum == 7.5);
    CHECK(data.shots == 2 && !data.allow_player);
    CHECK(data.required_houses_text == "Americans,British");
    CHECK(data.forbidden_houses_text == "Soviet");
    CHECK(data.show_timer_percentage_set && data.show_timer_percentage);
    CHECK(data.detonate_damage_set && data.detonate_damage == 75);
    CHECK(data.limbo_kill_affects_house == (AffectedHouse::Allies | AffectedHouse::Enemies));
    CHECK(data.limbo_delivery_weights.size() == 2);
    CHECK(data.limbo_delivery_weights[0].size() == 1 && data.limbo_delivery_weights[0][0] == 9);
    CHECK(data.limbo_delivery_weights[1].size() == 1 && data.limbo_delivery_weights[1][0] == 3);
    CHECK(data.sw_next.size() == 2 && data.sw_next[0] == "Nuke");
    CHECK(!data.sw_next_ignore_designators);
    CHECK(data.sidebar_allow_set && data.sidebar_allow);
    CHECK(data.use_weeds && data.use_weeds_amount == 120);
    CHECK(data.empulse_cannons.size() == 1 && data.empulse_cannons[0] == "GAPOWR");
    CHECK(data.message_color == "4" && data.message_color_scheme == 4);
    CHECK(data.tab_index == 2);
    CHECK(data.message_activated_owner == "Hello");
    // Keys not in this section keep their defaults.
    CHECK(data.tech_level == 0 && data.manual_fire);

    // The house lists resolve against the house type array (index bits).
    resolve_swtype_house_lists(data, {"Americans", "Soviet", "British"});
    CHECK(data.required_houses == (1u | 4u));
    CHECK(data.forbidden_houses == 2u);

    // Absent keys do not overwrite the defaults, and <none> resets a field.
    TestIni none;
    none.values["SW.SW.ManualFire"] = "<none>";
    none.values["SW.SW.TechLevel"] = "3";
    SWTypeExtData reset;
    reset.manual_fire = false;
    load_swtype_ext(none, "SW", reset);
    CHECK(reset.manual_fire);              // <none>: the constructor default
    CHECK(reset.tech_level == 3);
}

void test_house_mask()
{
    std::vector<std::string> houses = {"Americans", "Soviet", "British"};
    CHECK(house_mask("Americans,British", houses) == (1u | 4u));
    CHECK(house_mask("soviet", houses) == 2u);       // case-insensitive
    CHECK(house_mask("Unknown, Americans", houses) == 1u); // unknown names ignored
    CHECK(house_mask("", houses) == 0u);
    CHECK(house_mask("none", houses) == 0u);
}

void test_affected_house()
{
    CHECK(parse_affected_house("Owner") == AffectedHouse::Owner);
    CHECK(parse_affected_house("Team") == (AffectedHouse::Owner | AffectedHouse::Allies));
    CHECK(parse_affected_house("All") == AffectedHouse::All);
    CHECK(parse_affected_house("Allies,Enemies") == (AffectedHouse::Allies | AffectedHouse::Enemies));
    CHECK(parse_affected_house("none") == AffectedHouse::None);
    CHECK(parse_affected_house("Bogus") == AffectedHouse::None);

    CHECK(can_target_house(AffectedHouse::All, false, false, false));
    CHECK(can_target_house(AffectedHouse::Owner, true, false, true));
    CHECK(!can_target_house(AffectedHouse::Allies, true, false, true));
    CHECK(can_target_house(AffectedHouse::Allies, false, false, true));
    CHECK(can_target_house(AffectedHouse::Allies, false, true, true)); // neutral only wins when listed
    CHECK(can_target_house(AffectedHouse::Neutral, false, true, false));
    CHECK(can_target_house(AffectedHouse::Enemies, false, false, false));
    CHECK(!can_target_house(AffectedHouse::Owner, false, false, false));
}

void test_weighted_rolls()
{
    // Without RollChances exactly one roll is made.
    std::vector<std::vector<int>> weights = {{1, 3}};
    CHECK(weighted_rolls({}, weights, 2, {0.1}) == std::vector<int>{0});
    CHECK(weighted_rolls({}, weights, 2, {0.5}) == std::vector<int>{1});
    CHECK(weighted_rolls({}, weights, 1, {0.5}).empty());   // index 1 is past size 1
    CHECK(weighted_rolls({}, {}, 2, {0.5}).empty());        // no weights, nothing

    // One roll per chance; a roll over its chance is skipped.
    weights = {{1}, {1}};
    CHECK(weighted_rolls({0.5, 0.2}, weights, 1, {0.4, 0.9}) == std::vector<int>{0});
    CHECK((weighted_rolls({0.5, 0.2}, weights, 1, {0.4, 0.1}) == std::vector<int>{0, 0}));

    // More rolls than weight lists: the last list repeats.
    weights = {{1}};
    CHECK((weighted_rolls({1.0, 1.0, 1.0}, weights, 1, {0.9, 0.9, 0.9}) == std::vector<int>{0, 0, 0}));

    // Missing dice read as 0.
    CHECK(weighted_rolls({}, weights, 1, {}).size() == 1);

    // ChooseOneWeighted: the first running sum the dice falls under.
    CHECK(choose_one_weighted(0.0, {1, 3}) == 0);
    CHECK(choose_one_weighted(0.24, {1, 3}) == 0);
    CHECK(choose_one_weighted(0.25, {1, 3}) == 1);   // the comparison is strict
    CHECK(choose_one_weighted(1.0, {1, 3}) == -1);
    CHECK(choose_one_weighted(0.5, {0, 0}) == -1);   // zero sum: nothing
    CHECK(choose_one_weighted(0.5, {}) == -1);
}

void test_inhibitors_designators()
{
    TechnoPresence techno = make_techno();
    techno.center = {0, 0};
    CHECK(is_inhibitor_eligible(techno));
    CHECK(is_inhibitor_eligible_in_range(techno, {3, 4}, 5.0));
    CHECK(!is_inhibitor_eligible_in_range(techno, {4, 4}, 5.0));
    CHECK(is_inhibitor_eligible_in_range(techno, {4, 4}, 6.0));

    TechnoPresence allied = techno;
    allied.allied_with_owner = true;
    CHECK(!is_inhibitor_eligible(allied));

    TechnoPresence building = techno;
    building.is_building = true;
    building.power_online = false;
    CHECK(!is_inhibitor_eligible(building));
    building.power_online = true;
    CHECK(is_inhibitor_eligible(building));

    TechnoPresence dead = techno;
    dead.health = 0;
    CHECK(!is_inhibitor_eligible(dead));
    dead = techno;
    dead.in_limbo = true;
    CHECK(!is_inhibitor_eligible(dead));
    dead = techno;
    dead.deactivated = true;
    CHECK(!is_inhibitor_eligible(dead));

    // The early return: the first type with a range stops the search, even
    // when it has no object.
    std::vector<SWTechnoGroup> groups = {{3, {}}, {10, {techno}}};
    CHECK(!has_inhibitor(groups, {0, 0}));
    groups = {{0, {}}, {10, {techno}}};
    CHECK(has_inhibitor(groups, {0, 0}));
    CHECK(!has_inhibitor({}, {0, 0}));

    // Designators are owned technos; no designator at all means "no restriction".
    TechnoPresence owned = techno;
    owned.same_house = true;
    CHECK(is_designator_eligible(owned));
    CHECK(!is_designator_eligible(techno));
    CHECK(is_designator_eligible_in_range(owned, {1, 1}, 2.0));
    CHECK(!is_designator_eligible_in_range(owned, {2, 2}, 2.0));
    CHECK(has_designator({}, {0, 0}));
    CHECK(!has_designator({{3, {}}}, {0, 0}));
    CHECK(has_designator({{3, {owned}}}, {0, 0}));
}

void test_launch_sites()
{
    CHECK(is_launch_site(true, 100, false, true, true));
    CHECK(!is_launch_site(true, 100, false, false, true));   // powerless
    CHECK(!is_launch_site(true, 100, true, true, true));      // in limbo
    CHECK(!is_launch_site(false, 100, false, true, true));    // dead
    CHECK(!is_launch_site(true, 0, false, true, true));       // no health
    CHECK(!is_launch_site(true, 100, false, true, false));    // not this super

    CHECK(is_launch_site_eligible(2.0, 5.0, {0, 0}, {3, 4}, false));  // 25 in [4, 25]
    CHECK(!is_launch_site_eligible(2.0, 5.0, {0, 0}, {6, 0}, false)); // 36 > 25
    CHECK(!is_launch_site_eligible(6.0, 5.0, {0, 0}, {3, 4}, false)); // below min ^ above max
    CHECK(is_launch_site_eligible(6.0, 5.0, {0, 0}, {3, 4}, true));   // ignored
    CHECK(is_launch_site_eligible(-1.0, -1.0, {0, 0}, {100, 100}, false)); // negatives pass
}

void test_availability()
{
    SWTypeExtData data;
    SWAvailability house;
    auto nothing = [](std::string const &) { return false; };
    auto everything = [](std::string const &) { return true; };

    CHECK(sw_is_available(data, house, "", nothing));

    data.tech_level = 2;
    CHECK(!sw_is_available(data, house, "", nothing));
    house.tech_level = 2;
    CHECK(sw_is_available(data, house, "", nothing));

    data.shots = 2;
    house.shots_used = 2;
    CHECK(!sw_is_available(data, house, "", nothing));
    house.shots_used = 1;
    CHECK(sw_is_available(data, house, "", nothing));

    data.allow_player = false;
    house.controlled_by_human = true;
    CHECK(!sw_is_available(data, house, "", nothing));
    data.allow_player = true;

    data.allow_ai = {true, false, true};
    house.controlled_by_human = false;
    house.ai_difficulty = 1;
    CHECK(!sw_is_available(data, house, "", nothing));
    house.ai_difficulty = 2;
    CHECK(sw_is_available(data, house, "", nothing));
    data.allow_ai = {false};
    CHECK(!sw_is_available(data, house, "", nothing));
    data.allow_ai.clear();

    data.required_houses = 1u << 2;
    house.house_type_index = 1;
    CHECK(!sw_is_available(data, house, "", nothing));
    house.house_type_index = 2;
    CHECK(sw_is_available(data, house, "", nothing));
    data.forbidden_houses = 1u << 2;
    CHECK(!sw_is_available(data, house, "", nothing));
    data.required_houses = 0xFFFFFFFFu;
    data.forbidden_houses = 0;
    house.house_type_index = 0;

    data.aux_buildings = {"ATOWER"};
    CHECK(!sw_is_available(data, house, "", nothing));
    CHECK(sw_is_available(data, house, "", everything));
    data.aux_buildings.clear();

    data.neg_buildings = {"ATOWER"};
    CHECK(!sw_is_available(data, house, "", everything));
    CHECK(sw_is_available(data, house, "", nothing));
    data.neg_buildings.clear();

    data.aux_technos = {"MTNK", "HTNK"};
    CHECK(!sw_is_available(data, house, "", nothing));
    CHECK(sw_is_available(data, house, "", everything));
    data.aux_technos.clear();

    data.neg_technos = {"MTNK"};
    CHECK(!sw_is_available(data, house, "", everything));
    CHECK(sw_is_available(data, house, "", nothing));
    data.neg_technos.clear();

    // The engine's own AuxBuilding is checked before the lists.
    CHECK(!sw_is_available(data, house, "GAPOWR", nothing));
    CHECK(sw_is_available(data, house, "GAPOWR", everything));
    CHECK(sw_is_available(data, house, "", nothing));
}

void test_limbo_kill()
{
    std::vector<LimboBuilding> buildings = {{0, 1}, {0, 2}, {0, 1}, {1, 1}, {1, 3}};

    // IDs in order, duplicate IDs once per house, counts per ID.
    CHECK(limbo_kill_select(buildings, {1, 2, 1}, {1, 2}, {true, false}) ==
          (std::vector<size_t>{0, 1}));
    CHECK(limbo_kill_select(buildings, {1, 2, 1}, {1, 2}, {true, true}) ==
          (std::vector<size_t>{0, 1, 3}));

    // No count: every matching building of the house.
    CHECK(limbo_kill_select(buildings, {1}, {}, {true, false}) ==
          (std::vector<size_t>{0, 2}));
    CHECK(limbo_kill_select(buildings, {1}, {}, {true, true}) ==
          (std::vector<size_t>{0, 2, 3}));

    // No allowed house, no id: nothing.
    CHECK(limbo_kill_select(buildings, {1}, {}, {false, false}).empty());
    CHECK(limbo_kill_select(buildings, {}, {}, {true, true}).empty());
    CHECK(limbo_kill_select({}, {1}, {}, {true}).empty());
}

void test_sw_next()
{
    SWTypeExtData data;
    SWNextTarget target;
    target.present = true;
    target.ready = true;

    CHECK(sw_next_launch(data, target).launch);
    CHECK(!sw_next_launch(data, target).restore_timer);

    target.ready = false;
    CHECK(!sw_next_launch(data, target).launch);
    target.ready = true;

    target.suspended = true;
    CHECK(!sw_next_launch(data, target).launch);
    target.suspended = false;

    target.can_afford = false;
    CHECK(!sw_next_launch(data, target).launch);
    target.can_afford = true;

    // Designators are ignored by default; inhibitors are not.
    target.has_designator = false;
    CHECK(sw_next_launch(data, target).launch);
    target.has_inhibitor = true;
    CHECK(!sw_next_launch(data, target).launch);
    data.sw_next_ignore_inhibitors = true;
    CHECK(sw_next_launch(data, target).launch);

    // IgnoreDesignators=no restores the check.
    data.sw_next_ignore_designators = false;
    CHECK(!sw_next_launch(data, target).launch);
    target.has_designator = true;
    CHECK(sw_next_launch(data, target).launch);

    // RealLaunch=no skips the present/ready/money gate, not the inhibitor and
    // designator gates, and puts the recharge timer back after the launch.
    data.sw_next_real_launch = false;
    target.present = target.ready = false;
    target.has_inhibitor = true;
    data.sw_next_ignore_inhibitors = false;
    CHECK(!sw_next_launch(data, target).launch);
    data.sw_next_ignore_inhibitors = true;
    SWNextLaunch fake = sw_next_launch(data, target);
    CHECK(fake.launch && fake.restore_timer);
}

void test_sw_link()
{
    SWTypeExtData data;
    SWLinkTarget target;

    // Granting a new super: Grant()'s return decides isActive; with no Ready
    // or InitialReady it is reset.
    data.sw_link_grant = true;
    SWLinkResult result = sw_link_apply(data, target);
    CHECK(result.granted && result.active && result.reset && !result.ready);

    target.initial_ready = true;
    result = sw_link_apply(data, target);
    CHECK(result.granted && result.active && !result.reset && result.ready);

    target.grant_charged = false;
    result = sw_link_apply(data, target);
    CHECK(!result.granted && !result.active && !result.reset && !result.ready);

    // An already present super: Reset wins, then Ready.
    target = SWLinkTarget{};
    target.present = true;
    data.sw_link_grant = false;
    data.sw_link_reset = true;
    result = sw_link_apply(data, target);
    CHECK(result.reset && result.active);
    data.sw_link_reset = false;
    data.sw_link_ready = true;
    result = sw_link_apply(data, target);
    CHECK(result.ready && result.active && !result.reset);
    data.sw_link_ready = false;
    result = sw_link_apply(data, target);
    CHECK(!result.active && !result.reset && !result.ready);
}

void test_show_timer()
{
    CHECK(show_timer_before(5, 3));
    CHECK(!show_timer_before(3, 5));
    CHECK(!show_timer_before(3, 3));
}

void test_use_weeds()
{
    CHECK(use_weeds_progress(50.0, 100) == 27);
    CHECK(use_weeds_progress(100.0, 100) == 54);
    CHECK(use_weeds_progress(200.0, 100) == 54);   // clamped at the stage count
    CHECK(use_weeds_progress(50.0, 0) == 0);       // no division by zero

    SWTypeExtData data;
    data.use_weeds = true;
    data.use_weeds_amount = 100;

    UseWeedsAnimResult anim = use_weeds_anim(data, false, 50.0);
    CHECK(anim.action == UseWeedsAnim::NotReady);
    data.use_weeds_storage_timer = true;
    anim = use_weeds_anim(data, false, 50.0);
    CHECK(anim.action == UseWeedsAnim::Progress && anim.progress == 27);
    anim = use_weeds_anim(data, true, 50.0);
    CHECK(anim.action == UseWeedsAnim::Ready);
    data.use_weeds = false;
    CHECK(use_weeds_anim(data, true, 50.0).action == UseWeedsAnim::Engine);

    data.use_weeds = true;
    UseWeedsTick tick = use_weeds_tick(data, 100.0);
    CHECK(tick.active && tick.consume && tick.timer == 0);
    tick = use_weeds_tick(data, 90.0);   // 0.9 * 100: almost ready
    CHECK(tick.active && !tick.consume && tick.timer == 15);
    tick = use_weeds_tick(data, 89.0);
    CHECK(tick.active && !tick.consume && tick.timer == 915);
    data.use_weeds_amount = -1;          // the engine's WeedCapacity is substituted by the host
    CHECK(!use_weeds_tick(data, 100.0).active);
}

void test_messages()
{
    CHECK(message_color(true, 3, 7, 5, true, 99) == 7);
    CHECK(message_color(true, 3, -1, 5, true, 99) == 99);
    CHECK(message_color(false, 3, 7, 5, true, 99) == 3);
    CHECK(message_color(false, -1, 7, 5, true, 99) == 5);
    CHECK(message_color(false, -1, 7, 5, false, 99) == 99);

    CHECK(sw_audience(true, true) == SWAudience::Owner);
    CHECK(sw_audience(false, true) == SWAudience::Allies);
    CHECK(sw_audience(false, false) == SWAudience::Enemies);

    SWTypeExtData data;
    CHECK(detonate_damage(data, 42) == 42);
    data.detonate_damage = 7;
    data.detonate_damage_set = true;
    CHECK(detonate_damage(data, 42) == 7);
}

void test_empulse()
{
    EMPulseRange range = empulse_cannon_range(true, true, true, 5120.0, 256.0, -1.0, -1.0, 256.0);
    CHECK(range.minimum == -1.0 && range.maximum == -1.0);   // TargetSelf
    range = empulse_cannon_range(false, false, true, 5120.0, 256.0, -1.0, -1.0, 256.0);
    CHECK(range.minimum == 0.0 && range.maximum == 0.0);     // no building
    range = empulse_cannon_range(false, true, true, 5120.0, 256.0, -1.0, -1.0, 256.0);
    CHECK(range.minimum == 1.0 && range.maximum == 20.0);    // leptons -> cells
    range = empulse_cannon_range(false, true, true, 5120.0, 256.0, 2.0, 10.0, 256.0);
    CHECK(range.minimum == 2.0 && range.maximum == 10.0);    // explicit wins
    range = empulse_cannon_range(false, true, false, 5120.0, 256.0, 2.0, 8.0, 256.0);
    CHECK(range.minimum == 2.0 && range.maximum == 8.0);

    CHECK(empulse_cannon_eligible(true, true, 100, false, true, false, false));
    CHECK(!empulse_cannon_eligible(true, true, 100, false, false, false, false));
    CHECK(empulse_cannon_eligible(false, true, 100, false, true, true, true));
    CHECK(!empulse_cannon_eligible(false, true, 100, false, true, true, false));
    CHECK(!empulse_cannon_eligible(true, false, 100, false, true, false, false));
}

void test_registry()
{
    NewSWTypeRegistry registry;
    CHECK(registry.find("A") == -1);       // nothing registered yet
    CHECK(registry.at_index(-2) == nullptr);
    CHECK(registry.add("A") == -2);        // Ares keeps the positive indices
    CHECK(registry.add("B") == -3);
    CHECK(registry.find("a") == -2);       // case-insensitive
    CHECK(registry.find("B") == -3);
    CHECK(registry.find("C") == -1);
    CHECK(registry.at_index(-2) && *registry.at_index(-2) == "A");
    CHECK(registry.at_index(-3) && *registry.at_index(-3) == "B");
    CHECK(registry.at_index(-1) == nullptr);
    CHECK(registry.at_index(-4) == nullptr);
    CHECK(registry.size() == 2);
    registry.clear();
    CHECK(registry.size() == 0);
}

void test_fire_effects()
{
    SWTypeExtData data;
    CHECK(sw_fire_steps(data, false, false).empty());

    data.limbo_delivery_types = {"A"};
    CHECK(sw_fire_steps(data, false, false).size() == 1);
    data.limbo_kill_ids = {1};
    data.detonate_warhead = "X";
    data.sw_next = {"Y"};
    data.sw_link = {"Z"};
    data.message_activated_owner = "M";
    data.eva_activated_allies = "E";
    std::vector<SWFireStep> steps = sw_fire_steps(data, true, true);
    std::vector<SWFireStep> const expected = {
        SWFireStep::limbo_delivery, SWFireStep::limbo_kill, SWFireStep::detonation,
        SWFireStep::sw_next, SWFireStep::type_conversion, SWFireStep::sw_link,
        SWFireStep::empulse, SWFireStep::activated_message, SWFireStep::activated_eva};
    CHECK(steps.size() == expected.size());
    for (size_t i = 0; i < steps.size() && i < expected.size(); ++i) CHECK(steps[i] == expected[i]);
    // TargetSelf leaves the launch to the engine.
    data.empulse_target_self = true;
    CHECK(sw_fire_steps(data, true, false).size() == expected.size() - 2);

    // LimboDelivery: the ID persists when the list is short (upstream's loop).
    CHECK(limbo_delivery_all(3).size() == 3);
    std::vector<LimboDelivery> plan = limbo_delivery_plan(3, {10, 20}, limbo_delivery_all(3));
    CHECK(plan.size() == 3);
    CHECK(plan[0].type_index == 0 && plan[0].id == 10);
    CHECK(plan[1].id == 20);
    CHECK(plan[2].id == 20);
    plan = limbo_delivery_plan(3, {10}, {1, 0});
    CHECK(plan.size() == 2 && plan[0].type_index == 1 && plan[0].id == -1 && plan[1].id == 10);
    plan = limbo_delivery_plan(3, {}, {0});
    CHECK(plan.size() == 1 && plan[0].id == -1);
    CHECK(limbo_delivery_plan(3, {10}, {5}).empty());

    // EMPulse assignment: a non-positive max assigns every cannon (the loop's
    // i + 1 == count never fires for 0).
    CHECK(empulse_assign_count(5, -1) == 5);
    CHECK(empulse_assign_count(5, 0) == 5);
    CHECK(empulse_assign_count(5, 2) == 2);
    CHECK(empulse_assign_count(2, 5) == 2);
    CHECK(empulse_assign_count(0, 3) == 0);

    CHECK(empulse_should_suspend({}, {}));
    CHECK(empulse_should_suspend({"A"}, {"A"}));
    CHECK(empulse_should_suspend({"A"}, {"a"}));
    CHECK(!empulse_should_suspend({"A"}, {"B"}));
    CHECK(!empulse_should_suspend({}, {"B"}));   // the first range decides
    CHECK(!empulse_should_suspend({"A"}, {}));

    Cell const target{3, 4};
    Cell const firer{9, 9};
    Cell at = detonate_target_cell(false, false, target, firer);
    CHECK(at.x == 3 && at.y == 4);
    at = detonate_target_cell(true, true, target, firer);
    CHECK(at.x == 9 && at.y == 9);
    at = detonate_target_cell(true, false, target, firer);
    CHECK(at.x == 0 && at.y == 0);
}

}  // namespace

int main()
{
    test_defaults();
    test_load();
    test_house_mask();
    test_affected_house();
    test_weighted_rolls();
    test_inhibitors_designators();
    test_launch_sites();
    test_availability();
    test_limbo_kill();
    test_sw_next();
    test_sw_link();
    test_show_timer();
    test_use_weeds();
    test_messages();
    test_empulse();
    test_fire_effects();
    test_registry();
    if (failures) {
        std::fprintf(stderr, "swtype ext: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("swtype ext: all checks passed\n");
    return 0;
}
