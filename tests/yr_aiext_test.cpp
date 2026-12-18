// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for yr/glue/yr_aiext.hpp (the AI/scripting extension's
// pure model): script action ranges, variable operations and event comparisons,
// waypoint names, team type INI values, member matching, the timed force jump,
// move-action end modes, target masks and the vanilla target specification.
// CI compiles it with g++.
#include "../yr/glue/yr_aiext.hpp"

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
    test_target_masks();
    if (failures) {
        std::fprintf(stderr, "AI/scripting ext: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("AI/scripting ext: all checks passed\n");
    return 0;
}
