// SPDX-License-Identifier: GPL-3.0-or-later
// The engine side of the extension layer (batches B1 and B2, PHOBOS-PORT-PLAN.md):
// the rules load pass (registries, per-type data) and the techno path hooks. The
// call sites are fixups of the scenario and techno units (yr/fixups.json).
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "techno.h"
#include "infatype.h"
#include "unittype.h"
#include "airctype.h"
#include "builtype.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "yr_ext_engine.hpp"
#include "yr_ext_ini_file.hpp"
#include "yr_ext_registry.hpp"

namespace {

// The overlay file (RA2_NATIVE_EXT_INI): extra sections and keys for the
// extension layer only, never for the engine's own INI reads.
yr_ext::IniFile &overlay()
{
	static yr_ext::IniFile file;
	return file;
}

// The effects each techno type attaches on creation ([MTNK] AttachEffect.AttachTypes).
std::map<TechnoTypeClass const *, std::vector<yr_ext::AttachEffectType *>> &type_effects()
{
	static std::map<TechnoTypeClass const *, std::vector<yr_ext::AttachEffectType *>> all;
	return all;
}

// The effects on each techno, keyed by the object's pointer and freed with it.
yr_ext::ExtMap<TechnoClass *, yr_ext::AttachEffectList> &techno_effects()
{
	static yr_ext::ExtMap<TechnoClass *, yr_ext::AttachEffectList> all;
	return all;
}

// One techno type's AttachEffect.AttachTypes, resolved against [AttachEffectTypes].
template <typename Type>
void cache_type_effects(Type *type, yr_ext::IniSource const &ini)
{
	std::vector<yr_ext::AttachEffectType *> list;
	for (std::string const &name : yr_ext::split_names(ini.read(type->Name(), "AttachEffect.AttachTypes"))) {
		if (yr_ext::AttachEffectType * at = yr_ext::registries().attach_effects.find(name)) {
			list.push_back(at);
		} else {
			std::fprintf(stderr, "ext: %s attaches unknown effect %s\n", type->Name(), name.c_str());
		}
	}
	if (!list.empty()) type_effects()[type] = std::move(list);
}

}  // namespace

void YR_Ext_Load_Rules(CCINIClass &ini)
{
	overlay().clear();
	if (char const *path = getenv("RA2_NATIVE_EXT_INI")) {
		if (!overlay().load(path)) std::fprintf(stderr, "ext: cannot read %s\n", path);
	}
	yr_ext::EngineIniSource source(ini, overlay().empty() ? nullptr : &overlay());

	std::vector<std::string> engine_names;
	for (int i = 0; i < ARMOR_COUNT; ++i) {
		engine_names.push_back(ArmorName[i] ? ArmorName[i] : "");
	}
	int added = yr_ext::load_armor_types(source, engine_names);
	yr_ext::load_attach_effects(source);

	// The registries as loaded: the counts and what the INI added (the device
	// test reads these lines).
	yr_ext::Enumerable<yr_ext::ArmorType> const &armor = yr_ext::registries().armor_types;
	std::fprintf(stderr, "ext: armor types %d (%d from [ArmorTypes]", (int)armor.size(), added);
	for (size_t i = engine_names.size(); i < armor.size(); ++i) {
		std::fprintf(stderr, ", %s->%d", armor.at(i).name.c_str(), armor.at(i).default_index);
	}
	std::fprintf(stderr, ")\n");
	std::fprintf(stderr, "ext: attach effect types %d", (int)yr_ext::registries().attach_effects.size());
	for (size_t i = 0; i < yr_ext::registries().attach_effects.size(); ++i) {
		yr_ext::AttachEffectType const &type = yr_ext::registries().attach_effects.at(i);
		std::fprintf(stderr, "%s%s(%d frames, armor x%.2f)",
		           i ? ", " : " (", type.name.c_str(), type.duration, type.armor);
	}
	std::fprintf(stderr, ")\n");

	type_effects().clear();
	for (int i = 0; i < InfantryTypes.Count(); ++i) if (InfantryTypes[i]) cache_type_effects(InfantryTypes[i], source);
	for (int i = 0; i < UnitTypes.Count(); ++i) if (UnitTypes[i]) cache_type_effects(UnitTypes[i], source);
	for (int i = 0; i < AircraftTypes.Count(); ++i) if (AircraftTypes[i]) cache_type_effects(AircraftTypes[i], source);
	for (int i = 0; i < BuildingTypes.Count(); ++i) if (BuildingTypes[i]) cache_type_effects(BuildingTypes[i], source);
}

void YR_Ext_Techno_Init(TechnoClass *techno)
{
	if (!techno) return;
	auto type = type_effects().find(techno->Techno_Type_Class());
	if (type == type_effects().end()) return;
	yr_ext::AttachEffectList &list = techno_effects().find_or_make(techno);
	for (yr_ext::AttachEffectType *effect : type->second) list.attach(effect);
	std::fprintf(stderr, "ext: %s created with %d attach effect(s)\n",
	             techno->Techno_Type_Class()->Name(), list.count());
}

void YR_Ext_Techno_AI(TechnoClass *techno)
{
	yr_ext::AttachEffectList *list = techno_effects().find(techno);
	if (!list) return;
	int before = list->count();
	list->update();
	if (list->count() != before) {
		std::fprintf(stderr, "ext: %s has %d attach effect(s)\n",
		             techno->Techno_Type_Class()->Name(), list->count());
	}
	if (list->count() == 0) techno_effects().erase(techno);
}

int YR_Ext_Techno_Damage(TechnoClass *techno, int damage)
{
	if (damage <= 0) return damage;
	yr_ext::AttachEffectList *list = techno_effects().find(techno);
	if (!list) return damage;
	double armor = list->armor();
	if (armor == 1.0) return damage;
	int scaled = (int)(damage * armor);
	if (scaled < 0) scaled = 0;
	std::fprintf(stderr, "ext: %s armor x%.2f: %d -> %d\n",
	             techno->Techno_Type_Class()->Name(), armor, damage, scaled);
	return scaled;
}

void YR_Ext_Techno_Destroy(TechnoClass *techno)
{
	if (!techno) return;
	techno_effects().erase(techno);
}
