// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_aiext.hpp (the AI/scripting extension's
// pure model): script action ranges, variable operations and event comparisons,
// waypoint names, team type INI values, member matching, the timed force jump,
// move-action end modes, target masks and the vanilla target specification.
// CI compiles it with g++.
#include "../yr/glue/yr_aiext.hpp"
#include "../yr/glue/yr_varmap.hpp"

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
    std::map<std::string, std::vector<std::string>> sections;
    std::string read(std::string const &section, std::string const &key) const override
    {
        auto found = values.find(section + "." + key);
        return found == values.end() ? std::string() : found->second;
    }
    std::vector<std::string> entries(std::string const &section) const override
    {
        auto found = sections.find(section);
        return found == sections.end() ? std::vector<std::string>() : found->second;
    }
};

void test_script_ranges()
{
    CHECK(script_action_range(5) == ScriptActionRange::vanilla);
    CHECK(script_action_range(10000) == ScriptActionRange::attack);
    CHECK(script_action_range(10017) == ScriptActionRange::attack);
    CHECK(script_action_range(10018) == ScriptActionRange::attack);  // 10000-10049 per Phobos Body.h
    CHECK(script_action_range(11000) == ScriptActionRange::other);   // a gap inside 10100-10999's end
    CHECK(script_action_range(10050) == ScriptActionRange::move);
    CHECK(script_action_range(10100) == ScriptActionRange::general);
    CHECK(script_action_range(12000) == ScriptActionRange::setup);
    CHECK(script_action_range(14000) == ScriptActionRange::utility);
    CHECK(script_action_range(16005) == ScriptActionRange::flow);
    CHECK(script_action_range(18000) == ScriptActionRange::variable);
    CHECK(script_action_range(18071) == ScriptActionRange::variable);
    CHECK(script_action_range(18072) == ScriptActionRange::other);

    CHECK(is_ext_variable_action(18000) && is_ext_variable_action(18071));
    CHECK(!is_ext_variable_action(17999) && !is_ext_variable_action(18072));

    CHECK(script_action_known(24));
    CHECK(script_action_known(10017) && script_action_known(10061));
    CHECK(script_action_known(10105) && script_action_known(12002));
    CHECK(script_action_known(14004) && script_action_known(16005));
    CHECK(script_action_known(18071));
    // A gap inside a documented family is not handled.
    CHECK(!script_action_known(10018) && !script_action_known(12003) && !script_action_known(16006));

    CHECK(!script_action_unknown(5));    // the engine's own action
    CHECK(!script_action_unknown(10000));
    CHECK(!script_action_unknown(18071));
    CHECK(script_action_unknown(10018));
    CHECK(script_action_unknown(16006));
    CHECK(script_action_unknown(71));
}

void test_target_reachability()
{
    CHECK(!script_requires_target_reachability({}));

    CHECK(script_requires_target_reachability({{3, 0}}));       // move to waypoint
    CHECK(script_requires_target_reachability({{10051, 0}}));   // move to a techno
    CHECK(script_requires_target_reachability({{10000, 1}}));   // attack
    CHECK(script_requires_target_reachability({{17, 0}}));      // change script
    CHECK(script_requires_target_reachability({{18, 0}}));      // change team
    CHECK(script_requires_target_reachability({{16004, 1}}));   // pick random script
    CHECK(script_requires_target_reachability({{16005, 0}}));   // jump back
    CHECK(script_requires_target_reachability({{3, 0}, {16003, 50}}));
    CHECK(!script_requires_target_reachability({{5, 0}, {16003, 50}, {49, 0}}));

    // Assign mission: only the attack/move missions.
    CHECK(script_requires_target_reachability({{11, kMissionAttack}}));
    CHECK(script_requires_target_reachability({{11, kMissionMove}}));
    CHECK(script_requires_target_reachability({{11, kMissionQMove}}));
    CHECK(script_requires_target_reachability({{11, kMissionHunt}}));
    CHECK(script_requires_target_reachability({{11, kMissionPatrol}}));
    CHECK(script_requires_target_reachability({{11, kMissionAttackMove}}));
    CHECK(!script_requires_target_reachability({{11, 6}}));     // guard
}

void test_variable_operations()
{
    int out = 0;
    CHECK(variable_apply(kVariableSet, 5, 9, &out) && out == 9);
    CHECK(variable_apply(kVariableAdd, 5, 9, &out) && out == 14);
    CHECK(variable_apply(kVariableMinus, 5, 9, &out) && out == -4);
    CHECK(variable_apply(kVariableMultiply, 5, 9, &out) && out == 45);
    CHECK(variable_apply(kVariableDivide, 9, 4, &out) && out == 2);
    CHECK(variable_apply(kVariableMod, 9, 4, &out) && out == 1);
    CHECK(variable_apply(kVariableLeftShift, 3, 2, &out) && out == 12);
    CHECK(variable_apply(kVariableRightShift, 12, 2, &out) && out == 3);
    CHECK(variable_apply(kVariableReverse, 0, 99, &out) && out == ~0);
    CHECK(variable_apply(kVariableXor, 6, 3, &out) && out == 5);
    CHECK(variable_apply(kVariableOr, 6, 3, &out) && out == 7);
    CHECK(variable_apply(kVariableAnd, 6, 3, &out) && out == 2);

    // A zero divisor is refused and the output keeps the old value.
    out = 42;
    CHECK(!variable_apply(kVariableDivide, 5, 0, &out) && out == 42);
    CHECK(!variable_apply(kVariableMod, 5, 0, &out) && out == 42);
    CHECK(!variable_apply(12, 5, 0, &out) && out == 42);
}

void test_event_comparisons()
{
    CHECK(variable_compare(kCompareGreater, 3, 2));
    CHECK(!variable_compare(kCompareGreater, 2, 2));
    CHECK(variable_compare(kCompareLess, 2, 3));
    CHECK(variable_compare(kCompareEqual, 3, 3));
    CHECK(variable_compare(kCompareGreaterEqual, 3, 3));
    CHECK(variable_compare(kCompareLessEqual, 3, 3));
    CHECK(variable_compare(kCompareAnd, 6, 3));
    CHECK(!variable_compare(kCompareAnd, 4, 3));
    CHECK(!variable_compare(99, 1, 1));

    CHECK(variable_event_comparison(500) == kCompareGreater);
    CHECK(variable_event_comparison(505) == kCompareAnd);
    CHECK(variable_event_comparison(506) == kCompareGreater);
    CHECK(variable_event_comparison(512) == kCompareGreater);
    CHECK(variable_event_comparison(535) == kCompareAnd);
    CHECK(variable_event_comparison(499) == -1);
    CHECK(variable_event_comparison(536) == -1);

    VariableEventOperands operands;
    CHECK(variable_event_operands(500, &operands));
    CHECK(!operands.left_global && !operands.right_is_variable && !operands.right_global);
    CHECK(variable_event_operands(506, &operands));
    CHECK(operands.left_global && !operands.right_is_variable);
    CHECK(variable_event_operands(512, &operands));
    CHECK(!operands.left_global && operands.right_is_variable && !operands.right_global);
    CHECK(variable_event_operands(518, &operands));
    CHECK(operands.left_global && operands.right_is_variable && !operands.right_global);
    CHECK(variable_event_operands(524, &operands));
    CHECK(!operands.left_global && operands.right_is_variable && operands.right_global);
    CHECK(variable_event_operands(530, &operands));
    CHECK(operands.left_global && operands.right_is_variable && operands.right_global);
    CHECK(!variable_event_operands(600, &operands));
}

void test_event_flags()
{
    CHECK(!is_extended_trigger_event(499));
    CHECK(is_extended_trigger_event(500) && is_extended_trigger_event(606));
    CHECK(!is_extended_trigger_event(607));

    CHECK(trigger_event_attach_flags(500) == 0x10);
    CHECK(trigger_event_attach_flags(kEventShieldBroken) == 0);
    CHECK(trigger_event_attach_flags(kEventAttachedUnderEffect) == 0x10);

    CHECK(trigger_event_persistable(500) && trigger_event_persistable(606));
    CHECK(!trigger_event_persistable(499));

    CHECK(trigger_event_ini_entry_type(500, 7) == 43);
    CHECK(trigger_event_ini_entry_type(499, 7) == 7);

    CHECK(trigger_event_has_local_set_or_cleared(500, 55));
    CHECK(trigger_event_has_local_set_or_cleared(512, 55));
    CHECK(trigger_event_has_local_set_or_cleared(529, 55));
    CHECK(!trigger_event_has_local_set_or_cleared(506, 55));
    CHECK(trigger_event_has_local_set_or_cleared(55, 55));

    CHECK(trigger_event_has_global_set_or_cleared(506, 57));
    CHECK(trigger_event_has_global_set_or_cleared(518, 57));
    CHECK(trigger_event_has_global_set_or_cleared(535, 57));
    CHECK(!trigger_event_has_global_set_or_cleared(512, 57));
    CHECK(trigger_event_has_global_set_or_cleared(57, 57));
}

void test_waypoints()
{
    CHECK(waypoint_to_string(-1) == "0");
    CHECK(waypoint_to_string(0) == "A");
    CHECK(waypoint_to_string(25) == "Z");
    CHECK(waypoint_to_string(26) == "AA");
    CHECK(waypoint_to_string(701) == "ZZ");
    CHECK(waypoint_to_string(INT_MAX) == "FXSHRXX");

    for (int index : {0, 1, 25, 26, 27, 51, 52, 701, 1234}) {
        int const back = waypoint_from_string(waypoint_to_string(index));
        CHECK(back == index);
    }

    CHECK(waypoint_from_string("a") == 0);
    CHECK(waypoint_from_string("zz") == 701);
    CHECK(waypoint_from_string("") == -1);
    CHECK(waypoint_from_string("0") == -1);
    CHECK(waypoint_from_string("A1") == -1);
    CHECK(waypoint_from_string("FXSHRXX") == INT_MAX);  // the sentinel name
    CHECK(waypoint_from_string("AAAAAAAA") == -1);      // 8 letters do not fit an int
}

void test_team_type_ini()
{
    TestIni ini;
    ini.values["T1.SetRecruitableOnLiberate"] = "1";
    ini.values["T1.ParaDropAircraft"] = "PDPLANE";

    TeamTypeExtData data = load_teamtype_ext(ini, "T1");
    CHECK(data.set_recruitable_given && data.set_recruitable == 1);
    CHECK(data.paradrop_aircraft == "PDPLANE");
    CHECK(recruitable_on_liberate(data, -1) == 1);

    TeamTypeExtData none = load_teamtype_ext(ini, "T2");
    CHECK(!none.set_recruitable_given && none.paradrop_aircraft.empty());
    CHECK(recruitable_on_liberate(none, -1) == -1);

    ini.values["T3.SetRecruitableOnLiberate"] = "<none>";
    ini.values["T3.ParaDropAircraft"] = "<none>";
    TeamTypeExtData reset = load_teamtype_ext(ini, "T3");
    CHECK(!reset.set_recruitable_given && reset.paradrop_aircraft.empty());

    ini.values["T4.SetRecruitableOnLiberate"] = "0";
    TeamTypeExtData zero = load_teamtype_ext(ini, "T4");
    CHECK(zero.set_recruitable_given && recruitable_on_liberate(zero, 5) == 0);
}

void test_team_member_matching()
{
    std::vector<std::string> const aliases = {"GRIZZLY", "HTNK"};
    CHECK(team_member_matches("MTNK", aliases, "MTNK"));
    CHECK(team_member_matches("MTNK", aliases, "mtnk"));
    CHECK(team_member_matches("MTNK", aliases, "grizzly"));
    CHECK(!team_member_matches("MTNK", aliases, "APOC"));
    CHECK(!team_member_matches("MTNK", {}, "HTNK"));
}

void test_force_jump()
{
    ForceJumpState state;
    CHECK(!state.expired() && state.on_expired() == ForceJumpState::kNothing);

    state.start(30, false);
    CHECK(state.running && !state.expired());
    state.tick(29);
    CHECK(!state.expired());
    state.tick(1);
    CHECK(state.expired());
    CHECK(state.on_expired() == ForceJumpState::kJumpNextLine);
    CHECK(state.initial_countdown == -1 && !state.running);
    CHECK(state.on_expired() == ForceJumpState::kNothing);

    state.start(10, true);
    state.tick(10);
    CHECK(state.on_expired() == ForceJumpState::kJumpSameLine);
    CHECK(state.running && state.remaining == 10);
    state.tick(10);
    CHECK(state.on_expired() == ForceJumpState::kJumpSameLine);
    state.stop();
    CHECK(!state.running && !state.expired());
    CHECK(state.on_expired() == ForceJumpState::kNothing);

    // A non-positive count turns the jump off.
    state.start(5, false);
    state.start(0, false);
    CHECK(!state.running && state.initial_countdown == -1);
}

void test_move_end()
{
    std::vector<MoveUnit> const all_in = {{true, true, false}, {true, true, false}};
    std::vector<MoveUnit> const one_in = {{true, true, false}, {true, false, false}};
    std::vector<MoveUnit> const one_initiated = {{true, true, true}, {true, false, false}};

    CHECK(move_mission_end(2, false, all_in));
    CHECK(!move_mission_end(2, false, one_in));
    // An unavailable unit does not count.
    CHECK(move_mission_end(2, false, {{true, true, false}, {false, false, false}}));
    CHECK(move_mission_end(1, true, one_in));
    CHECK(!move_mission_end(1, true, {{true, false, false}}));
    CHECK(move_mission_end(0, true, one_initiated));
    CHECK(!move_mission_end(0, true, one_in));
    // Modes 0 and 1 need a leader; mode 2 does not.
    CHECK(!move_mission_end(1, false, one_in));
    CHECK(!move_mission_end(0, false, one_initiated));
    CHECK(!move_mission_end(3, true, all_in));
}

void test_script_target()
{
    CHECK(script_action_takes_target(46) && script_action_takes_target(47));
    CHECK(script_action_takes_target(56) && script_action_takes_target(58));
    CHECK(!script_action_takes_target(45) && !script_action_takes_target(57));

    CHECK(script_target(12, "").scan_offset == kTargetScanNear);
    CHECK(script_target(12, "near").scan_offset == kTargetScanNear);
    CHECK(script_target(12, "low").scan_offset == kTargetScanLow);
    CHECK(script_target(12, "hight").scan_offset == kTargetScanHigh);
    CHECK(script_target(12, "high").scan_offset == kTargetScanHigh);
    CHECK(script_target(12, "far").scan_offset == kTargetScanFar);
    CHECK(script_target(12, "LOW").scan_offset == kTargetScanLow);
    CHECK(script_target(12, "other").scan_offset == kTargetScanNear);
    CHECK(script_target(12, "far").index == 12);
}

void test_skip_next_action()
{
    CHECK(!skip_next_action(1, 0));
    CHECK(skip_next_action(1, 100));
    CHECK(skip_next_action(50, 50));
    CHECK(!skip_next_action(51, 50));
    CHECK(skip_next_action(100, 100));
    CHECK(!skip_next_action(0, 100));   // a roll outside 1..100 never skips
    CHECK(skip_next_action(1, 1000));   // clamped
    CHECK(!skip_next_action(1, -5));

    // An out-of-range percentage is the action's argument, then clamped.
    CHECK(skip_next_action_percentage(30, -1) == 30);
    CHECK(skip_next_action_percentage(30, 150) == 30);
    CHECK(skip_next_action_percentage(-10, -1) == 0);
    CHECK(skip_next_action_percentage(150, -1) == 100);
    CHECK(skip_next_action_percentage(30, 50) == 50);
    CHECK(skip_next_action_roll(30, 30, -1));
    CHECK(!skip_next_action_roll(31, 30, -1));
}

void test_force_jump_extras()
{
    // A non-positive count is 15 frames per argument unit.
    CHECK(force_jump_countdown(0, 2) == 30);
    CHECK(force_jump_countdown(-5, 3) == 45);
    CHECK(force_jump_countdown(10, 2) == 10);
    CHECK(force_jump_countdown(0, 0) == 0);
    CHECK(force_jump_countdown(0, -1) == 0);

    PreviousScriptStack stack;
    int script = 77;
    CHECK(!stack.pop(&script) && script == 77);
    stack.push(7);
    stack.push(9);
    CHECK(stack.size() == 2);
    CHECK(stack.pop(&script) && script == 9);
    CHECK(stack.pop(&script) && script == 7);
    CHECK(stack.empty());
    CHECK(!stack.pop(nullptr));
}

void test_ai_trigger_weight()
{
    // The argument first, then the rules delta; a decrease negates a positive one.
    CHECK(ai_trigger_weight_delta(true, 50, 0, -10, -20) == 50);
    CHECK(ai_trigger_weight_delta(true, 0, 0, -10, -20) == 20);
    CHECK(ai_trigger_weight_delta(true, 0, 5, -10, -20) == 5);
    CHECK(ai_trigger_weight_delta(false, 0, 5, -10, -20) == -5);
    CHECK(ai_trigger_weight_delta(false, 0, 0, 10, -20) == 10);
    CHECK(ai_trigger_weight_delta(false, 40, 0, 10, -20) == -40);

    CHECK(ai_trigger_weight(5, 0, 10, 8) == 10);
    CHECK(ai_trigger_weight(5, 0, 10, -8) == 0);
    CHECK(ai_trigger_weight(5, 0, 10, 2) == 7);

    CHECK(wait_no_target_attempts(-1, 4) == 4);
    CHECK(wait_no_target_attempts(0, 4) == -1);
    CHECK(wait_no_target_attempts(3, 4) == 3);
    CHECK(wait_no_target_attempts(-1, 0) == -1);

    CHECK(force_only_target_house_enemy_mode(1, 2) == 1);
    CHECK(force_only_target_house_enemy_mode(3, 2) == 2);
    CHECK(force_only_target_house_enemy_mode(-1, 2) == 2);
}

void test_target_masks()
{
    CHECK(target_mask_info(1).known);
    CHECK(target_mask_info(37).known);
    CHECK(!target_mask_info(0).known && !target_mask_info(38).known);
    CHECK(target_mask_info(8).uses_team_leader);
    CHECK(target_mask_info(34).uses_team_leader);
    CHECK(!target_mask_info(7).uses_team_leader);
    CHECK(target_mask_info(27).neutral_only);
    CHECK(!target_mask_info(26).neutral_only);
}

void test_script_variable_actions()
{
    ScriptVariableAction const set = script_variable_action(18000);
    CHECK(set.valid);
    CHECK(!set.target_global);
    CHECK(set.operation == kVariableSet);
    CHECK(set.source == VariableSourceKind::number);

    // Each group of twelve is one target/source pair.
    CHECK(script_variable_action(18011).operation == kVariableAnd);
    CHECK(!script_variable_action(18011).target_global);
    CHECK(script_variable_action(18012).target_global);
    CHECK(script_variable_action(18012).source == VariableSourceKind::number);
    CHECK(!script_variable_action(18024).target_global);
    CHECK(script_variable_action(18024).source == VariableSourceKind::local);
    CHECK(script_variable_action(18036).target_global);
    CHECK(script_variable_action(18036).source == VariableSourceKind::local);
    CHECK(!script_variable_action(18048).target_global);
    CHECK(script_variable_action(18048).source == VariableSourceKind::global);
    CHECK(script_variable_action(18060).target_global);
    CHECK(script_variable_action(18060).source == VariableSourceKind::global);
    CHECK(script_variable_action(18071).operation == kVariableAnd);
    CHECK(!script_variable_action(18072).valid);
    CHECK(!script_variable_action(17999).valid);

    CHECK(script_argument_low(0x00070005) == 5);
    CHECK(script_argument_high(0x00070005) == 7);
    CHECK(script_argument_low(-1) == 0xFFFF);
    CHECK(script_argument_high(-1) == 0xFFFF);
}

void test_apply_script_variable()
{
    VariableMap map;
    map.local()[5] = {"Five", 10};
    map.local()[3] = {"Three", 4};
    map.global()[3] = {"GThree", 20};

    // 18000 local <- number.
    CHECK(apply_script_variable(map, 18000, 5 | (7 << 16)));
    CHECK(map.local()[5].value == 7);
    // 18001 local add number.
    CHECK(apply_script_variable(map, 18001, 5 | (3 << 16)));
    CHECK(map.local()[5].value == 10);
    // Division by zero is refused, the value stays.
    CHECK(!apply_script_variable(map, 18004, 5 | (0 << 16)));
    CHECK(map.local()[5].value == 10);

    // 18024 local <- local (the source must exist).
    CHECK(!apply_script_variable(map, 18024, 5 | (9 << 16)));
    CHECK(apply_script_variable(map, 18024, 5 | (3 << 16)));
    CHECK(map.local()[5].value == 4);

    // 18036 global <- local.
    CHECK(apply_script_variable(map, 18036, 3 | (5 << 16)));
    CHECK(map.global()[3].value == 4);
    // 18048 local <- global.
    CHECK(apply_script_variable(map, 18048, 5 | (3 << 16)));
    CHECK(map.local()[5].value == 4);
    // 18060 global <- global.
    CHECK(apply_script_variable(map, 18060, 3 | (3 << 16)));
    CHECK(map.global()[3].value == 4);

    // The target must exist.
    CHECK(!apply_script_variable(map, 18000, 99 | (1 << 16)));
}

void test_variable_map_io()
{
    TestIni ini;
    ini.sections["VariableNames"] = {"0", "1", "2", "abc", "3", "-4", "5x"};
    ini.values["VariableNames.0"] = "Alpha,5";
    ini.values["VariableNames.1"] = "Beta";
    ini.values["VariableNames.2"] = "Gamma, 7";
    ini.values["VariableNames.abc"] = "Ignored,1";
    ini.values["VariableNames.3"] = "Delta,-2";
    ini.values["VariableNames.-4"] = "Neg,4";
    ini.values["VariableNames.5x"] = "Prefix,6";

    VariableMap map;
    map.local()[7] = {"Old", 1};
    read_variables(ini, false, map);
    CHECK(map.local().count(7) == 0);           // local is read again
    CHECK(map.local()[0].name == "Alpha" && map.local()[0].value == 5);
    CHECK(map.local()[1].name == "Beta" && map.local()[1].value == 0);
    CHECK(map.local()[2].name == "Gamma" && map.local()[2].value == 7);
    CHECK(map.global().empty());                // only the requested map
    CHECK(map.local().count(3) == 1 && map.local()[3].value == -2);
    CHECK(map.local()[-4].name == "Neg" && map.local()[-4].value == 4);
    CHECK(map.local()[5].name == "Prefix" && map.local()[5].value == 6);

    // Global: an already loaded map is kept.
    read_variables(ini, true, map);
    CHECK(map.global()[0].name == "Alpha");
    map.global()[0].value = 42;
    read_variables(ini, true, map);
    CHECK(map.global()[0].value == 42);
}

void test_variable_map_state()
{
    VariableMap map;
    map.global()[1] = {"One", 0};
    map.global()[2] = {"Two", 5};
    map.global()[3] = {"Three", -2};

    int value = 77;
    CHECK(set_variable_by_id(map, true, 2, 6));
    CHECK(map.global()[2].value == 6);
    CHECK(!set_variable_by_id(map, true, 2, 6));   // unchanged
    CHECK(!set_variable_by_id(map, true, 9, 1));   // absent
    CHECK(!set_variable_by_id(map, false, 2, 1));  // wrong map

    CHECK(get_variable_state_by_id(map, true, 2, &value) && value == 6);
    value = 77;
    CHECK(!get_variable_state_by_id(map, true, 9, &value) && value == 77);

    std::vector<int> changed = clear_globals(map);
    CHECK(changed.size() == 2 && changed[0] == 2 && changed[1] == 3);
    CHECK(map.global()[2].value == 0 && map.global()[3].value == 0);
    CHECK(clear_globals(map).empty());

    std::vector<std::pair<int, int>> buffer = carry_over_snapshot(map);
    CHECK(buffer.size() == 3 && buffer[0].first == 1 && buffer[0].second == 0);
    map.global()[2].value = 9;
    carry_over_restore(map, buffer);
    CHECK(map.global()[2].value == 0);
    // An index that no longer exists is not created.
    map.global().erase(3);
    carry_over_restore(map, buffer);
    CHECK(map.global().count(3) == 0);
}

void test_variable_save_and_next_scenario()
{
    VariableMap map;
    map.local()[2] = {"Two", 2};
    map.local()[5] = {"Five", 5};
    std::vector<VariableFileEntry> entries = variables_to_save(map, false, "GDI01.MAP");
    CHECK(entries.size() == 2);
    CHECK(entries[0].section == "GDI01.MAP" && entries[0].name == "Two" && entries[0].value == 2);
    CHECK(entries[1].name == "Five" && entries[1].value == 5);
    CHECK(variables_to_save(map, true, "GDI01.MAP").empty());

    CHECK(alternate_next_scenario(map, "ALT.MAP", "NEXT.MAP") == "NEXT.MAP");
    CHECK(alternate_next_scenario(map, "", "NEXT.MAP") == "NEXT.MAP");

    map.local()[8] = {"<Alternate Next Scenario>", 0};
    CHECK(alternate_next_scenario(map, "ALT.MAP", "NEXT.MAP") == "NEXT.MAP");
    map.local()[8].value = 1;
    CHECK(alternate_next_scenario(map, "ALT.MAP", "NEXT.MAP") == "ALT.MAP");

    map.local()[8].name = "<alternate next scenario>";  // strcmp is case-sensitive
    CHECK(alternate_next_scenario(map, "ALT.MAP", "NEXT.MAP") == "NEXT.MAP");

    map.global()[4] = {"<Alternate Next Scenario>", 2};
    CHECK(alternate_next_scenario(map, "ALT.MAP", "NEXT.MAP") == "ALT.MAP");

    map.global()[4].value = 0;
    map.global()[1] = {"First", 1};
    CHECK(alternate_next_scenario(map, "ALT.MAP", "NEXT.MAP") == "ALT.MAP");
    map.global()[1].value = 0;
    CHECK(alternate_next_scenario(map, "ALT.MAP", "NEXT.MAP") == "NEXT.MAP");
}

void test_variable_event_hit()
{
    VariableMap map;
    map.local()[0] = {"A", 5};
    map.local()[2] = {"B", 3};
    map.global()[0] = {"G", 3};

    // 500-505: local against a number; 506-511: global against a number.
    CHECK(variable_event_hit(map, 500, 0, 3));    // 5 > 3
    CHECK(!variable_event_hit(map, 501, 0, 3));   // 5 < 3
    CHECK(variable_event_hit(map, 502, 0, 5));    // 5 == 5
    CHECK(variable_event_hit(map, 506, 0, 2));    // global 3 > 2
    CHECK(!variable_event_hit(map, 506, 9, 2));   // absent left

    // 512-517: local against local (the right operand is an index).
    CHECK(variable_event_hit(map, 512, 0, 2));    // 5 > 3
    CHECK(!variable_event_hit(map, 512, 0, 9));   // absent source

    // 518-523: global target, local source.
    CHECK(!variable_event_hit(map, 518, 0, 2));   // 3 > 3
    CHECK(variable_event_hit(map, 520, 0, 2));    // 3 == 3

    // 530-535: global against global.
    CHECK(!variable_event_hit(map, 530, 0, 0));   // 3 > 3
    CHECK(variable_event_hit(map, 532, 0, 0));    // 3 == 3
    CHECK(variable_event_hit(map, 535, 0, 0));    // 3 & 3
}

}  // namespace

int main()
{
    test_script_ranges();
    test_target_reachability();
    test_variable_operations();
    test_event_comparisons();
    test_event_flags();
    test_waypoints();
    test_team_type_ini();
    test_team_member_matching();
    test_force_jump();
    test_move_end();
    test_script_target();
    test_skip_next_action();
    test_force_jump_extras();
    test_ai_trigger_weight();
    test_target_masks();
    test_script_variable_actions();
    test_apply_script_variable();
    test_variable_map_io();
    test_variable_map_state();
    test_variable_save_and_next_scenario();
    test_variable_event_hit();
    if (failures) {
        std::fprintf(stderr, "AI/scripting ext: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("AI/scripting ext: all checks passed\n");
    return 0;
}
