// SPDX-License-Identifier: GPL-3.0-or-later
// The rules load pass of the extension layer (batch B1, PHOBOS-PORT-PLAN.md):
// reads the registries from the rules INI once per scenario start, after
// Rule->Initialize (the fixup of the scenario unit in yr/fixups.json).
#include "always.h"
#include "globals.h"
#include "ini.h"

#include <cstdio>
#include <string>
#include <vector>

#include "yr_ext_engine.hpp"
#include "yr_ext_registry.hpp"

void YR_Ext_Load_Rules(CCINIClass &ini)
{
	yr_ext::EngineIniSource source(ini);
	std::vector<std::string> engine_names;
	for (int i = 0; i < ARMOR_COUNT; ++i) {
		engine_names.push_back(ArmorName[i] ? ArmorName[i] : "");
	}
	int added = yr_ext::load_armor_types(source, engine_names);

	// The registries as loaded: the counts, and each type the INI added with the
	// engine armor it inherits (the device test reads this line).
	yr_ext::Enumerable<yr_ext::ArmorType> const &armor = yr_ext::registries().armor_types;
	std::fprintf(stderr, "ext: armor types %d (%d from [ArmorTypes]", (int)armor.size(), added);
	for (size_t i = engine_names.size(); i < armor.size(); ++i) {
		yr_ext::ArmorType const &type = armor.at(i);
		std::fprintf(stderr, ", %s->%d", type.name.c_str(), type.default_index);
	}
	std::fprintf(stderr, ")\n");
}
