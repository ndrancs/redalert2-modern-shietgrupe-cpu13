// SPDX-License-Identifier: GPL-3.0-or-later
// The scenario variable map (Phobos Ext/Scenario, the base of every trigger,
// action and script variable edit): local and global variables keyed by index,
// their INI read/write, the tag notify state, the carry-over buffer and the
// Alternate Next Scenario decision. Pure C++ (no game headers); the host test
// drives it with an IniSource and feeds the engine's ScenarioClass variables.
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "yr_aiext.hpp"
#include "yr_ext.hpp"

namespace yr_ext {

// ScenarioExt::ExtendedVariable (Ext/Scenario/Body.h:12): a name of at most
// 0x100 bytes and a value.
struct ExtendedVariable {
    std::string name;
    int value = 0;
};

// ScenarioExt::Variables[2]: index 0 is local, 1 global.
struct VariableMap {
    std::map<int, ExtendedVariable> variables[2];

    std::map<int, ExtendedVariable> &local() { return variables[0]; }
    std::map<int, ExtendedVariable> &global() { return variables[1]; }
    std::map<int, ExtendedVariable> const &local() const { return variables[0]; }
    std::map<int, ExtendedVariable> const &global() const { return variables[1]; }
    void clear()
    {
        variables[0].clear();
        variables[1].clear();
    }
};

// sscanf("%d") / atoi semantics: leading whitespace, an optional sign and the
// digits that follow; false when there is no digit at all.
inline bool leading_int(std::string const &text, int *out)
{
    char *end = nullptr;
    long value = strtol(text.c_str(), &end, 10);
    if (end == text.c_str()) return false;
    if (out) *out = (int)value;
    return true;
}

inline int atoi_prefix(std::string const &text)
{
    int value = 0;
    leading_int(text, &value);
    return value;
}

// ScenarioExt::ReadVariables (Ext/Scenario/Body.cpp:37): the local map is
// cleared and read again; a global map that already has entries is kept. Each
// [VariableNames] key must start with the variable index; its value is
// "Name,Value" (a missing value is 0, a missing entry is the key itself).
inline void read_variables(IniSource const &ini, bool is_global, VariableMap &map)
{
    if (!is_global)
        map.variables[0].clear();
    else if (!map.variables[1].empty())
        return;

    for (std::string const &key : ini.entries("VariableNames")) {
        int index = 0;
        if (!leading_int(key, &index)) continue;

        ExtendedVariable &var = map.variables[is_global ? 1 : 0][index];
        std::string text = ini.read("VariableNames", key);
        if (text.empty()) text = key;

        size_t const comma = text.find(',');
        var.name = comma == std::string::npos ? text : text.substr(0, comma);
        var.value = comma == std::string::npos ? 0 : atoi_prefix(text.substr(comma + 1));
    }
}

// SetVariableToByID: only an existing variable whose value differs changes.
// True when the value changed (the engine then sets VariablesChanged and
// notifies the local/global tag).
inline bool set_variable_by_id(VariableMap &map, bool is_global, int index, int state)
{
    auto &dict = map.variables[is_global ? 1 : 0];
    auto it = dict.find(index);
    if (it == dict.end() || it->second.value == state) return false;
    it->second.value = state;
    return true;
}

// GetVariableStateByID: the caller's output is untouched when the index is absent.
inline bool get_variable_state_by_id(VariableMap const &map, bool is_global, int index, int *out)
{
    auto const &dict = map.variables[is_global ? 1 : 0];
    auto it = dict.find(index);
    if (it == dict.end()) return false;
    if (out) *out = it->second.value;
    return true;
}

// ClearLotsOfShit_GlobalVariable: zero every non-zero global, returning the
// indices whose tag must be notified.
inline std::vector<int> clear_globals(VariableMap &map)
{
    std::vector<int> changed;
    for (auto &[index, var] : map.variables[1]) {
        if (var.value) {
            var.value = 0;
            changed.push_back(index);
        }
    }
    return changed;
}

// EvadeClass_CarryOverShit / DoShit: the global values survive a scenario end.
inline std::vector<std::pair<int, int>> carry_over_snapshot(VariableMap const &map)
{
    std::vector<std::pair<int, int>> buffer;
    for (auto const &[index, var] : map.variables[1]) buffer.emplace_back(index, var.value);
    return buffer;
}

inline void carry_over_restore(VariableMap &map, std::vector<std::pair<int, int>> const &buffer)
{
    for (auto const &[index, value] : buffer) set_variable_by_id(map, true, index, value);
}

// One line of the saved INI: WriteInteger(section = scenario file name,
// key = variable name, value).
struct VariableFileEntry {
    std::string section;
    std::string name;
    int value = 0;
};

// SaveVariablesToFile: the entries written for one map, in index order. The
// engine merges them into an existing locals.ini/globals.ini, so other scenarios'
// sections survive; a repeated name overwrites.
inline std::vector<VariableFileEntry> variables_to_save(VariableMap const &map, bool is_global,
                                                       std::string const &scenario_file)
{
    std::vector<VariableFileEntry> entries;
    for (auto const &[index, var] : map.variables[is_global ? 1 : 0])
        entries.push_back({scenario_file, var.name, var.value});
    return entries;
}

// MapSelectClass_SetNextScenario_CustomMission (Hooks.Variables.cpp:119) with
// SkipMapSelect set: any local (then global) variable named
// "<Alternate Next Scenario>" with a positive value, or global index 1 positive,
// selects the alternate scenario; otherwise the normal next one. The name
// comparison is exact (strcmp).
inline std::string alternate_next_scenario(VariableMap const &map, std::string const &alt_next,
                                           std::string const &next)
{
    if (alt_next.empty()) return next;

    auto has_alternate = [](std::map<int, ExtendedVariable> const &variables) {
        for (auto const &[index, var] : variables)
            if (var.name == "<Alternate Next Scenario>" && var.value > 0) return true;
        return false;
    };

    bool success = has_alternate(map.variables[0]);
    if (!success && !map.variables[1].empty()) {
        success = has_alternate(map.variables[1]);
        if (!success) {
            auto it = map.variables[1].find(1);
            if (it != map.variables[1].end() && it->second.value > 0) success = true;
        }
    }
    return success ? alt_next : next;
}

// VariablesHandler + VariableOperationHandler (Ext/Script/Body.cpp:929): decode
// the action, resolve the source operand, apply the operation to the target
// variable. False when the target (or a variable source) does not exist or the
// operation is invalid; the caller still marks the step completed.
inline bool apply_script_variable(VariableMap &map, int action, int argument)
{
    ScriptVariableAction const decoded = script_variable_action(action);
    if (!decoded.valid) return false;

    int const target_index = script_argument_low(argument);
    int const source_index = script_argument_high(argument);

    int source_value = source_index;
    if (decoded.source != VariableSourceKind::number) {
        auto const &source_map = map.variables[decoded.source == VariableSourceKind::global ? 1 : 0];
        auto source = source_map.find(source_index);
        if (source == source_map.end()) return false;
        source_value = source->second.value;
    }

    auto &target_map = map.variables[decoded.target_global ? 1 : 0];
    auto target = target_map.find(target_index);
    if (target == target_map.end()) return false;

    int result = target->second.value;
    if (!variable_apply(decoded.operation, target->second.value, source_value, &result)) return false;
    target->second.value = result;
    return true;
}

// TEventExt::VariableCheck / VariableCheckBinary (Ext/TEvent/Body.cpp:168): a
// variable event hits when both operands exist and the comparison holds. The
// right operand is a plain number or a variable index, per the event group.
inline bool variable_event_hit(VariableMap const &map, int event, int left_index, int right_operand)
{
    VariableEventOperands operands;
    if (!variable_event_operands(event, &operands)) return false;

    auto const &left_map = map.variables[operands.left_global ? 1 : 0];
    auto left = left_map.find(left_index);
    if (left == left_map.end()) return false;

    int right_value = right_operand;
    if (operands.right_is_variable) {
        auto const &right_map = map.variables[operands.right_global ? 1 : 0];
        auto right = right_map.find(right_operand);
        if (right == right_map.end()) return false;
        right_value = right->second.value;
    }

    return variable_compare(variable_event_comparison(event), left->second.value, right_value);
}

}  // namespace yr_ext
