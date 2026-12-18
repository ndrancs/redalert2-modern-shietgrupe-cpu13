// SPDX-License-Identifier: GPL-3.0-or-later
// The AI/scripting extension model (Phobos batch B7): the parts of Ext/Team,
// Ext/TeamType, Ext/Script, Ext/TEvent, Ext/TAction, Ext/Trigger and
// Ext/Scenario that are arithmetic, ranges and string handling, with no engine
// class in reach. Host-tested by tests/yr_aiext_test.cpp; the host-side seam
// keeps the engine objects (TeamClass, ScriptClass, TEventClass, ...) and feeds
// these functions.
#pragma once

#include <climits>
#include <cstddef>
#include <string>
#include <vector>

#include "yr_ext.hpp"

namespace yr_ext {

// ---- script actions (aimd.ini [ScriptType] x=action,argument) ----------------
// The ranges Phobos adds to the engine's own actions
// (docs/AI-Scripting-and-Mapping.md, Ext/Script/Body.cpp).
constexpr int kScriptPlaySpeech = 24;
constexpr int kScriptAttackFirst = 10000, kScriptAttackLast = 10049;
constexpr int kScriptMoveFirst = 10050, kScriptMoveLast = 10099;
constexpr int kScriptGeneralFirst = 10100, kScriptGeneralLast = 10999;
constexpr int kScriptSetupFirst = 12000;
constexpr int kScriptUtilityFirst = 14000;
constexpr int kScriptFlowFirst = 16000, kScriptFlowLast = 16005;
constexpr int kScriptVariableFirst = 18000, kScriptVariableLast = 18071;

// The engine's MissionType order (vendor/ra2-decomp/include/mission.hh):
// MISSION_ATTACK=1, MOVE=2, QMOVE=3, HUNT=15, PATROL=25, ATTACK_MOVE=29.
constexpr int kMissionAttack = 1, kMissionMove = 2, kMissionQMove = 3,
              kMissionHunt = 15, kMissionPatrol = 25, kMissionAttackMove = 29;

struct ScriptAction {
    int action = 0;
    int argument = 0;
};

enum class ScriptActionRange {
    vanilla, attack, move, general, setup, utility, flow, variable, other
};

// 10000-10049 attack, 10050-10099 move to a techno, 10100+ general purpose,
// 12000+ setup, 14000+ utility, 16000-16005 flow control, 18000-18071 edits.
inline ScriptActionRange script_action_range(int action)
{
    if (action >= kScriptVariableFirst && action <= kScriptVariableLast) return ScriptActionRange::variable;
    if (action >= kScriptFlowFirst && action <= kScriptFlowLast) return ScriptActionRange::flow;
    if (action >= kScriptUtilityFirst && action < kScriptFlowFirst) return ScriptActionRange::utility;
    if (action >= kScriptSetupFirst && action < kScriptUtilityFirst) return ScriptActionRange::setup;
    if (action >= kScriptGeneralFirst && action <= kScriptGeneralLast) return ScriptActionRange::general;
    if (action >= kScriptMoveFirst && action <= kScriptMoveLast) return ScriptActionRange::move;
    if (action >= kScriptAttackFirst && action <= kScriptAttackLast) return ScriptActionRange::attack;
    if (action >= 0 && action <= 70) return ScriptActionRange::vanilla;
    return ScriptActionRange::other;
}

// The 18000-18071 range: the script variable edits (VariablesHandler).
inline bool is_ext_variable_action(int action)
{
    return action >= kScriptVariableFirst && action <= kScriptVariableLast;
}

// Exactly the actions Phobos's ProcessAction handles (the ranges above are the
// documented families; the gaps inside them are not handled).
inline bool script_action_known(int action)
{
    return action == kScriptPlaySpeech
        || (action >= 10000 && action <= 10017)
        || (action >= 10050 && action <= 10061)
        || (action >= 10100 && action <= 10105)
        || (action >= 12000 && action <= 12002)
        || (action >= 14000 && action <= 14004)
        || (action >= 16000 && action <= 16005)
        || is_ext_variable_action(action);
}

// An action above the engine's own (70) that no extension handles: the team's
// step ends (Phobos logs it).
inline bool script_action_unknown(int action)
{
    return action > 70 && !script_action_known(action);
}

// Ext/Script/Body.cpp RequiresTargetReachability: whether any line can attack
// or move, so a replacement script (17 change script, 18 change team, 16004
// pick random, 16005 jump back) can introduce one. The script is scanned whole.
inline bool script_requires_target_reachability(std::vector<ScriptAction> const &actions)
{
    for (ScriptAction const &node : actions) {
        int const action = node.action;

        if (action >= kScriptAttackFirst && action <= kScriptAttackLast) return true;

        switch (action) {
        case 0:   // attack target type
        case 1:   // attack waypoint
        case 3:   // move to waypoint
        case 4:   // move to cell
        case 15:  // spy building at waypoint
        case 16:  // patrol to waypoint
        case 46:  // attack enemy building
        case 47:  // move to enemy building
        case 48:  // scout
        case 53:  // gather at enemy base
        case 59:  // attack building at waypoint
            return true;

        case 17:  // change script
        case 18:  // change team
        case 16004:  // pick a random script
        case 16005:  // jump back to the previous script
            return true;

        case 11:  // assign mission: only the missions that attack or move
            switch (node.argument) {
            case kMissionAttack:
            case kMissionMove:
            case kMissionQMove:
            case kMissionHunt:
            case kMissionPatrol:
            case kMissionAttackMove:
                return true;
            default:
                break;
            }
            break;

        default:
            if (action >= kScriptMoveFirst && action <= kScriptMoveLast) return true;
            break;
        }
    }
    return false;
}

// ---- variable operations ----------------------------------------------------
// The twelve operations script actions 18000+, TAction 501/504 and trigger
// action 606 share (0 set, 1 add, 2 minus, ... 11 and).
enum VariableOperation {
    kVariableSet = 0, kVariableAdd, kVariableMinus, kVariableMultiply,
    kVariableDivide, kVariableMod, kVariableLeftShift, kVariableRightShift,
    kVariableReverse, kVariableXor, kVariableOr, kVariableAnd
};

// Applies one operation. False for an unknown operation or a zero divisor
// (`out` keeps `value`): the game faults there, the port refuses the write.
inline bool variable_apply(int operation, int value, int operand, int *out)
{
    int result = value;
    switch (operation) {
    case kVariableSet: result = operand; break;
    case kVariableAdd: result = value + operand; break;
    case kVariableMinus: result = value - operand; break;
    case kVariableMultiply: result = value * operand; break;
    case kVariableDivide:
        if (operand == 0) return false;
        result = value / operand;
        break;
    case kVariableMod:
        if (operand == 0) return false;
        result = value % operand;
        break;
    case kVariableLeftShift: result = value << operand; break;
    case kVariableRightShift: result = value >> operand; break;
    case kVariableReverse: result = ~value; break;
    case kVariableXor: result = value ^ operand; break;
    case kVariableOr: result = value | operand; break;
    case kVariableAnd: result = value & operand; break;
    default: return false;
    }
    if (out) *out = result;
    return true;
}

// ---- script variable action decode (18000-18071) ----------------------------
// Ext/Script/Body.cpp VariablesHandler: the action number is
// 18000 + group * 12 + operation. The group says which variable is written
// (target) and what the second operand is (source):
//   0 local <- number   1 global <- number
//   2 local <- local    3 global <- local
//   4 local <- global   5 global <- global
// The argument is packed: LOWORD = target variable index,
// HIWORD = the number or the source variable index.
enum class VariableSourceKind { number, local, global };

struct ScriptVariableAction {
    bool valid = false;
    bool target_global = false;
    int operation = kVariableSet;  // kVariableSet .. kVariableAnd
    VariableSourceKind source = VariableSourceKind::number;
};

inline ScriptVariableAction script_variable_action(int action)
{
    ScriptVariableAction out;
    if (!is_ext_variable_action(action)) return out;
    int const offset = action - kScriptVariableFirst;  // 0..71
    int const group = offset / 12;                     // 0..5
    out.valid = true;
    out.target_global = (group % 2) != 0;              // odd groups write global
    out.operation = offset % 12;
    out.source = group < 2 ? VariableSourceKind::number
               : group < 4 ? VariableSourceKind::local
                           : VariableSourceKind::global;
    return out;
}

// LOWORD / HIWORD of the script argument (the engine's macros are unsigned, so
// a negative index becomes a large positive one here too).
inline int script_argument_low(int argument) { return argument & 0xFFFF; }
inline int script_argument_high(int argument) { return (argument >> 16) & 0xFFFF; }

// ---- trigger event kinds (mycampaign.map [Events]) --------------------------
constexpr int kEventVariableFirst = 500, kEventVariableLast = 535;
constexpr int kEventShieldBroken = 600;
constexpr int kEventHouseOwnsTechno = 601, kEventHouseDoesntOwnTechno = 602;
constexpr int kEventCellHasTechno = 604, kEventCellHasTechnoFromList = 605;
constexpr int kEventAttachedUnderEffect = 606;
constexpr int kEventExtLast = kEventAttachedUnderEffect;

// A Phobos event kind (the engine's own kinds end below 500).
inline bool is_extended_trigger_event(int event)
{
    return event >= kEventVariableFirst && event <= kEventExtLast;
}

// One comparison of the variable events: the six operations each group of six
// repeats in this order (Ext/TEvent/Body.cpp).
enum VariableComparison {
    kCompareGreater = 0, kCompareLess, kCompareEqual,
    kCompareGreaterEqual, kCompareLessEqual, kCompareAnd
};

inline bool variable_compare(int comparison, int left, int right)
{
    switch (comparison) {
    case kCompareGreater: return left > right;
    case kCompareLess: return left < right;
    case kCompareEqual: return left == right;
    case kCompareGreaterEqual: return left >= right;
    case kCompareLessEqual: return left <= right;
    case kCompareAnd: return (left & right) != 0;
    default: return false;
    }
}

// The comparison a variable event asks for, or -1 when `event` is not one.
// Groups: 500-505 local/number, 506-511 global/number, 512-517 local/local,
// 518-523 global/local, 524-529 local/global, 530-535 global/global.
inline int variable_event_comparison(int event)
{
    if (event < kEventVariableFirst || event > kEventVariableLast) return -1;
    return (event - kEventVariableFirst) % 6;
}

struct VariableEventOperands {
    bool left_global = false;
    bool right_is_variable = false;  // false: the right is a plain number
    bool right_global = false;
};

// Which operands a variable event reads; false when it is not one.
inline bool variable_event_operands(int event, VariableEventOperands *out)
{
    int const comparison = variable_event_comparison(event);
    if (comparison < 0) return false;
    int const group = (event - kEventVariableFirst) / 6;  // 0..5
    if (out) {
        out->left_global = (group % 2) != 0;
        out->right_is_variable = group >= 2;
        out->right_global = group >= 4;
    }
    return true;
}

// TEventClass::GetFlags: 0x10 (logic) for every Phobos event except the shield
// event, which attaches to nothing (0).
inline int trigger_event_attach_flags(int event)
{
    return event == kEventShieldBroken ? 0 : 0x10;
}

// TEventClass::Persistable: Phobos's events stay tripped.
inline bool trigger_event_persistable(int event)
{
    return is_extended_trigger_event(event);
}

// TEventClass::Build_INI_Entry writes parameter type 43 (three integers) for
// every Phobos event.
inline int trigger_event_ini_entry_type(int event, int engine_type)
{
    return is_extended_trigger_event(event) ? 43 : engine_type;
}

// TriggerTypeClass::Has_Local_Set_Or_Cleared_Event: the events whose left or
// right operand is a local variable (500-505, 512-529) plus the engine's own
// Local Set event. `local_set_event` is that event's number.
inline bool trigger_event_has_local_set_or_cleared(int event, int local_set_event)
{
    return (event >= 500 && event <= 505)
        || (event >= 512 && event <= 529)
        || event == local_set_event;
}

// TriggerTypeClass::Has_Global_Set_Or_Cleared_Event: 506-511 and 518-535 plus
// the engine's own Global Set event.
inline bool trigger_event_has_global_set_or_cleared(int event, int global_set_event)
{
    return (event >= 506 && event <= 511)
        || (event >= 518 && event <= 535)
        || event == global_set_event;
}

// ---- waypoint names ---------------------------------------------------------
// ScenarioClass waypoints are named A, B, ... Z, AA, ... (base 26, A=1). The
// engine's Waypoint_To_String writes "0" for a negative index and "FXSHRXX" for
// INT_MAX (the end sentinel); String_To_Waypoint reads them back.
inline std::string waypoint_to_string(int index)
{
    if (index < 0) return "0";
    if (index == INT_MAX) return "FXSHRXX";

    long long value = (long long)index + 1;
    std::string digits;
    while (value > 0) {
        int digit = (int)(value % 26);
        if (digit == 0) digit = 26;  // A..Z, never a zero digit
        digits.insert(digits.begin(), (char)('A' + digit - 1));
        value = (value - digit) / 26;
    }
    return digits.empty() ? "0" : digits;
}

// -1 when the name is not letters only or the value does not fit an int (the
// game would overflow); else the waypoint index (A=0, Z=25, AA=26).
inline int waypoint_from_string(std::string const &name)
{
    long long value = 0;
    for (char c : name) {
        int upper = (c >= 'a' && c <= 'z') ? c - 'a' + 'A' : c;
        if (upper < 'A' || upper > 'Z') return -1;
        value = value * 26 + (upper - 'A' + 1);
        if (value > (long long)INT_MAX + 1) return -1;
    }
    long long index = value - 1;
    if (index < 0 || index > INT_MAX) return -1;
    return (int)index;
}

// ---- [TeamType] extensions --------------------------------------------------
// Ext/TeamType/Body.cpp: SetRecruitableOnLiberate (else [General]'s value) and
// ParaDropAircraft (the transport plane a Droppod team uses).
struct TeamTypeExtData {
    bool set_recruitable_given = false;
    int set_recruitable = 0;
    std::string paradrop_aircraft;  // AircraftType name; empty when unset
};

inline TeamTypeExtData load_teamtype_ext(IniSource const &ini, std::string const &section)
{
    TeamTypeExtData out;
    std::string const recruitable = ini.read(section, "SetRecruitableOnLiberate");
    if (!recruitable.empty() && recruitable != "<none>") {
        out.set_recruitable_given = true;
        out.set_recruitable = parse_int(recruitable, 0);
    }
    std::string const plane = ini.read(section, "ParaDropAircraft");
    if (plane != "<none>") out.paradrop_aircraft = plane;
    return out;
}

// >0 marks the liberated member recruitable, 0 not recruitable, <0 keeps the
// game's behaviour.
inline int recruitable_on_liberate(TeamTypeExtData const &data, int rules_default)
{
    return data.set_recruitable_given ? data.set_recruitable : rules_default;
}

// ---- team member matching ---------------------------------------------------
// TeamClass::Can_Add / Remove / Recruit_Member / GetTaskForceMissingMemberTypes:
// a task force entry matches a member when it is the member's own type or one
// of its TeamMember.ConsideredAs aliases (type names compared case-insensitively).
inline bool team_member_matches(std::string const &member_type,
                                std::vector<std::string> const &considered_as,
                                std::string const &wanted_type)
{
    if (same_name(member_type, wanted_type)) return true;
    for (std::string const &alias : considered_as)
        if (same_name(alias, wanted_type)) return true;
    return false;
}

// ---- timed force jump (script actions 16000-16002) --------------------------
// Ext/Team/Body.h's ForceJump fields and the TeamClass::AI hook: a countdown
// that jumps to the same line (repeat) or the next one when it expires.
struct ForceJumpState {
    enum Result { kNothing = 0, kJumpSameLine = 1, kJumpNextLine = 2 };

    int initial_countdown = -1;  // frames; <= 0: off
    int remaining = 0;
    bool running = false;
    bool repeat = false;

    void start(int count, bool repeat_line)
    {
        if (count <= 0) { stop(); return; }
        initial_countdown = count;
        remaining = count;
        running = true;
        repeat = repeat_line;
    }

    void stop()
    {
        initial_countdown = -1;
        remaining = 0;
        running = false;
        repeat = false;
    }

    void tick(int frames = 1)
    {
        if (!running) return;
        remaining -= frames;
        if (remaining < 0) remaining = 0;
    }

    bool expired() const { return running && remaining <= 0; }

    // One TeamClass::AI step: the jump the expired countdown asks for.
    Result on_expired()
    {
        if (!expired()) return kNothing;
        if (repeat) {
            remaining = initial_countdown;
            running = initial_countdown > 0;
            return kJumpSameLine;
        }
        initial_countdown = -1;
        running = false;
        remaining = 0;
        return kJumpNextLine;
    }
};

// Set_ForceJump_Countdown: a non-positive count means 15 frames per argument
// unit; a non-positive argument still leaves the countdown off.
inline int force_jump_countdown(int count, int argument)
{
    if (count <= 0) count = argument * 15;
    return count > 0 ? count : 0;
}

// TeamExt::PreviousScriptList: JumpBackToPreviousScript pops it, and an empty
// pop finishes the step without changing the script (Body.cpp:1193).
class PreviousScriptStack {
public:
    void push(int script_index) { stack_.push_back(script_index); }

    bool pop(int *script_index)
    {
        if (stack_.empty()) return false;
        if (script_index) *script_index = stack_.back();
        stack_.pop_back();
        return true;
    }

    bool empty() const { return stack_.empty(); }
    size_t size() const { return stack_.size(); }
    void clear() { stack_.clear(); }

private:
    std::vector<int> stack_;
};

// ---- move action end mode (script action 12002) -----------------------------
struct MoveUnit {
    bool available = true;  // alive, on the map, not in limbo/sinking/transported
    bool in_range = false;
    bool initiated = false;
};

// Ext/Script/Body.cpp MoveMissionEndStatus. Mode 0: the leader reached the
// target; 1: any unit did; 2: all did. False when the mode is unknown or the
// target is gone (mode 0 and 1 also need a leader).
inline bool move_mission_end(int mode, bool leader_present, std::vector<MoveUnit> const &units)
{
    if (mode < 0 || mode > 2 || (mode != 2 && !leader_present)) return false;

    if (mode == 2) {
        bool all = true;
        for (MoveUnit const &unit : units)
            if (unit.available && !unit.in_range) all = false;
        return all;
    }

    for (MoveUnit const &unit : units) {
        if (!unit.available) continue;
        if (mode == 1) {
            if (unit.in_range) return true;
        } else if (unit.in_range && unit.initiated) {
            return true;
        }
    }
    return false;
}

// ---- vanilla script target specification (actions 46, 47, 56, 58) -----------
// ScriptActionNode::Read accepts "<building type name>,<scan mode>": the type
// index plus a scan offset. Near is the default (0x20000); the game spells the
// highest one "hight".
constexpr int kTargetScanLow = 0x00000;
constexpr int kTargetScanHigh = 0x10000;
constexpr int kTargetScanNear = 0x20000;
constexpr int kTargetScanFar = 0x30000;

inline bool script_action_takes_target(int action)
{
    return action == 46 || action == 47 || action == 56 || action == 58;
}

struct ScriptTarget {
    int index = -1;
    int scan_offset = kTargetScanNear;
};

inline ScriptTarget script_target(int building_index, std::string const &scan_mode)
{
    ScriptTarget out;
    out.index = building_index;
    if (same_name(scan_mode, "low")) out.scan_offset = kTargetScanLow;
    else if (same_name(scan_mode, "hight") || same_name(scan_mode, "high")) out.scan_offset = kTargetScanHigh;
    else if (same_name(scan_mode, "far")) out.scan_offset = kTargetScanFar;
    return out;
}

// ---- random skip (script action 16003) --------------------------------------
// A roll in 1..100 skips the next line when it is not above the (clamped)
// percentage: 0 never skips, 100 always does.
inline bool skip_next_action(int roll, int percentage)
{
    if (percentage < 0) percentage = 0;
    if (percentage > 100) percentage = 100;
    return roll >= 1 && roll <= 100 && roll <= percentage;
}

// SkipNextAction: a percentage that is not in 0..100 falls back to the action's
// own argument, and is then clamped (Ext/Script/Body.cpp:903).
inline int skip_next_action_percentage(int argument, int percentage)
{
    if (percentage < 0 || percentage > 100) percentage = argument;
    if (percentage < 0) percentage = 0;
    if (percentage > 100) percentage = 100;
    return percentage;
}

// The full action: the effective percentage and the engine's 1..100 roll.
inline bool skip_next_action_roll(int roll, int argument, int percentage)
{
    return skip_next_action(roll, skip_next_action_percentage(argument, percentage));
}

// ---- attack target masks (script attack actions' second parameter) ----------
struct TargetMaskInfo {
    bool known = false;
    bool uses_team_leader = false;  // mask 8 (house threats), 34 (area threats)
    bool neutral_only = false;     // mask 27 (any neutral object)
};

inline TargetMaskInfo target_mask_info(int mask)
{
    TargetMaskInfo out;
    out.known = mask >= 1 && mask <= 37;
    out.uses_team_leader = mask == 8 || mask == 34;
    out.neutral_only = mask == 27;
    return out;
}

// ---- AI trigger weight (script actions 14000-14003) -------------------------
// Ext/Script/Body.cpp Decrease/IncreaseCurrentTriggerWeight: a non-positive
// modifier falls back to the action's argument, then to the rules default
// (the failure delta is used as-is, the success delta by magnitude, and a
// decrease negates a positive modifier).
inline double ai_trigger_weight_delta(bool success, int argument, double modifier,
                                      double failure_delta, double success_delta)
{
    if (modifier <= 0) modifier = argument;

    if (success) {
        if (modifier <= 0) modifier = success_delta < 0 ? -success_delta : success_delta;
    } else {
        if (modifier <= 0) modifier = failure_delta;
        else modifier = -modifier;
    }
    return modifier;
}

// ModifyCurrentTriggerWeight: add, then clamp to the maximum first, else the
// minimum.
inline double ai_trigger_weight(double current, double minimum, double maximum, double modifier)
{
    current += modifier;
    if (current > maximum) return maximum;
    if (current < minimum) return minimum;
    return current;
}

// WaitIfNoTarget: a negative attempt count is the action's argument, and a
// non-positive one means wait forever (-1).
inline int wait_no_target_attempts(int attempts, int argument)
{
    if (attempts < 0) attempts = argument;
    return attempts <= 0 ? -1 : attempts;
}

// ForceGlobalOnlyTargetHouseEnemy: a mode outside 0..2 is the action's argument.
inline int force_only_target_house_enemy_mode(int mode, int argument)
{
    return (mode < 0 || mode > 2) ? argument : mode;
}

}  // namespace yr_ext
