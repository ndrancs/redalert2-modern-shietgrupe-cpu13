// SPDX-License-Identifier: GPL-3.0-or-later
// The superweapon extensions (Phobos SWTypeExt, itself carrying Ares 0.A's
// superweapon keys): the per-type INI data, the weighted roll picker, the
// inhibitor/designator/launch-site checks, availability, LimboDelivery and
// LimboKill, the SW.Next and SW.Link chains, ShowTimer ordering and the
// UseWeeds charge.
//
// Engine anchors (vendor/ra2-decomp):
//   src/suprtype.cpp              SuperWeaponTypeClass::Read_INI
//   src/super.cpp:209             SuperClass::Grant (ShowTimers)
//   src/super.cpp:326             SuperClass::AI (charge / UseWeeds)
//   src/super.cpp:407             SuperClass::Anim_Stage (UseWeeds progress)
//   src/super.cpp:487             SuperClass::SetCharge (UseWeeds)
//   src/super.cpp:594             SuperClass::Launch (the launch dispatch)
// include/super.h and include/suprtype.h are the class layouts.
//
// Upstream (Phobos, pin 6878a49, GPL-3.0): src/Ext/SWType/Body.cpp,
// SWHelpers.cpp, FireSuperWeapon.cpp, Hooks.cpp and NewSWType/NewSWType.cpp.
// This header is the model only: pure C++ with no game headers, host-tested by
// tests/yr_swtype_test.cpp. The engine adapters (SuperClass::Launch, the
// sidebar tab index, the type INI read) stay with the shared seams.

#pragma once

#include <algorithm>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "yr_ext.hpp"

namespace yr_ext {

// ---- AffectedHouse flags ---------------------------------------------------
// Phobos src/Utilities/Enum.h:127 and EnumFunctions::CanTargetHouse
// (src/Utilities/EnumFunctions.cpp:5).
enum class AffectedHouse : unsigned char {
    None = 0x0,
    Owner = 0x1,
    Allies = 0x2,
    Enemies = 0x4,
    Neutral = 0x8,
    Team = Owner | Allies,
    NotAllies = Owner | Enemies,
    NotOwner = Allies | Enemies,
    All = Owner | Allies | Enemies | Neutral,
};

inline AffectedHouse operator|(AffectedHouse left, AffectedHouse right)
{
    return (AffectedHouse)((unsigned char)left | (unsigned char)right);
}
inline AffectedHouse operator&(AffectedHouse left, AffectedHouse right)
{
    return (AffectedHouse)((unsigned char)left & (unsigned char)right);
}
inline bool has_flag(AffectedHouse flags, AffectedHouse flag)
{
    return ((unsigned char)flags & (unsigned char)flag) != 0;
}

// A house list ("Owner, Allies, ...") as the enum's names are spelled in INI.
// Unknown names are ignored (Enum<T>::Parse does the same); an empty text is
// None. "<none>" resets a field to its default in the reader below, not here.
inline AffectedHouse parse_affected_house(std::string const &text)
{
    unsigned char value = 0;
    for (std::string const &name : split_names(text)) {
        if (same_name(name, "none")) value |= 0;
        else if (same_name(name, "owner") || same_name(name, "self")) value |= 0x1;
        else if (same_name(name, "allies") || same_name(name, "ally")) value |= 0x2;
        else if (same_name(name, "enemies") || same_name(name, "enemy")) value |= 0x4;
        else if (same_name(name, "neutral")) value |= 0x8;
        else if (same_name(name, "team")) value |= 0x3;
        else if (same_name(name, "notallies")) value |= 0x5;
        else if (same_name(name, "notowner")) value |= 0x6;
        else if (same_name(name, "all")) value |= 0xF;
    }
    return (AffectedHouse)value;
}

// One Valueable<AffectedHouse>::Read: absent (or "<none>") keeps the default.
inline void read_affected_house(IniSource const &ini, std::string const &section, std::string const &key,
                                AffectedHouse &value, AffectedHouse fallback)
{
    std::string text = ini.read(section, key);
    if (text.empty()) return;
    if (text == "<none>") {
        value = fallback;
        return;
    }
    value = parse_affected_house(text);
}

// EnumFunctions::CanTargetHouse: the owner's relation to the target decides
// which flag is consulted (Neutral wins over allied in the original's order).
inline bool can_target_house(AffectedHouse flags, bool same_house, bool target_neutral, bool allied)
{
    if (flags == AffectedHouse::All) return true;
    if (same_house) return has_flag(flags, AffectedHouse::Owner);
    if (target_neutral && has_flag(flags, AffectedHouse::Neutral)) return true;
    if (allied) return has_flag(flags, AffectedHouse::Allies);
    return has_flag(flags, AffectedHouse::Enemies);
}

// ---- house type lists ------------------------------------------------------
// CCINIClass::ReadHouseTypesList: country names become bits of their index
// (Ares src/ares_keys.cpp:127 read_houses; 32 houses at most).
inline unsigned house_mask(std::string const &text, std::vector<std::string> const &house_types)
{
    unsigned bits = 0;
    for (std::string const &name : split_names(text)) {
        for (size_t i = 0; i < house_types.size() && i < 32; ++i) {
            if (same_name(name, house_types[i])) {
                bits |= 1u << i;
                break;
            }
        }
    }
    return bits;
}

// ---- the per-type data -----------------------------------------------------
// Every field is one SWTypeExt key (Phobos src/Ext/SWType/Body.cpp:112-309),
// with the constructor's default (Body.h:128-216). Type-name values are kept as
// names; the host resolves them against its registries.
struct SWTypeExtData {
    std::string type_id;                       // Type= (NewSWType class name)

    int money_amount = 0;                      // Money.Amount
    std::string eva_impatient;                  // EVA.Impatient
    std::string eva_insufficient_funds;         // EVA.InsufficientFunds
    std::string eva_select_target;              // EVA.SelectTarget
    bool use_ai_targeting = false;              // SW.UseAITargeting
    bool auto_fire = false;                     // SW.AutoFire
    bool manual_fire = true;                    // SW.ManualFire
    bool show_cameo = true;                     // SW.ShowCameo
    bool unstoppable = false;                   // SW.Unstoppable
    bool allow_player = true;                   // SW.AllowPlayer
    std::vector<bool> allow_ai;                 // SW.AllowAI (1 or 3 entries)
    std::vector<std::string> inhibitors;        // SW.Inhibitors
    bool any_inhibitor = false;                 // SW.AnyInhibitor
    std::vector<std::string> designators;       // SW.Designators
    bool any_designator = false;                // SW.AnyDesignator
    double range_minimum = -1.0;                // SW.RangeMinimum
    double range_maximum = -1.0;                // SW.RangeMaximum

    std::string required_houses_text;           // SW.RequiredHouses (raw list)
    std::string forbidden_houses_text;          // SW.ForbiddenHouses (raw list)
    unsigned required_houses = 0xFFFFFFFFu;    // resolved mask (all houses)
    unsigned forbidden_houses = 0u;             // resolved mask
    std::vector<std::string> aux_buildings;     // SW.AuxBuildings
    std::vector<std::string> neg_buildings;     // SW.NegBuildings
    std::vector<std::string> aux_technos;       // SW.AuxTechnos
    std::vector<std::string> neg_technos;       // SW.NegTechnos
    int tech_level = 0;                        // SW.TechLevel
    bool initial_ready = false;                // SW.InitialReady
    std::string post_dependent;                // SW.PostDependent (SW type name)
    int max_count = -1;                        // SW.MaxCount
    int shots = -1;                            // SW.Shots

    std::string message_cannot_fire;           // Message.CannotFire
    std::string message_insufficient_funds;     // Message.InsufficientFunds
    std::string message_color;                 // Message.Color (scheme name)
    int message_color_scheme = -1;             // Message.Color when numeric
    bool message_firer_color = false;          // Message.FirerColor

    std::string ui_description;                // UIDescription
    int cameo_priority = 0;                    // CameoPriority
    std::vector<std::string> limbo_delivery_types;   // LimboDelivery.Types
    std::vector<int> limbo_delivery_ids;             // LimboDelivery.IDs
    std::vector<double> limbo_delivery_roll_chances; // LimboDelivery.RollChances
    std::vector<std::vector<int>> limbo_delivery_weights; // LimboDelivery.RandomWeightsN
    AffectedHouse limbo_kill_affects_house = AffectedHouse::Owner; // LimboKill.AffectsHouse
    std::vector<int> limbo_kill_ids;                  // LimboKill.IDs
    std::vector<int> limbo_kill_counts;               // LimboKill.Counts

    std::vector<std::string> sw_next;                 // SW.Next (SW type names)
    bool sw_next_real_launch = true;                  // SW.Next.RealLaunch
    bool sw_next_ignore_inhibitors = false;           // SW.Next.IgnoreInhibitors
    bool sw_next_ignore_designators = true;           // SW.Next.IgnoreDesignators
    std::vector<double> sw_next_roll_chances;         // SW.Next.RollChances
    std::vector<std::vector<int>> sw_next_weights;    // SW.Next.RandomWeightsN

    int show_timer_priority = 0;                      // ShowTimer.Priority
    bool show_timer_percentage = false;               // ShowTimer.Percentage
    bool show_timer_percentage_set = false;

    std::string detonate_warhead;                     // Detonate.Warhead
    std::string detonate_weapon;                      // Detonate.Weapon
    int detonate_damage = 0;                          // Detonate.Damage
    bool detonate_damage_set = false;
    bool detonate_warhead_full = true;                // Detonate.Warhead.Full
    bool detonate_at_firer = false;                   // Detonate.AtFirer
    bool show_designator_range = true;                // ShowDesignatorRange

    int tab_index = 1;                               // TabIndex (0..3)
    bool sidebar_allow = false;                       // SuperWeaponSidebar.Allow
    bool sidebar_allow_set = false;
    std::string sidebar_priority_houses_text;         // SuperWeaponSidebar.PriorityHouses
    unsigned sidebar_priority_houses = 0u;
    std::string sidebar_required_houses_text;         // SuperWeaponSidebar.RequiredHouses
    unsigned sidebar_required_houses = 0xFFFFFFFFu;
    int sidebar_significance = 0;                    // SuperWeaponSidebar.Significance
    std::string sidebar_palette;                      // SidebarPalette
    std::string sidebar_pcx;                          // SidebarPCX

    bool use_weeds = false;                            // UseWeeds
    int use_weeds_amount = -1;                         // UseWeeds.Amount (-1: Rules WeedCapacity)
    bool use_weeds_storage_timer = false;              // UseWeeds.StorageTimer
    double use_weeds_readiness_animation_percentage = 0.9; // UseWeeds.ReadinessAnimationPercentage

    int empulse_weapon_index = 0;                      // EMPulse.WeaponIndex
    bool empulse_suspend_others = false;               // EMPulse.SuspendOthers
    std::vector<std::string> empulse_cannons;         // EMPulse.Cannons
    bool empulse_target_self = false;                  // EMPulse.TargetSelf

    std::vector<std::string> sw_link;                  // SW.Link (SW type names)
    bool sw_link_grant = false;                        // SW.Link.Grant
    bool sw_link_ready = false;                        // SW.Link.Ready
    bool sw_link_reset = false;                        // SW.Link.Reset
    std::vector<double> sw_link_roll_chances;          // SW.Link.RollChances
    std::vector<std::vector<int>> sw_link_weights;     // SW.Link.RandomWeightsN
    std::string message_linked_sw_acquired;            // Message.LinkedSWAcquired
    std::string eva_linked_sw_acquired;                // EVA.LinkedSWAcquired
    std::string message_activated_owner;              // Message.Activated.Owner
    std::string message_activated_allies;             // Message.Activated.Allies
    std::string message_activated_enemies;            // Message.Activated.Enemies
    std::string eva_activated_owner;                  // EVA.Activated.Owner
    std::string eva_activated_allies;                 // EVA.Activated.Allies
    std::string eva_activated_enemies;                // EVA.Activated.Enemies
};

// Reads one superweapon type's extension section. Absent keys keep the
// defaults above (Phobos's Valueable reads).
inline void load_swtype_ext(IniSource const &ini, std::string const &section, SWTypeExtData &out)
{
    out = SWTypeExtData{};
    auto int_list = [](std::string const &text) {
        std::vector<int> values;
        for (std::string const &part : split_names(text)) values.push_back(parse_int(part, 0));
        return values;
    };
    auto fraction_list = [](std::string const &text) {
        std::vector<double> values;
        for (std::string const &part : split_names(text)) values.push_back(parse_fraction(part, 0.0));
        return values;
    };
    auto bool_list = [](std::string const &text) {
        std::vector<bool> values;
        for (std::string const &part : split_names(text)) values.push_back(parse_bool(part, true));
        return values;
    };
    auto read_bool = [&](char const *key, bool &value) {
        std::string text = ini.read(section, key);
        if (!text.empty() && text != "<none>") value = parse_bool(text, value);
    };
    auto read_int = [&](char const *key, int &value) {
        std::string text = ini.read(section, key);
        if (!text.empty() && text != "<none>") value = parse_int(text, value);
    };
    auto read_double = [&](char const *key, double &value) {
        std::string text = ini.read(section, key);
        if (!text.empty() && text != "<none>") value = parse_double(text, value);
    };
    auto read_string = [&](char const *key, std::string &value) {
        std::string text = ini.read(section, key);
        if (!text.empty() && text != "<none>") value = text;
    };
    auto read_nullable_bool = [&](char const *key, bool &value, bool &set) {
        std::string text = ini.read(section, key);
        if (text.empty() || text == "<none>") {
            set = false;
        } else {
            value = parse_bool(text, value);
            set = true;
        }
    };
    auto read_nullable_int = [&](char const *key, int &value, bool &set) {
        std::string text = ini.read(section, key);
        if (text.empty() || text == "<none>") {
            set = false;
        } else {
            value = parse_int(text, value);
            set = true;
        }
    };
    // The RandomWeightsN loop then the plain key (which replaces index 0).
    auto read_weights = [&](std::string const &base) {
        std::vector<std::vector<int>> rows;
        for (int n = 0;; ++n) {
            std::string row = ini.read(section, base + std::to_string(n));
            if (row.empty()) break;
            rows.push_back(int_list(row));
        }
        std::string plain = ini.read(section, base);
        if (!plain.empty()) {
            std::vector<int> values = int_list(plain);
            if (!rows.empty()) rows[0] = values;
            else rows.push_back(values);
        }
        return rows;
    };

    read_string("Type", out.type_id);
    read_int("Money.Amount", out.money_amount);
    read_string("EVA.Impatient", out.eva_impatient);
    read_string("EVA.InsufficientFunds", out.eva_insufficient_funds);
    read_string("EVA.SelectTarget", out.eva_select_target);
    read_bool("SW.UseAITargeting", out.use_ai_targeting);
    read_bool("SW.AutoFire", out.auto_fire);
    read_bool("SW.ManualFire", out.manual_fire);
    read_bool("SW.ShowCameo", out.show_cameo);
    read_bool("SW.Unstoppable", out.unstoppable);
    read_bool("SW.AllowPlayer", out.allow_player);
    out.allow_ai = bool_list(ini.read(section, "SW.AllowAI"));
    out.inhibitors = split_names(ini.read(section, "SW.Inhibitors"));
    read_bool("SW.AnyInhibitor", out.any_inhibitor);
    out.designators = split_names(ini.read(section, "SW.Designators"));
    read_bool("SW.AnyDesignator", out.any_designator);
    read_double("SW.RangeMinimum", out.range_minimum);
    read_double("SW.RangeMaximum", out.range_maximum);
    out.required_houses_text = ini.read(section, "SW.RequiredHouses");
    out.forbidden_houses_text = ini.read(section, "SW.ForbiddenHouses");
    out.aux_buildings = split_names(ini.read(section, "SW.AuxBuildings"));
    out.neg_buildings = split_names(ini.read(section, "SW.NegBuildings"));
    out.aux_technos = split_names(ini.read(section, "SW.AuxTechnos"));
    out.neg_technos = split_names(ini.read(section, "SW.NegTechnos"));
    read_int("SW.TechLevel", out.tech_level);
    read_bool("SW.InitialReady", out.initial_ready);
    read_string("SW.PostDependent", out.post_dependent);
    read_int("SW.MaxCount", out.max_count);
    read_int("SW.Shots", out.shots);

    read_string("Message.CannotFire", out.message_cannot_fire);
    read_string("Message.InsufficientFunds", out.message_insufficient_funds);
    read_string("Message.Color", out.message_color);
    out.message_color_scheme = parse_int(out.message_color, -1);
    read_bool("Message.FirerColor", out.message_firer_color);

    read_string("UIDescription", out.ui_description);
    read_int("CameoPriority", out.cameo_priority);
    out.limbo_delivery_types = split_names(ini.read(section, "LimboDelivery.Types"));
    out.limbo_delivery_ids = int_list(ini.read(section, "LimboDelivery.IDs"));
    out.limbo_delivery_roll_chances = fraction_list(ini.read(section, "LimboDelivery.RollChances"));
    out.limbo_delivery_weights = read_weights("LimboDelivery.RandomWeights");
    // LimboKill.Affected is the deprecated spelling; AffectsHouse wins when both are set.
    read_affected_house(ini, section, "LimboKill.Affected", out.limbo_kill_affects_house, AffectedHouse::Owner);
    read_affected_house(ini, section, "LimboKill.AffectsHouse", out.limbo_kill_affects_house, AffectedHouse::Owner);
    out.limbo_kill_ids = int_list(ini.read(section, "LimboKill.IDs"));
    out.limbo_kill_counts = int_list(ini.read(section, "LimboKill.Counts"));

    out.sw_next = split_names(ini.read(section, "SW.Next"));
    read_bool("SW.Next.RealLaunch", out.sw_next_real_launch);
    read_bool("SW.Next.IgnoreInhibitors", out.sw_next_ignore_inhibitors);
    read_bool("SW.Next.IgnoreDesignators", out.sw_next_ignore_designators);
    out.sw_next_roll_chances = fraction_list(ini.read(section, "SW.Next.RollChances"));
    out.sw_next_weights = read_weights("SW.Next.RandomWeights");

    read_int("ShowTimer.Priority", out.show_timer_priority);
    read_nullable_bool("ShowTimer.Percentage", out.show_timer_percentage, out.show_timer_percentage_set);

    read_string("Detonate.Warhead", out.detonate_warhead);
    read_string("Detonate.Weapon", out.detonate_weapon);
    read_nullable_int("Detonate.Damage", out.detonate_damage, out.detonate_damage_set);
    read_bool("Detonate.Warhead.Full", out.detonate_warhead_full);
    read_bool("Detonate.AtFirer", out.detonate_at_firer);

    read_bool("ShowDesignatorRange", out.show_designator_range);
    read_int("TabIndex", out.tab_index);
    read_nullable_bool("SuperWeaponSidebar.Allow", out.sidebar_allow, out.sidebar_allow_set);
    out.sidebar_priority_houses_text = ini.read(section, "SuperWeaponSidebar.PriorityHouses");
    out.sidebar_required_houses_text = ini.read(section, "SuperWeaponSidebar.RequiredHouses");
    read_int("SuperWeaponSidebar.Significance", out.sidebar_significance);
    read_string("SidebarPalette", out.sidebar_palette);
    read_string("SidebarPCX", out.sidebar_pcx);

    read_bool("UseWeeds", out.use_weeds);
    read_int("UseWeeds.Amount", out.use_weeds_amount);
    read_bool("UseWeeds.StorageTimer", out.use_weeds_storage_timer);
    read_double("UseWeeds.ReadinessAnimationPercentage", out.use_weeds_readiness_animation_percentage);

    read_int("EMPulse.WeaponIndex", out.empulse_weapon_index);
    read_bool("EMPulse.SuspendOthers", out.empulse_suspend_others);
    out.empulse_cannons = split_names(ini.read(section, "EMPulse.Cannons"));
    read_bool("EMPulse.TargetSelf", out.empulse_target_self);

    out.sw_link = split_names(ini.read(section, "SW.Link"));
    read_bool("SW.Link.Grant", out.sw_link_grant);
    read_bool("SW.Link.Ready", out.sw_link_ready);
    read_bool("SW.Link.Reset", out.sw_link_reset);
    out.sw_link_roll_chances = fraction_list(ini.read(section, "SW.Link.RollChances"));
    out.sw_link_weights = read_weights("SW.Link.RandomWeights");
    read_string("Message.LinkedSWAcquired", out.message_linked_sw_acquired);
    read_string("EVA.LinkedSWAcquired", out.eva_linked_sw_acquired);
    read_string("Message.Activated.Owner", out.message_activated_owner);
    read_string("Message.Activated.Allies", out.message_activated_allies);
    read_string("Message.Activated.Enemies", out.message_activated_enemies);
    read_string("EVA.Activated.Owner", out.eva_activated_owner);
    read_string("EVA.Activated.Allies", out.eva_activated_allies);
    read_string("EVA.Activated.Enemies", out.eva_activated_enemies);
}

// Resolves the four house-list masks once the house type array is known
// (CCINIClass::ReadHouseTypesList semantics).
inline void resolve_swtype_house_lists(SWTypeExtData &data, std::vector<std::string> const &house_types)
{
    if (!data.required_houses_text.empty())
        data.required_houses = house_mask(data.required_houses_text, house_types);
    if (!data.forbidden_houses_text.empty())
        data.forbidden_houses = house_mask(data.forbidden_houses_text, house_types);
    if (!data.sidebar_priority_houses_text.empty())
        data.sidebar_priority_houses = house_mask(data.sidebar_priority_houses_text, house_types);
    if (!data.sidebar_required_houses_text.empty())
        data.sidebar_required_houses = house_mask(data.sidebar_required_houses_text, house_types);
}

// ---- the NewSWType registry ------------------------------------------------
// Phobos src/Ext/SWType/NewSWType/NewSWType.cpp: a registered class gets a
// negative index (Ares owns the positive ones); Type= looks it up by name.
class NewSWTypeRegistry {
public:
    int add(std::string const &type_id)
    {
        ids_.push_back(type_id);
        return -((int)ids_.size() + 1);
    }
    int find(std::string const &type_id) const
    {
        for (size_t i = 0; i < ids_.size(); ++i)
            if (same_name(ids_[i], type_id)) return -((int)i + 2);
        return -1;
    }
    std::string const *at_index(int index) const
    {
        size_t i = (size_t)(-index - 2);
        return index < -1 && i < ids_.size() ? &ids_[i] : nullptr;
    }
    size_t size() const { return ids_.size(); }
    void clear() { ids_.clear(); }

private:
    std::vector<std::string> ids_;
};

// ---- weighted rolls --------------------------------------------------------
// GeneralUtils::ChooseOneWeighted (src/Utilities/GeneralUtils.cpp:108): the
// weights are summed as floats and the first running sum the dice falls under
// wins; no entry (or a zero sum) gives -1.
inline int choose_one_weighted(double dice, std::vector<int> const &weights)
{
    float sum = 0.0f;
    float sum2 = 0.0f;
    for (int weight : weights) sum += (float)weight;
    for (size_t i = 0; i < weights.size(); ++i) {
        sum2 += (float)weights[i];
        if (dice < (double)(sum2 / sum)) return (int)i;
    }
    return -1;
}

// SWTypeExt::WeightedRollsHandler (SWHelpers.cpp:6). Without RollChances one
// roll is made; with them roll i is skipped when the dice exceeds chance i.
// Each roll picks from weights[min(i, last)] and is dropped when the picked
// index is past `size`. `dice` supplies the engine's RandomDouble values in
// order (the caller draws one per roll).
inline std::vector<int> weighted_rolls(std::vector<double> const &roll_chances,
                                       std::vector<std::vector<int>> const &weights, size_t size,
                                       std::vector<double> const &dice)
{
    std::vector<int> indices;
    if (weights.empty()) return indices;
    bool roll_once = roll_chances.empty();
    size_t rolls = roll_once ? 1 : roll_chances.size();
    indices.reserve(rolls);
    for (size_t i = 0; i < rolls; ++i) {
        double roll = i < dice.size() ? dice[i] : 0.0;
        if (!roll_once && roll > roll_chances[i]) continue;
        size_t j = std::min(weights.size() - 1, i);
        int index = choose_one_weighted(roll, weights[j]);
        if (index >= 0 && (size_t)index < size) indices.push_back(index);
    }
    return indices;
}

// ---- cells and ranges ------------------------------------------------------
struct Cell {
    int x = 0;
    int y = 0;
};

// CellStruct::DistanceFromSquared (the engine's cell units).
inline int cell_distance_squared(Cell const &a, Cell const &b)
{
    int dx = a.x - b.x;
    int dy = a.y - b.y;
    return dx * dx + dy * dy;
}

inline bool cell_in_range(Cell const &cell, Cell const &center, double range)
{
    return (double)cell_distance_squared(cell, center) <= range * range;
}

// ---- inhibitors and designators -------------------------------------------
// One techno as the checks see it. The house relations are computed by the
// caller from the engine (IsAlliedWith is more than an index comparison).
struct TechnoPresence {
    bool is_alive = false;
    int health = 0;
    bool in_limbo = false;
    bool deactivated = false;
    bool same_house = false;          // pTechno->Owner == pOwner
    bool allied_with_owner = false;   // pOwner->IsAlliedWith(pTechno)
    bool is_building = false;
    bool power_online = true;
    Cell center{};
};

// One TechnoType's live objects plus the resolved range (InhibitorRange or
// DesignatorRange, defaulting to the type's Sight; 0 disables the type).
struct SWTechnoGroup {
    int range = 0;
    std::vector<TechnoPresence> technos;
};

// SWHelpers.cpp:46: an enemy, alive, on-map, active techno; a powerless
// building does not count.
inline bool is_inhibitor_eligible(TechnoPresence const &techno)
{
    if (!(techno.is_alive && techno.health > 0 && !techno.in_limbo && !techno.deactivated)) return false;
    if (techno.allied_with_owner) return false;
    if (techno.is_building && !techno.power_online) return false;
    return true;
}

// SWHelpers.cpp:65: an eligible inhibitor within `range` cells of the target.
inline bool is_inhibitor_eligible_in_range(TechnoPresence const &techno, Cell const &coords, double range)
{
    return is_inhibitor_eligible(techno) && cell_in_range(coords, techno.center, range);
}

// SWHelpers.cpp:79: Phobos returns from the first type with a non-zero range
// (std::any_of on that type alone), so a nearer type with no object stops the
// search. `groups` is the listed types, or every type when SW.AnyInhibitor.
inline bool has_inhibitor(std::vector<SWTechnoGroup> const &groups, Cell const &coords)
{
    for (SWTechnoGroup const &group : groups) {
        if (group.range != 0) {
            return std::any_of(group.technos.begin(), group.technos.end(), [&](TechnoPresence const &techno) {
                return is_inhibitor_eligible_in_range(techno, coords, (double)group.range);
            });
        }
    }
    return false;
}

// SWHelpers.cpp:116: an owned, alive, on-map, active techno.
inline bool is_designator_eligible(TechnoPresence const &techno)
{
    return techno.same_house && techno.is_alive && techno.health > 0 && !techno.in_limbo && !techno.deactivated;
}

inline bool is_designator_eligible_in_range(TechnoPresence const &techno, Cell const &coords, double range)
{
    return is_designator_eligible(techno) && cell_in_range(coords, techno.center, range);
}

// SWHelpers.cpp:138: same early return per type as has_inhibitor; with no
// designator configured at all the answer is true (nothing restricts it).
inline bool has_designator(std::vector<SWTechnoGroup> const &groups, Cell const &coords)
{
    for (SWTechnoGroup const &group : groups) {
        if (group.range != 0) {
            return std::any_of(group.technos.begin(), group.technos.end(), [&](TechnoPresence const &techno) {
                return is_designator_eligible_in_range(techno, coords, (double)group.range);
            });
        }
    }
    return true;
}

// ---- launch sites ---------------------------------------------------------
// SWHelpers.cpp:196: a live, powered building that has this superweapon.
inline bool is_launch_site(bool is_alive, int health, bool in_limbo, bool power_online, bool has_super_weapon)
{
    return is_alive && health > 0 && !in_limbo && power_online && has_super_weapon;
}

// SWHelpers.cpp:174: a negative range passes; otherwise the squared cell
// distance has to be inside [minimum, maximum].
inline bool is_launch_site_eligible(double min_range, double max_range, Cell const &target,
                                    Cell const &site, bool ignore_range)
{
    if (ignore_range) return true;
    double distance = (double)cell_distance_squared(target, site);
    return (min_range < 0.0 || distance >= min_range * min_range) &&
           (max_range < 0.0 || distance <= max_range * max_range);
}

// ---- availability ---------------------------------------------------------
// What the house contributes to SWTypeExt::IsAvailable (SWHelpers.cpp:212).
struct SWAvailability {
    int tech_level = 0;
    int shots_used = 0;
    bool controlled_by_human = false;
    int ai_difficulty = -1;   // GetAIDifficultyIndex, the SW.AllowAI index
    int house_type_index = 0; // HouseTypeClass::ArrayIndex
};

// `base_aux_building` is the engine's SuperWeaponTypeClass::AuxBuilding name
// (checked before the SW.AuxBuildings list). `is_present` answers whether the
// house owns one of a type (buildings count upgrades and limbo, as the host's
// HouseExt::CountOwnedPresentAndLimboed does).
template <typename IsPresent>
bool sw_is_available(SWTypeExtData const &data, SWAvailability const &house,
                     std::string const &base_aux_building, IsPresent is_present)
{
    if (house.tech_level < data.tech_level) return false;
    if (data.shots >= 0 && house.shots_used >= data.shots) return false;

    if (house.controlled_by_human) {
        if (!data.allow_player) return false;
    } else if (data.allow_ai.size() == 1) {
        if (!data.allow_ai[0]) return false;
    } else if (data.allow_ai.size() == 3) {
        int index = house.ai_difficulty;
        if (index >= 0 && index < 3 && !data.allow_ai[(size_t)index]) return false;
    }

    unsigned owner_bit = house.house_type_index >= 0 && house.house_type_index < 32
                             ? 1u << house.house_type_index
                             : 0u;
    if (!(data.required_houses & owner_bit) || (data.forbidden_houses & owner_bit)) return false;

    if (!base_aux_building.empty() && !is_present(base_aux_building)) return false;

    auto none_present = [&](std::vector<std::string> const &list) {
        return !list.empty() && std::none_of(list.begin(), list.end(), is_present);
    };
    auto any_present = [&](std::vector<std::string> const &list) {
        return std::any_of(list.begin(), list.end(), is_present);
    };

    if (none_present(data.aux_buildings)) return false;
    if (any_present(data.neg_buildings)) return false;
    if (none_present(data.aux_technos)) return false;
    if (any_present(data.neg_technos)) return false;
    return true;
}

// ---- LimboKill ------------------------------------------------------------
// One limbo-delivered building (BuildingExt::LimboID and its owner).
struct LimboBuilding {
    int house = 0;
    int limbo_id = -1;
};

// SWTypeExt::ApplyLimboKill (FireSuperWeapon.cpp:205): for each allowed house
// in order, each distinct ID takes up to its Count (unbounded when absent) of
// that house's buildings with the matching LimboID. Returns their indices in
// the input list, in kill order.
inline std::vector<size_t> limbo_kill_select(std::vector<LimboBuilding> const &buildings,
                                             std::vector<int> const &ids, std::vector<int> const &counts,
                                             std::vector<bool> const &house_allowed)
{
    std::vector<size_t> selected;
    for (size_t house = 0; house < house_allowed.size(); ++house) {
        if (!house_allowed[house]) continue;

        std::vector<size_t> owned;
        for (size_t i = 0; i < buildings.size(); ++i)
            if (buildings[i].house == (int)house) owned.push_back(i);
        if (owned.empty()) continue;

        std::vector<int> removed_ids;
        for (size_t index = 0; index < ids.size(); ++index) {
            int id = ids[index];
            if (std::find(removed_ids.begin(), removed_ids.end(), id) != removed_ids.end()) continue;

            int max_count = index < counts.size() ? counts[index] : std::numeric_limits<int>::max();
            int taken = 0;
            for (size_t building : owned) {
                if (taken >= max_count) break;
                if (buildings[building].limbo_id != id) continue;
                if (std::find(selected.begin(), selected.end(), building) != selected.end()) continue;
                selected.push_back(building);
                ++taken;
            }
            removed_ids.push_back(id);
        }
    }
    return selected;
}

// ---- SW.Next --------------------------------------------------------------
// The next superweapon's state when the parent fires (FireSuperWeapon.cpp:305).
struct SWNextTarget {
    bool present = false;
    bool ready = false;
    bool suspended = false;
    bool can_afford = true;       // HouseClass::CanTransactMoney(Money.Amount)
    bool has_inhibitor = false;
    bool has_designator = true;
};

struct SWNextLaunch {
    bool launch = false;
    bool restore_timer = false;   // SW.Next.RealLaunch=no: launch, then put the timer back
};

inline SWNextLaunch sw_next_launch(SWTypeExtData const &data, SWNextTarget const &target)
{
    SWNextLaunch out;
    if (!data.sw_next_real_launch ||
        (target.present && target.ready && !target.suspended && target.can_afford)) {
        if ((data.sw_next_ignore_inhibitors || !target.has_inhibitor) &&
            (data.sw_next_ignore_designators || target.has_designator)) {
            out.launch = true;
            out.restore_timer = !data.sw_next_real_launch;
        }
    }
    return out;
}

// ---- SW.Link --------------------------------------------------------------
// The linked superweapon's state; `grant_charged` is what SuperClass::Grant
// returns (its IsReady animation result, not "the grant happened").
struct SWLinkTarget {
    bool present = false;
    bool initial_ready = false;
    bool grant_charged = true;
};

struct SWLinkResult {
    bool granted = false;   // newly granted and Grant() returned true
    bool reset = false;
    bool ready = false;
    bool active = false;    // Phobos's isActive
};

// SWTypeExt::ApplyLinkedSW (FireSuperWeapon.cpp:408).
inline SWLinkResult sw_link_apply(SWTypeExtData const &data, SWLinkTarget const &target)
{
    SWLinkResult out;
    bool newly_present = data.sw_link_grant && !target.present;
    out.granted = newly_present && target.grant_charged;
    out.active = out.granted;

    bool present = target.present || newly_present;
    if (present) {
        if (data.sw_link_reset) {
            out.reset = true;
            out.active = true;
        } else if (data.sw_link_ready || (out.granted && target.initial_ready)) {
            out.ready = true;
            out.active = true;
        } else if (out.granted) {
            out.reset = true;
        }
    }
    return out;
}

// ---- ShowTimer ------------------------------------------------------------
// The Grant hook sorts the timer list by ShowTimer.Priority, descending
// (Hooks.cpp:35). std::sort is not stable, exactly like the original.
inline bool show_timer_before(int left_priority, int right_priority)
{
    return left_priority > right_priority;
}

// ---- UseWeeds -------------------------------------------------------------
enum class UseWeedsAnim {
    Engine,     // not a UseWeeds super: run the engine's Anim_Stage
    Ready,      // IsReady: the ready frame
    Progress,   // the weed storage percentage as the stage
    NotReady,   // the not-ready frame
};

struct UseWeedsAnimResult {
    UseWeedsAnim action = UseWeedsAnim::Engine;
    int progress = 0;
};

// Hooks.cpp:109: owned weeds * 54 / capacity, clamped at 54 (the animation's
// stage count). A capacity <= 0 would divide by zero upstream; it reads as 0.
inline int use_weeds_progress(double total_amount, int amount)
{
    constexpr int max_counter_frames = 54;
    if (amount <= 0) return 0;
    int progress = (int)(total_amount * max_counter_frames / amount);
    return progress > max_counter_frames ? max_counter_frames : progress;
}

inline UseWeedsAnimResult use_weeds_anim(SWTypeExtData const &data, bool is_ready, double total_amount)
{
    UseWeedsAnimResult out;
    if (!data.use_weeds) return out;
    if (is_ready) {
        out.action = UseWeedsAnim::Ready;
    } else if (data.use_weeds_storage_timer) {
        out.action = UseWeedsAnim::Progress;
        out.progress = use_weeds_progress(total_amount, data.use_weeds_amount);
    } else {
        out.action = UseWeedsAnim::NotReady;
    }
    return out;
}

// The three charge timers of Hooks.cpp:148: ready (0), nearly there (15) and
// not ready (915 - just over the animation's 60-second activation window).
struct UseWeedsTick {
    bool active = false;
    bool consume = false;   // the storage paid for the charge and is removed
    int timer = 0;
};

inline UseWeedsTick use_weeds_tick(SWTypeExtData const &data, double total_amount)
{
    constexpr int timer_ready = 0;
    constexpr int timer_almost_ready = 15;
    constexpr int timer_not_ready = 915;

    UseWeedsTick out;
    if (!data.use_weeds || data.use_weeds_amount <= 0) return out;
    out.active = true;
    if (total_amount >= data.use_weeds_amount) {
        out.consume = true;
        out.timer = timer_ready;
    } else if (total_amount >= data.use_weeds_readiness_animation_percentage * data.use_weeds_amount) {
        out.timer = timer_almost_ready;
    } else {
        out.timer = timer_not_ready;
    }
    return out;
}

// ---- messages -------------------------------------------------------------
enum class SWAudience { Owner, Allies, Enemies };

// Which of the three Message.Activated/EVA.Activated keys applies.
inline SWAudience sw_audience(bool controlled_by_current_player, bool allied_with_current_player)
{
    if (controlled_by_current_player) return SWAudience::Owner;
    return allied_with_current_player ? SWAudience::Allies : SWAudience::Enemies;
}

// SWTypeExt::PrintMessage's colour choice (SWHelpers.cpp:350): firer colour,
// else the explicit scheme, else the current player's, else Gold.
inline int message_color(bool firer_color, int scheme_index, int firer_color_index,
                         int current_player_color, bool has_current_player, int gold)
{
    if (firer_color) return firer_color_index >= 0 ? firer_color_index : gold;
    if (scheme_index > -1) return scheme_index;
    return has_current_player ? current_player_color : gold;
}

// Detonate.Damage.Get(fallback): the weapon's damage or 0 for a warhead.
inline int detonate_damage(SWTypeExtData const &data, int fallback)
{
    return data.detonate_damage_set ? data.detonate_damage : fallback;
}

// ---- EMPulse --------------------------------------------------------------
struct EMPulseRange {
    double minimum = 0.0;
    double maximum = 0.0;
};

// SWHelpers.cpp:324: TargetSelf ignores the range entirely; a real building's
// weapon range is the default, converted from leptons to cells.
inline EMPulseRange empulse_cannon_range(bool target_self, bool has_building, bool has_weapon,
                                         double weapon_range, double weapon_min_range,
                                         double sw_min, double sw_max, double leptons_per_cell)
{
    EMPulseRange out;
    if (target_self) {
        out.minimum = -1.0;
        out.maximum = -1.0;
        return out;
    }
    if (!has_building) return out;
    if (has_weapon) {
        out.maximum = sw_max < 0.0 ? weapon_range / leptons_per_cell : sw_max;
        out.minimum = sw_min < 0.0 ? weapon_min_range / leptons_per_cell : sw_min;
        return out;
    }
    out.minimum = sw_min;
    out.maximum = sw_max;
    return out;
}

// SWHelpers.cpp:286: a listed cannon, or the engine's EMPulseCannon buildings
// that are launch sites for this superweapon; both need a live, powered one.
inline bool empulse_cannon_eligible(bool listed, bool is_alive, int health, bool in_limbo,
                                    bool power_online, bool type_empulse_cannon, bool is_launch_site)
{
    if (listed && is_alive && health > 0 && !in_limbo && power_online) return true;
    if (type_empulse_cannon && is_launch_site) return true;
    return false;
}

// HandleEMPulseLaunch's assignment loop: it stops at i + 1 == count, so a
// non-positive SW.MaxCount (0 included, a quirk of the upstream loop) assigns
// every eligible cannon and a positive one caps the list.
inline size_t empulse_assign_count(size_t candidates, int max_count)
{
    if (max_count <= 0) return candidates;
    return candidates < (size_t)max_count ? candidates : (size_t)max_count;
}

// HandleEMPulseLaunch's suspension test between this super and another EMPulse
// one: with both cannon lists empty it suspends; otherwise it suspends when the
// lists share an item (an empty first list never matches, as upstream's
// find_first_of compares against the first range's end).
inline bool empulse_should_suspend(std::vector<std::string> const &this_cannons,
                                  std::vector<std::string> const &other_cannons)
{
    if (this_cannons.empty() && other_cannons.empty()) return true;
    for (std::string const &name : this_cannons)
        for (std::string const &other : other_cannons)
            if (same_name(name, other)) return true;
    return false;
}

// ---- FireSuperWeaponExt ----------------------------------------------------
// The effects FireSuperWeapon.cpp runs, in order, for the data this extension
// owns (the type conversion is another subsystem's effect and is passed in).
enum class SWFireStep {
    limbo_delivery, limbo_kill, detonation, sw_next, type_conversion,
    sw_link, empulse, activated_message, activated_eva
};

inline std::vector<SWFireStep> sw_fire_steps(SWTypeExtData const &data, bool empulse_type,
                                             bool has_conversion)
{
    std::vector<SWFireStep> steps;
    if (!data.limbo_delivery_types.empty()) steps.push_back(SWFireStep::limbo_delivery);
    if (!data.limbo_kill_ids.empty()) steps.push_back(SWFireStep::limbo_kill);
    if (!data.detonate_warhead.empty() || !data.detonate_weapon.empty())
        steps.push_back(SWFireStep::detonation);
    if (!data.sw_next.empty()) steps.push_back(SWFireStep::sw_next);
    if (has_conversion) steps.push_back(SWFireStep::type_conversion);
    if (!data.sw_link.empty()) steps.push_back(SWFireStep::sw_link);
    // Ares' Type=EMPulse is index 28; TargetSelf hands the launch to the engine.
    if (empulse_type && !data.empulse_target_self) steps.push_back(SWFireStep::empulse);
    if (!data.message_activated_owner.empty() || !data.message_activated_allies.empty()
        || !data.message_activated_enemies.empty())
        steps.push_back(SWFireStep::activated_message);
    if (!data.eva_activated_owner.empty() || !data.eva_activated_allies.empty()
        || !data.eva_activated_enemies.empty())
        steps.push_back(SWFireStep::activated_eva);
    return steps;
}

// ApplyLimboDelivery: each selected type index creates one building. The ID is
// the one at that index when the list is long enough, else the last ID seen
// (upstream keeps `id` across the loop, starting at -1). Without RandomWeights
// every type is selected in order.
struct LimboDelivery {
    size_t type_index = 0;
    int id = -1;
};

inline std::vector<LimboDelivery> limbo_delivery_plan(size_t type_count,
                                                      std::vector<int> const &ids,
                                                      std::vector<int> const &selected)
{
    std::vector<LimboDelivery> plan;
    int id = -1;
    for (int const index : selected) {
        if (index < 0 || (size_t)index >= type_count) continue;
        if ((size_t)index < ids.size()) id = ids[index];
        plan.push_back({(size_t)index, id});
    }
    return plan;
}

// The no-randomness mode: every type, in order.
inline std::vector<int> limbo_delivery_all(size_t type_count)
{
    std::vector<int> selected;
    for (size_t i = 0; i < type_count; ++i) selected.push_back((int)i);
    return selected;
}

// ApplyDetonation's coordinate: the firing launch site's centre when
// Detonate.AtFirer is set (the empty coordinate when no site was found), else
// the target cell's own coordinate.
inline Cell detonate_target_cell(bool at_firer, bool firer_found, Cell target, Cell firer)
{
    if (!at_firer) return target;
    return firer_found ? firer : Cell{0, 0};
}

}  // namespace yr_ext
