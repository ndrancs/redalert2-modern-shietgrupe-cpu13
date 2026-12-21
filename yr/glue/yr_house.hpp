// SPDX-License-Identifier: GPL-3.0-or-later
// House / production / tech-tree policy models ported from Phobos:
//   src/Ext/House (Body.cpp, Hooks.cpp), src/Ext/BuildingType (Body.cpp,
//   Power.cpp, Hooks.cpp, Hooks.Placing.cpp), src/Ext/HouseType,
//   src/Misc/Hooks.Crates.cpp.
// These are the parts whose logic is independent of the engine classes: they
// take plain counts, names and numbers and return the decision Phobos makes.
// The engine adapter (host side table + glue) feeds them real
// BuildingTypeClass/HouseClass data; nothing here touches game headers.
// Pure C++ (no game headers), host-tested by tests/yr_house_test.cpp.
//
// Where a model deliberately mirrors Phobos, the upstream function is named.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace yr_ext {

// ---------------------------------------------------------------------------
// Factory plants (BuildingType: FactoryPlant.AllowTypes / DisallowTypes /
// MaxCount, TechnoType: FactoryPlant.Multiplier).
// Phobos: BuildingTypeExt::LoadFromINIFile, HouseExt::GetRestrictedFactoryPlantMult.

enum class ProductionCategory { Infantry, Vehicle, Aircraft, Naval, Building, Defense };

// One building type that acts as a factory plant.
struct FactoryPlantEntry {
    int type_index = 0;            // BuildingTypeClass::ArrayIndex (identity for MaxCount)
    int max_count = -1;           // FactoryPlant.MaxCount, -1: unlimited
    std::vector<std::string> allow_types;    // empty: every type
    std::vector<std::string> disallow_types;
    // The engine's own cost bonus for this plant, one per category:
    // InfantryCostBonus, UnitsCostBonus, AircraftCostBonus, BuildingsCostBonus,
    // DefensesCostBonus (Naval uses the unit bonus).
    double cost_bonus[6] = {1.0, 1.0, 1.0, 1.0, 1.0, 1.0};
};

namespace detail {
inline bool contains(std::vector<std::string> const &list, std::string const &value)
{
    return std::find(list.begin(), list.end(), value) != list.end();
}
}  // namespace detail

inline int production_category_index(ProductionCategory category)
{
    switch (category) {
    case ProductionCategory::Infantry: return 0;
    case ProductionCategory::Vehicle: return 1;
    case ProductionCategory::Aircraft: return 2;
    case ProductionCategory::Building: return 3;
    case ProductionCategory::Defense: return 4;
    case ProductionCategory::Naval: return 1;
    }
    return 1;
}

// The effective cost multiplier of all applicable factory plants:
// Phobos multiplies the plants' bonuses and then blends the result towards 1
// by the produced type's own FactoryPlant.Multiplier:
//   1 - (1 - product) * type_multiplier
// A plant with AllowTypes set must list the type; one with DisallowTypes
// must not. At most max_count plants of one building type count.
inline double factory_plant_multiplier(std::vector<FactoryPlantEntry> const &plants,
                                       ProductionCategory category,
                                       std::string const &type,
                                       double type_multiplier)
{
    double product = 1.0;
    std::map<int, int> counted;
    int const index = production_category_index(category);

    for (FactoryPlantEntry const &plant : plants) {
        int const max = plant.max_count;
        if (max > -1 && counted[plant.type_index] >= max) continue;
        if (!plant.allow_types.empty() && !detail::contains(plant.allow_types, type)) continue;
        if (!plant.disallow_types.empty() && detail::contains(plant.disallow_types, type)) continue;

        ++counted[plant.type_index];
        product *= plant.cost_bonus[index];
    }

    return 1.0 - ((1.0 - product) * type_multiplier);
}

// ---------------------------------------------------------------------------
// Academies (BuildingType: Academy.<Category>Veterancy, Academy.Country.Types.N,
// Academy.Country.Ignore.N; HouseType: Academy.AllowCountryFilter).
// Phobos: BuildingTypeExt::ApplyAcademy.

struct AcademyEntry {
    std::vector<std::string> allow_types;    // per-country white list, empty: all
    std::vector<std::string> ignore_types;   // per-country black list
    double infantry_veterancy = 0.0;
    double vehicle_veterancy = 0.0;
    double aircraft_veterancy = 0.0;
    double building_veterancy = 0.0;
};

// The produced techno's veterancy after the academies: the strongest matching
// academy bonus replaces the origin value, never lowers it, and is capped by
// RulesClass::VeteranCap. Naval vehicles use the vehicle bonus; defenses the
// building bonus. country_filter is HouseType's Academy.AllowCountryFilter.
inline double academy_veterancy(std::vector<AcademyEntry> const &academies,
                                ProductionCategory category,
                                std::string const &type,
                                double origin_veterancy,
                                double veteran_cap,
                                bool country_filter)
{
    if (!country_filter) return origin_veterancy;

    double maximum = 0.0;

    for (AcademyEntry const &academy : academies) {
        bool const can_affect =
            (academy.allow_types.empty() || detail::contains(academy.allow_types, type)) &&
            !detail::contains(academy.ignore_types, type);
        if (!can_affect) continue;

        double bonus = 0.0;
        switch (category) {
        case ProductionCategory::Infantry: bonus = academy.infantry_veterancy; break;
        case ProductionCategory::Vehicle:
        case ProductionCategory::Naval: bonus = academy.vehicle_veterancy; break;
        case ProductionCategory::Aircraft: bonus = academy.aircraft_veterancy; break;
        case ProductionCategory::Building:
        case ProductionCategory::Defense: bonus = academy.building_veterancy; break;
        }

        if (maximum < bonus) maximum = bonus;
    }

    double value = origin_veterancy;
    if (maximum > value) value = std::min(maximum, veteran_cap);
    return value;
}

// ---------------------------------------------------------------------------
// Power plant enhancers (BuildingType: PowerPlantEnhancer.AffectTypes / Range /
// Amount / Factor / MaxCount).
// Phobos: ApplyPowerEnhancers in src/Ext/BuildingType/Power.cpp.

struct PowerEnhancerEntry {
    int type_index = 0;          // identity for MaxCount
    bool active = true;          // TechnoExt::IsActive && HasPower
    std::vector<std::string> affect_types;
    int range = 0;               // leptons, 0: no range check
    int distance = -1;           // distance from the enhancer to the plant
    int amount = 0;
    double factor = 1.0;
    int max_count = -1;          // 0 or -1: unlimited in Phobos
};

struct PowerEnhancement {
    long long output = 0;
    long long amount = 0;
};

inline PowerEnhancement enhance_power(std::vector<PowerEnhancerEntry> const &enhancers,
                                      std::string const &type,
                                      long long output)
{
    long long amount = 0;
    double factor = 1.0;
    std::map<int, int> applied;

    for (PowerEnhancerEntry const &enhancer : enhancers) {
        if (!enhancer.active) continue;
        if (!detail::contains(enhancer.affect_types, type)) continue;

        int const range = enhancer.range;
        if (range > 0 && (enhancer.distance < 0 || enhancer.distance > range)) continue;

        int const max = enhancer.max_count;
        if (max > 0 && applied[enhancer.type_index] >= max) continue;

        factor *= enhancer.factor;
        amount += enhancer.amount;
        ++applied[enhancer.type_index];
    }

    return PowerEnhancement{
        static_cast<long long>(std::llround(static_cast<double>(output) * factor)), amount};
}

// Power output scaled by a building's health (BuildingType:
// PowerPlant.DamageFactor). Phobos CalculatePowerOutput in
// src/Ext/BuildingType/Power.cpp: factor 1 keeps the vanilla linear scaling,
// any other factor blends damage in, and a negative scale never returns
// negative output. The enhancer Amount is added afterwards, unscaled.
inline long long damage_scaled_power(long long power, double health, double factor)
{
    double result = static_cast<double>(power);

    if (factor == 1.0) {
        result = result * health;
    } else if (factor != 0.0) {
        double const scale = 1.0 - factor + factor * health;
        result = result * scale;
        if (scale < 0.0 && result < 0.0) result = 0.0;
    }

    return static_cast<long long>(result);
}

// ---------------------------------------------------------------------------
// Multiple-factory bonus (BuildingType: ExcludeFromMultipleFactoryBonus).
// Phobos: HouseExt::GetFactoryCountWithoutNonMFB / UpdateNonMFBFactoryCounts.

enum class FactoryKind { Airpad, Barracks, WarFactory, NavalShipyard, ConstructionYard };

struct FactoryCounts {
    int airpads = 0;
    int barracks = 0;
    int war_factories = 0;
    int shipyards = 0;
    int con_yards = 0;
    // The same buildings marked ExcludeFromMultipleFactoryBonus.
    int non_mfb_airpads = 0;
    int non_mfb_barracks = 0;
    int non_mfb_war_factories = 0;
    int non_mfb_shipyards = 0;
    int non_mfb_con_yards = 0;
};

// The factory count the multiple-factory speed bonus uses: every factory of
// the kind minus the excluded ones, never below zero.
inline int factory_count_without_non_mfb(FactoryCounts const &counts, FactoryKind kind)
{
    int count = 0;
    switch (kind) {
    case FactoryKind::Airpad: count = counts.airpads - counts.non_mfb_airpads; break;
    case FactoryKind::Barracks: count = counts.barracks - counts.non_mfb_barracks; break;
    case FactoryKind::WarFactory: count = counts.war_factories - counts.non_mfb_war_factories; break;
    case FactoryKind::NavalShipyard: count = counts.shipyards - counts.non_mfb_shipyards; break;
    case FactoryKind::ConstructionYard: count = counts.con_yards - counts.non_mfb_con_yards; break;
    }
    return std::max(count, 0);
}

// ---------------------------------------------------------------------------
// Grinding (BuildingType: Grinding.AllowOwner / AllowAllies / AllowTypes /
// DisallowTypes).
// Phobos: BuildingExt::CanGrindTechno (src/Ext/Building/Body.cpp).

struct GrindingRules {
    bool allow_owner = true;
    bool allow_allies = false;
    std::vector<std::string> allow_types;    // empty: every type
    std::vector<std::string> disallow_types;
};

// Whether the grinder accepts the techno. same_owner: the grinder and the
// techno have the same owner; allied: the grinder's owner is allied with the
// techno.
inline bool can_grind(GrindingRules const &rules,
                      std::string const &type,
                      bool same_owner,
                      bool allied)
{
    if (same_owner && !rules.allow_owner) return false;
    if (!same_owner && allied && !rules.allow_allies) return false;
    if (!rules.allow_types.empty() && !detail::contains(rules.allow_types, type)) return false;
    if (!rules.disallow_types.empty() && detail::contains(rules.disallow_types, type)) return false;
    return true;
}

// ---------------------------------------------------------------------------
// Adjacent placement (BuildingType: Adjacent.Allowed / Disallowed /
// Disallowed.Prohibit / Disallowed.ProhibitDistance).
// Phobos: DisplayClass_BuildingProximityCheck_BuildArea.

struct AdjacentRules {
    std::vector<std::string> allowed;
    std::vector<std::string> disallowed;
    bool prohibit = false;
    int prohibit_distance = 0;
};

enum class Adjacency {
    Counts,      // the building counts towards the adjacency check
    Ignored,     // it is skipped (as if it were not there)
    Prohibited,  // the placement is forbidden outright
};

inline Adjacency classify_adjacent(AdjacentRules const &rules,
                                   std::string const &other_type,
                                   bool same_house)
{
    if (!rules.allowed.empty() && !detail::contains(rules.allowed, other_type))
        return Adjacency::Ignored;

    if (same_house && !rules.disallowed.empty() &&
        detail::contains(rules.disallowed, other_type))
        return rules.prohibit ? Adjacency::Prohibited : Adjacency::Ignored;

    return Adjacency::Counts;
}

// ---------------------------------------------------------------------------
// Build limit groups (TechnoType: BuildLimitGroup.Types / Nums / Factor /
// ContentIfAnyMatch / NotBuildableIfQueueMatch / ExtraLimit.*).
// Phobos: HouseExt::BuildLimitGroupUpgradeCheck (the pure decision part).

struct BuildLimitGroupRule {
    std::vector<std::string> types;
    std::vector<int> nums;             // one limit per group entry
    std::vector<int> type_factors;     // each group type's BuildLimitGroup.Factor (default 1)
    int factor = 1;                   // this item's own BuildLimitGroup.Factor
    std::vector<std::string> extra_limit_types;
    std::vector<int> extra_limit_nums;
    std::vector<int> extra_limit_max_count;
    int extra_limit_max_num = -1;
};

// The effective limits after ExtraLimit.*: each extra type's owned count
// (capped by ExtraLimit.MaxCount) adds count * ExtraLimit.Nums to every limit,
// and ExtraLimit.MaxNum caps the result.
inline std::vector<int> effective_build_limits(
    BuildLimitGroupRule const &rule,
    std::function<int(std::string const &)> const &owned)
{
    std::vector<int> limits = rule.nums;

    for (size_t i = 0; i < rule.extra_limit_types.size(); ++i) {
        int count = owned(rule.extra_limit_types[i]);

        if (i < rule.extra_limit_max_count.size() && rule.extra_limit_max_count[i] > 0)
            count = std::min(count, rule.extra_limit_max_count[i]);

        if (i >= rule.extra_limit_nums.size() || rule.extra_limit_nums[i] <= 0) continue;

        for (int &limit : limits) {
            limit += count * rule.extra_limit_nums[i];
            if (rule.extra_limit_max_num > 0) limit = std::min(limit, rule.extra_limit_max_num);
        }
    }

    return limits;
}

enum class CanBuild { Buildable, TemporarilyUnbuildable };

enum class BuildLimitQueueRemoval { None, MatchingItem, AllMatchingItem };

struct BuildLimitDecision {
    CanBuild result = CanBuild::Buildable;
    BuildLimitQueueRemoval queue_removal = BuildLimitQueueRemoval::None;
    int queue_removal_count = 0; // meaningful only for MatchingItem
};

inline BuildLimitDecision build_limit_decision(
    BuildLimitGroupRule const &rule,
    std::string const &item,
    std::function<int(std::string const &)> const &owned,
    std::vector<std::string> const &queued_types,
    bool include_queued,
    bool content_if_any,
    bool not_buildable);
inline BuildLimitDecision build_limit_decision_ex(
    BuildLimitGroupRule const &rule,
    std::string const &item,
    std::function<int(std::string const &, bool)> const &owned,
    std::vector<std::string> const &queued_types,
    bool include_queued,
    bool content_if_any,
    bool not_buildable);

// The final buildability decision of BuildLimitGroupUpgradeCheck. contributions
// are the group types' owned counts times their factors; queued_types are the
// group types with something in the production queue.
inline CanBuild build_limit_result(BuildLimitGroupRule const &rule,
                                   std::string const &item,
                                   std::function<int(std::string const &)> const &owned,
                                   std::vector<std::string> const &queued_types,
                                   bool include_queued,
                                   bool content_if_any,
                                   bool not_buildable)
{
    return build_limit_decision(rule, item, owned, queued_types, include_queued,
                                content_if_any, not_buildable).result;
}

// Full BuildLimitGroupUpgradeCheck decision, including its production-queue
// side effect. `not_buildable` controls queue cleanup when a reached limit
// blocks the candidate; it does not change the pure buildability result.
// `include_queued` follows Phobos's `includeQueued` argument and only affects
// the final temporary-limit checks (the earlier hard-limit checks always run).
inline BuildLimitDecision build_limit_decision(
    BuildLimitGroupRule const &rule,
    std::string const &item,
    std::function<int(std::string const &)> const &owned,
    std::vector<std::string> const &queued_types,
    bool include_queued,
    bool content_if_any,
    bool not_buildable)
{
    return build_limit_decision_ex(rule, item,
        [&owned](std::string const &type, bool) { return owned(type); },
        queued_types, include_queued, content_if_any, not_buildable);
}

inline BuildLimitDecision build_limit_decision_ex(
    BuildLimitGroupRule const &rule,
    std::string const &item,
    std::function<int(std::string const &, bool)> const &owned,
    std::vector<std::string> const &queued_types,
    bool include_queued,
    bool content_if_any,
    bool not_buildable)
{
    BuildLimitDecision decision;
    if (rule.types.empty()) return decision;

    std::vector<int> const limits = effective_build_limits(rule,
        [&owned](std::string const &type) { return owned(type, false); });
    std::vector<int> contributions;
    contributions.reserve(rule.types.size());
    for (size_t i = 0; i < rule.types.size(); ++i) {
        int const type_factor = i < rule.type_factors.size() ? rule.type_factors[i] : 1;
        contributions.push_back(owned(rule.types[i], true) * type_factor);
    }

    auto queued = [&](std::string const &type) {
        return include_queued && detail::contains(queued_types, type);
    };
    auto block_and_remove_all = [&]() {
        decision.result = CanBuild::TemporarilyUnbuildable;
        decision.queue_removal = BuildLimitQueueRemoval::AllMatchingItem;
        return decision;
    };

    int const factor = rule.factor;
    if (limits.size() == 1) {
        int sum = 0;
        bool inside = false;
        for (size_t i = 0; i < rule.types.size(); ++i) {
            sum += contributions[i];
            inside = inside || rule.types[i] == item;
        }
        if (sum >= limits[0] + 1 - factor) {
            int const num = sum - limits[0];
            decision.result = CanBuild::TemporarilyUnbuildable;
            if (inside) {
                decision.queue_removal = BuildLimitQueueRemoval::MatchingItem;
                decision.queue_removal_count = (num + factor - 1) / factor;
            } else if (num >= 1 - factor || not_buildable) {
                decision.queue_removal = BuildLimitQueueRemoval::AllMatchingItem;
            }
            return decision;
        }
    } else {
        size_t const size = std::min(limits.size(), rule.types.size());
        bool reached = true;
        bool real_reached = true;
        for (size_t i = 0; i < size; ++i) {
            bool const item_is_group_type = item == rule.types[i];
            int const num = contributions[i] - limits[i];
            if (item_is_group_type) {
                if (num >= 1 - factor) {
                    if (content_if_any) {
                        decision.result = CanBuild::TemporarilyUnbuildable;
                        decision.queue_removal = BuildLimitQueueRemoval::MatchingItem;
                        decision.queue_removal_count = (num + factor - 1) / factor;
                        return decision;
                    }
                } else {
                    reached = false;
                }
            } else if (num >= 0) {
                if (content_if_any) return block_and_remove_all();
            } else {
                reached = false;
            }
        }
        if (reached && (real_reached || not_buildable)) return block_and_remove_all();
    }

    if (content_if_any) {
        for (size_t i = 0; i < std::min(rule.types.size(), limits.size()); ++i) {
            if (contributions[i] >= limits[i] + 1 - factor && !queued(rule.types[i])) {
                decision.result = CanBuild::TemporarilyUnbuildable;
                return decision;
            }
        }
        return decision;
    }
    if (limits.size() == 1) {
        int sum = 0;
        bool any_queued = false;
        for (size_t i = 0; i < rule.types.size(); ++i) {
            sum += contributions[i];
            any_queued = any_queued || queued(rule.types[i]);
        }
        if (sum >= limits[0] + 1 - factor && !any_queued)
            decision.result = CanBuild::TemporarilyUnbuildable;
        return decision;
    }
    for (size_t i = 0; i < std::min(rule.types.size(), limits.size()); ++i) {
        if (item == rule.types[i]) {
            if (contributions[i] < limits[i] + 1 - factor || queued(rule.types[i])) return decision;
        } else if (contributions[i] < limits[i] || queued(rule.types[i])) {
            return decision;
        }
    }
    decision.result = CanBuild::TemporarilyUnbuildable;
    return decision;
}

// Ares-documented alternate prerequisite lists. The stock prerequisite list
// remains the engine's authority unless List0 is present or one extra list is
// satisfied. Callback results are 1=owned, 0=not owned, negative=unsupported
// input (for example an unknown BuildingType name).
struct PrerequisiteAlternativeDecision {
    bool configured = false;
    bool replace_default = false; // Prerequisite.List0 was explicitly present
    bool satisfied = false;
    bool malformed = false;
};

inline std::vector<std::string> parse_prerequisite_buildings(std::string const &text,
                                                              bool *malformed = nullptr)
{
    if (malformed) *malformed = false;
    std::vector<std::string> names;
    if (text.size() > 4096) {
        if (malformed) *malformed = true;
        return names;
    }
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find(',', at);
        if (end == std::string::npos) end = text.size();
        size_t first = at, last = end;
        while (first < last && (text[first] == ' ' || text[first] == '\t' || text[first] == '\r' || text[first] == '\n')) ++first;
        while (last > first && (text[last - 1] == ' ' || text[last - 1] == '\t' || text[last - 1] == '\r' || text[last - 1] == '\n')) --last;
        if (last > first) {
            std::string name = text.substr(first, last - first);
            if (name.size() > 64 || name.find_first_of("=;[]") != std::string::npos || names.size() >= 64) {
                if (malformed) *malformed = true;
                return std::vector<std::string>();
            }
            names.push_back(std::move(name));
        }
        if (end == text.size()) break;
        at = end + 1;
    }
    return names;
}

inline PrerequisiteAlternativeDecision prerequisite_alternatives(
    int extra_lists,
    bool has_list0,
    std::string const &list0,
    std::vector<std::string> const &extra,
    std::function<int(std::string const &)> const &owned)
{
    PrerequisiteAlternativeDecision out;
    out.replace_default = has_list0;
    if (extra_lists < 0 || extra_lists > 32 || extra.size() != (size_t)std::max(0, extra_lists)) {
        out.malformed = true;
        return out;
    }
    out.configured = has_list0 || extra_lists > 0;
    if (!out.configured) return out;

    auto satisfied = [&](std::string const &raw) {
        bool malformed = false;
        std::vector<std::string> names = parse_prerequisite_buildings(raw, &malformed);
        if (malformed) {
            out.malformed = true;
            return false;
        }
        for (std::string const &name : names) {
            int result = owned ? owned(name) : -1;
            if (result < 0) {
                out.malformed = true;
                return false;
            }
            if (result == 0) return false;
        }
        return true; // an empty list is satisfied, as documented by Ares
    };

    if (has_list0 && satisfied(list0)) {
        out.satisfied = true;
        return out;
    }
    for (std::string const &raw : extra) {
        if (satisfied(raw)) {
            out.satisfied = true;
            return out;
        }
    }
    return out;
}

struct NegativePrerequisiteDecision {
    bool blocks = false;
    bool malformed = false;
};

inline NegativePrerequisiteDecision negative_prerequisites(
    std::string const &list,
    std::function<int(std::string const &)> const &owned)
{
    NegativePrerequisiteDecision out;
    bool malformed = false;
    std::vector<std::string> names = parse_prerequisite_buildings(list, &malformed);
    out.malformed = malformed;
    if (malformed) return out;
    for (std::string const &name : names) {
        int result = owned ? owned(name) : -1;
        if (result < 0) {
            out.malformed = true;
            return out;
        }
        if (result > 0) {
            out.blocks = true;
            return out;
        }
    }
    return out;
}

struct RequiredTheaterDecision {
    bool configured = false;
    bool allowed = true;
    bool malformed = false;
};

inline RequiredTheaterDecision required_theaters(
    std::string const &list,
    std::string const &current_theater)
{
    RequiredTheaterDecision out;
    bool malformed = false;
    std::vector<std::string> names = parse_prerequisite_buildings(list, &malformed);
    out.malformed = malformed;
    if (malformed) return out;
    out.configured = !names.empty();
    if (!out.configured) return out;
    out.allowed = false;
    for (std::string const &name : names) {
        if (name != "TEMPERATE" && name != "SNOW" && name != "URBAN" &&
            name != "DESERT" && name != "LUNAR" && name != "NEWURBAN") {
            out.malformed = true;
            out.allowed = true;
            return out;
        }
        if (name == current_theater) out.allowed = true;
    }
    return out;
}

struct StolenTechPrerequisiteDecision {
    bool configured = false;
    bool satisfied = true;
    bool malformed = false;
};

inline bool parse_stolen_tech_indices(std::string const &list,
                                      std::vector<int> &indices,
                                      bool &disabled)
{
    indices.clear();
    disabled = false;
    if (list.size() > 1024) return false;
    size_t at = 0;
    while (at <= list.size()) {
        size_t end = list.find(',', at);
        if (end == std::string::npos) end = list.size();
        size_t first = at, last = end;
        while (first < last && (list[first] == ' ' || list[first] == '\t' || list[first] == '\r' || list[first] == '\n')) ++first;
        while (last > first && (list[last - 1] == ' ' || list[last - 1] == '\t' || list[last - 1] == '\r' || list[last - 1] == '\n')) --last;
        if (last > first) {
            std::string token = list.substr(first, last - first);
            if (token == "-1") {
                if (!indices.empty() || end != list.size()) return false;
                disabled = true;
                return true;
            }
            int index = -1;
            if (token.size() > 2) return false;
            for (char c : token) {
                if (c < '0' || c > '9') return false;
                index = (index < 0 ? 0 : index * 10) + (c - '0');
            }
            if (index < 0 || index > 31 || indices.size() >= 32) return false;
            indices.push_back(index);
        }
        if (end == list.size()) break;
        at = end + 1;
    }
    return true;
}

inline StolenTechPrerequisiteDecision stolen_tech_prerequisites(
    std::string const &list,
    std::function<bool(int)> const &has_tech)
{
    StolenTechPrerequisiteDecision out;
    std::vector<int> indices;
    bool disabled = false;
    if (!parse_stolen_tech_indices(list, indices, disabled)) { out.malformed = true; return out; }
    out.configured = !indices.empty();
    if (disabled) return out; // documented -1 sentinel disables the requirement
    for (int index : indices) if (!has_tech || !has_tech(index)) out.satisfied = false;
    return out;
}

// Ares-documented FactoryOwners production policy. Factory provenance is the
// country that first owned each factory; capture does not rewrite that value.
// Permanent plans are stored separately and survive loss of their source
// building. The engine adapter supplies these country ids from host-side
// registries and must not add fields to saved engine classes.
struct FactoryOwnerPolicy {
    std::vector<int> allowed;
    std::vector<int> forbidden;
    bool malformed = false;
};

struct FactoryOwnerDecision {
    bool configured = false;
    bool allowed = true;
    bool malformed = false;
};

inline FactoryOwnerPolicy parse_factory_owner_policy(
    std::string const &allowed_text, std::string const &forbidden_text,
    std::function<int(std::string const &)> const &resolve)
{
    FactoryOwnerPolicy out;
    auto parse = [&](std::string const &text, std::vector<int> &ids) {
        if (text.size() > 4096) { out.malformed = true; return; }
        size_t at = 0;
        while (at <= text.size()) {
            size_t end = text.find(',', at);
            if (end == std::string::npos) end = text.size();
            size_t first = at, last = end;
            while (first < last && (text[first] == ' ' || text[first] == '\t' || text[first] == '\r' || text[first] == '\n')) ++first;
            while (last > first && (text[last - 1] == ' ' || text[last - 1] == '\t' || text[last - 1] == '\r' || text[last - 1] == '\n')) --last;
            if (last > first) {
                std::string name = text.substr(first, last - first);
                int id = name.size() <= 64 && resolve ? resolve(name) : -1;
                if (id < 0 || id >= 32) { out.malformed = true; return; }
                if (std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
                if (ids.size() > 32) { out.malformed = true; return; }
            }
            if (end == text.size()) break;
            at = end + 1;
        }
    };
    parse(allowed_text, out.allowed);
    if (!out.malformed) parse(forbidden_text, out.forbidden);
    if (out.malformed) { out.allowed.clear(); out.forbidden.clear(); }
    return out;
}

inline FactoryOwnerDecision factory_owner_decision(
    FactoryOwnerPolicy const &policy, std::vector<int> const &live_factory_origins,
    std::uint32_t permanent_plan_mask, bool is_building, bool is_ai)
{
    FactoryOwnerDecision out;
    out.malformed = policy.malformed;
    if (out.malformed) return out; // unsupported config is masked to vanilla
    out.configured = !policy.allowed.empty() || !policy.forbidden.empty();
    if (!out.configured || (is_ai && is_building)) return out;

    auto contains = [](std::vector<int> const &values, int id) {
        return std::find(values.begin(), values.end(), id) != values.end();
    };
    bool eligible = false;
    bool has_any_source = false;
    for (int id : live_factory_origins) {
        if (id < 0 || id >= 32) continue;
        has_any_source = true;
        bool permitted = policy.allowed.empty() || contains(policy.allowed, id);
        if (permitted && !contains(policy.forbidden, id)) eligible = true;
    }
    for (int id = 0; id < 32; ++id) {
        if (!(permanent_plan_mask & (std::uint32_t(1) << id))) continue;
        has_any_source = true;
        bool permitted = policy.allowed.empty() || contains(policy.allowed, id);
        if (permitted && !contains(policy.forbidden, id)) eligible = true;
    }
    // An allow list requires at least one eligible source. A forbid-only list
    // blocks only when the player's complete source set is forbidden.
    out.allowed = !policy.allowed.empty() ? eligible
        : (policy.forbidden.empty() || !has_any_source || eligible);
    return out;
}

}  // namespace yr_ext
