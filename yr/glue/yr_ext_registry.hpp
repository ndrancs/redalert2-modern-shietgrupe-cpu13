// SPDX-License-Identifier: GPL-3.0-or-later
// The named-type registries of the extension layer (batch B1, PHOBOS-PORT-PLAN.md):
// each [<Something>Types] section of the rules INI extends a list of named types,
// seeded with the engine's own names so an index means what the engine means.
// Pure C++ (no game headers), host-tested by tests/yr_ext_registry_test.cpp.
#pragma once

#include <string>
#include <vector>

#include "yr_ext.hpp"

namespace yr_ext {

// One armor type. Indices 0.. are the engine's own, in armor.hh's ArmorType
// order (none, flak, plate, ...); a type from [ArmorTypes] comes after them and
// may name the engine armor whose damage multipliers it inherits
// (default_index, -1 when it names none).
struct ArmorType {
    std::string name;
    int default_index = -1;
};

// The registries, filled by each rules load.
struct Registries {
    Enumerable<ArmorType> armor_types;
};

inline Registries &registries()
{
    static Registries all;
    return all;
}

// Seeds the armor registry with the engine's names (in its own order, so index
// i is ArmorType i), then reads [ArmorTypes]: `Name=<armor>` adds Name (or
// updates an engine type's inherit index) with default_index = the index of
// <armor>, -1 when it names none or an unknown one. Returns how many types the
// section added. A later load replaces the earlier one entirely.
inline int load_armor_types(IniSource const &ini, std::vector<std::string> const &engine_names)
{
    Enumerable<ArmorType> &registry = registries().armor_types;
    registry.clear();
    for (std::string const &name : engine_names)
        registry.find_or_create(name);   // index i stays ArmorType i
    int added = 0;
    for (std::string const &name : ini.entries("ArmorTypes")) {
        if (name == "none") continue;
        bool is_new = registry.find(name) == nullptr;
        ArmorType &type = registry.find_or_create(name);
        std::string inherit = ini.read("ArmorTypes", name);
        type.default_index = -1;
        if (!inherit.empty()) {
            ArmorType *base = registry.find(inherit);
            for (size_t i = 0; base && i < registry.size(); ++i)
                if (&registry.at(i) == base) { type.default_index = (int)i; break; }
        }
        if (is_new) ++added;
    }
    return added;
}

}  // namespace yr_ext
