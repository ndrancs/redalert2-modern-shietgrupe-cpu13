// SPDX-License-Identifier: GPL-3.0-or-later
// The YR unit side of the extension layer (batches B1-B7, PHOBOS-PORT-PLAN.md):
// the C bridge from the engine to ra2_port's host side (ra2port/yr_ext_host.h).
// No C++ standard library here: with _WIN32 defined (the VC6 headers) libc++
// does not compile against bionic, so the logic lives in the host side
// (port/src/yr_ext_host.cpp) and this file only passes engine pointers and
// strings across. The call sites are fixups of the scenario and techno units.
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "techno.h"
#include "warhead.h"
#include "_warhead.h"
#include "_rules.h"
#include "rules.h"
#include "infatype.h"
#include "unittype.h"
#include "airctype.h"
#include "builtype.h"
#include "unit.h"
#include "infantry.h"
#include "building.h"
#include "aircraft.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "factory.h"
#include "bullet.h"
#include "bullettype.h"
#include "disklaser.h"
#include "combat.h"
#include "cell.h"
#include "conquer.h"
#include "scenario.h"
#include "mission.h"
#include "map.h"
#include "radsite.h"
#include "dsurface.h"
#include "tactical.h"
#include "_tactica.h"
#include "anim.h"
#include "animtype.h"
#include "draw.h"
#include "_convert.h"
#include "_surface.h"
#include "vector.h"
#include "weapon.h"
#include "capmgr.h"
#include "ccrand.h"
#include "terrtype.h"
#include "ra2port/yr_ext_host.h"

#include <string.h>

extern "C" int ra2port_mod_active();
extern "C" __attribute__((weak)) void ra2_host_loading_progress(int, const char *);
extern "C" char const *ra2port_mod_rename(char const *filename);
extern "C" unsigned int ra2port_mod_string_generation();
extern "C" int ra2port_mod_string_utf16(char const *label, unsigned short *output, unsigned int capacity);

struct YRModStringCacheEntry {
	char *label;
	wchar_t *text;
	YRModStringCacheEntry *next;
};

namespace {
static YRModStringCacheEntry *yr_mod_string_cache = NULL;
static unsigned int yr_mod_string_cache_generation = 0;

void YR_Ext_Clear_Mod_String_Cache()
{
	while (yr_mod_string_cache) {
		YRModStringCacheEntry *entry = yr_mod_string_cache;
		yr_mod_string_cache = entry->next;
		delete [] entry->label;
		delete [] entry->text;
		delete entry;
	}
}
}

// Stable UTF-16 side-table strings for mod.ini [Strings]. The game's
// Narrow_To_Wide helper returns one of eight scratch buffers, so mod overrides
// use their own cached allocations that remain valid for UI strings.
wchar_t const *YR_Ext_Mod_String_LoadString(char const *label, char **extra,
													char const *file, int line)
{
	(void)file;
	(void)line;
	if (!label) return NULL;
	unsigned int generation = ra2port_mod_string_generation();
	if (generation != yr_mod_string_cache_generation) {
		YR_Ext_Clear_Mod_String_Cache();
		yr_mod_string_cache_generation = generation;
	}
	for (YRModStringCacheEntry *entry = yr_mod_string_cache; entry; entry = entry->next) {
		if (stricmp(entry->label, label) == 0) {
			if (extra) *extra = NULL;
			return entry->text;
		}
	}
	// Clean-room Ares NOSTR: prefix (https://ares-developers.github.io/Ares-docs/new/nostr.html)
	// and empty-label handling when a mod is active: return literal text (or "") instead of
	// falling through to "MISSING:'NOSTR:...'" or "MISSING:''".
	static const wchar_t kEmptyWide[1] = { 0 };
	if (label[0] == '\0' && ra2port_mod_active()) {
		if (extra) *extra = NULL;
		return kEmptyWide;
	}
	if (strnicmp(label, "NOSTR:", 6) == 0) {
		char const *lit = label + 6;
		if (lit[0] == '\0') {
			if (extra) *extra = NULL;
			return kEmptyWide;
		}
		size_t lit_len = strlen(lit);
		if (lit_len > 8192) lit_len = 8192;
		wchar_t *wide = new wchar_t[lit_len + 1];
		if (!wide) return NULL;
		for (size_t i = 0; i < lit_len; ++i) {
			wide[i] = (wchar_t)(unsigned char)lit[i];
		}
		wide[lit_len] = 0;
		unsigned int label_bytes = (unsigned int)strlen(label);
		char *label_copy = new char[label_bytes + 1];
		YRModStringCacheEntry *entry = new YRModStringCacheEntry;
		if (!label_copy || !entry) {
			delete [] label_copy;
			delete entry;
			delete [] wide;
			return NULL;
		}
		memcpy(label_copy, label, label_bytes + 1);
		entry->label = label_copy;
		entry->text = wide;
		entry->next = yr_mod_string_cache;
		yr_mod_string_cache = entry;
		if (extra) *extra = NULL;
		return wide;
	}
	int units = ra2port_mod_string_utf16(label, NULL, 0);
	if (units < 0 || units > 8192) return NULL;
	unsigned short *encoded = new unsigned short[units + 1];
	wchar_t *wide = new wchar_t[units + 1];
	if (!encoded || !wide) {
		delete [] encoded;
		delete [] wide;
		return NULL;
	}
	if (ra2port_mod_string_utf16(label, encoded, (unsigned int)units + 1) != units) {
		delete [] encoded;
		delete [] wide;
		return NULL;
	}
	static_assert(sizeof(wchar_t) == sizeof(unsigned short), "YR requires 16-bit wchar_t");
	memcpy(wide, encoded, ((size_t)units + 1) * sizeof(unsigned short));
	delete [] encoded;
	unsigned int label_bytes = (unsigned int)strlen(label);
	char *label_copy = new char[label_bytes + 1];
	YRModStringCacheEntry *entry = new YRModStringCacheEntry;
	if (!label_copy || !entry) {
		delete [] label_copy;
		delete entry;
		delete [] wide;
		return NULL;
	}
	memcpy(label_copy, label, label_bytes + 1);
	entry->label = label_copy;
	entry->text = wide;
	entry->next = yr_mod_string_cache;
	yr_mod_string_cache = entry;
	if (extra) *extra = NULL;
	return wide;
}

char const *YR_Ext_Mod_Rename(char const *filename)
{
	return ra2port_mod_rename(filename);
}

// The engine's weapon type list (src/_weapon.cpp): the RadType= cache walks it.
extern DynamicVectorClass<WeaponTypeClass *> Weapons;

// The Ares-authority armor lookup (yr/glue/yr_ext_seam.cpp): true when Ares
// answered, i.e. it is enabled this run.
bool YR_Ext_Ares_Armor_Index(char const *name, int *index);

namespace {

// INIClass -> the host side's reads. The buffer is static: the host side copies
// the string before the next read.
char const *engine_read(void *context, char const *section, char const *key)
{
	static char buffer[1024];
	((INIClass *)context)->Get_String(section, key, "", buffer, sizeof(buffer));
	return buffer;
}

int engine_entries(void *context, char const *section, char const *(*emit)(void *, char const *), void *emit_context)
{
	INIClass *ini = (INIClass *)context;
	int count = 0;
	for (int i = 0, total = ini->Entry_Count(section); i < total; ++i) {
		if (char const *entry = ini->Get_Entry(section, i)) {
			emit(emit_context, entry);
			++count;
		}
	}
	return count;
}

char const *engine_armor_name(int index)
{
	return ArmorName[index] ? ArmorName[index] : "";
}

}  // namespace

void YR_Ext_Preload_Rules(CCINIClass &ini)
{
	if (ra2_host_loading_progress) ra2_host_loading_progress(35, "Loading mod armor & extension types\xe2\x80\xa6");
	yr_ext_load_rules(engine_read, engine_entries, engine_armor_name, ARMOR_COUNT, &ini);
}

char const *YR_Ext_Armor_Name(int index)
{
	if (index >= 0 && index < ARMOR_COUNT && ArmorName[index]) return ArmorName[index];
	char const *ext = yr_ext_armor_name(index);
	return (ext && *ext) ? ext : "none";
}

void YR_Ext_Load_Rules(CCINIClass &ini)
{
	if (ra2_host_loading_progress) ra2_host_loading_progress(40, "Loading mod rules & art\xe2\x80\xa6");
	// The engine's [Radiation] values are the defaults a RadType's absent field
	// keeps (Phobos's RadTypeClass falls back to RulesClass the same way).
	yr_ext_rad_defaults(Rule->RadLevelMax, Rule->RadLevelDelay, Rule->RadLightDelay, Rule->RadApplicationDelay,
	                    Rule->RadDurationMultiple, Rule->RadLevelFactor, Rule->RadLightFactor, Rule->RadTintFactor,
	                    Rule->RadColor.Get_Red(), Rule->RadColor.Get_Green(), Rule->RadColor.Get_Blue(),
	                    1, Rule->RadSiteWarhead ? Rule->RadSiteWarhead->Name() : "");
	if (!yr_ext_has_rules_source()) {
		yr_ext_load_rules(engine_read, engine_entries, engine_armor_name, ARMOR_COUNT, &ini);
	} else {
		yr_ext_reload_rad_types();
	}
	for (int i = 0; i < InfantryTypes.Count(); ++i) if (InfantryTypes[i]) yr_ext_cache_type(InfantryTypes[i], InfantryTypes[i]->Name());
	for (int i = 0; i < UnitTypes.Count(); ++i) if (UnitTypes[i]) yr_ext_cache_type(UnitTypes[i], UnitTypes[i]->Name());
	for (int i = 0; i < AircraftTypes.Count(); ++i) if (AircraftTypes[i]) yr_ext_cache_type(AircraftTypes[i], AircraftTypes[i]->Name());
	for (int i = 0; i < BuildingTypes.Count(); ++i) {
		BuildingTypeClass *type = BuildingTypes[i];
		if (!type) continue;
		yr_ext_cache_type(type, type->Name());
		char const *legacy_target = (char *)type->PowersUpBuilding;
		if (legacy_target && *legacy_target) {
			for (int target_index = 0; target_index < BuildingTypes.Count(); ++target_index) {
				BuildingTypeClass *target = BuildingTypes[target_index];
				if (target && stricmp(target->Name(), legacy_target) == 0) {
					yr_ext_build_limit_add_powerup_target(type, target->Name());
					break;
				}
			}
		}
	}
	for (int i = 0; i < Warheads.Count(); ++i) if (Warheads[i]) yr_ext_cache_warhead_ex(Warheads[i], Warheads[i]->Name(), Warheads[i]->Modifier, ARMOR_COUNT);
	for (int i = 0; i < BulletTypes.Count(); ++i) if (BulletTypes[i]) yr_ext_cache_bullet_type(BulletTypes[i], BulletTypes[i]->Name());
	for (int i = 0; i < Weapons.Count(); ++i) if (Weapons[i]) yr_ext_cache_weapon_type(Weapons[i], Weapons[i]->Name());
	yr_ext_source_release();
	{ extern void Yr_Mod_Prereq_Read_INI(CCINIClass const &); Yr_Mod_Prereq_Read_INI(ini); }
	{ extern void Yr_Mod_Combat_Read_INI(CCINIClass const &); Yr_Mod_Combat_Read_INI(ini); }
	{ extern void Yr_Mod_Missile_Read_INI(CCINIClass const &); Yr_Mod_Missile_Read_INI(ini); }
	// The combined build's one armor-identity receipt (yr/glue/yr_ext_seam.cpp).
	{ extern void YR_Ext_Check_Armor_Registry(void); YR_Ext_Check_Armor_Registry(); }
}

// The extension armor index of a name, or -1 (the engine's own lookup then).
// One identity authority: with Ares enabled its registry answers every name
// (the same registry the versus accessor reads); otherwise the Phobos host's.
int YR_Ext_Armor_Index(char const *name)
{
	int index = -1;
	if (YR_Ext_Ares_Armor_Index(name, &index)) return index;
	return yr_ext_armor_index(name);
}

void YR_Ext_Techno_Init(TechnoClass *techno)
{
	if (!techno) return;
	TechnoTypeClass const *type = techno->Techno_Type_Class();
	yr_ext_techno_init(techno, type, type ? type->Name() : "");
	if (type) {
		int init_hp = yr_ext_type_initial_strength(type);
		if (init_hp > 0) {
			if (type->MaxStrength > 0 && init_hp > type->MaxStrength) init_hp = type->MaxStrength;
			techno->Strength = init_hp;
		}
		// LaserTrail.Types is an ArtINI key (Phobos Ext/TechnoType): the type's
		// art section lists the trail type names.
		char trail_types[1024];
		ArtINI.Get_String(type->Name(), "LaserTrail.Types", "", trail_types, sizeof(trail_types));
		yr_ext_techno_trails_init(techno, trail_types);
	}
	{ extern void Yr_Mod_Academy_Apply(TechnoClass *); Yr_Mod_Academy_Apply(techno); }
	{ extern void Yr_Mod_Initial_Payload_Spawn(TechnoClass *); Yr_Mod_Initial_Payload_Spawn(techno); }
}

void drain_pending_anims(void);

// Ares AttachEffect.DiscardOnEntry runs after the engine successfully removes
// a techno from the map; reconcile attached animations at the same boundary.
void YR_Ext_Techno_Limbo(TechnoClass *techno)
{
	if (!techno) return;
	yr_ext_techno_discard_on_entry(techno);
	drain_pending_anims();
}

// The AttachEffect animations: the host queues create/remove requests when an
// effect's Animation= name appears or goes; this drain makes and deletes the
// engine's AnimClass objects. One anim per type name, attached to the techno,
// its pointer remembered by the host for the later remove.
void YR_Ext_Anim_Type_Loaded(AnimTypeClass *type, char const *x_offset, char const *crater_destroy_tiberium,
                             char const *detached_report, char const *tiled_interval,
                             char const *tiled_align_to_center, char const *theater_palette)
{
	if (type) yr_ext_cache_anim_type(type, x_offset, crater_destroy_tiberium, detached_report,
	                                 tiled_interval, tiled_align_to_center, theater_palette);
}

int YR_Ext_Anim_X_Offset(AnimTypeClass *type)
{
	return type ? yr_ext_anim_x_offset(type, 0) : 0;
}

// Crater.DestroyTiberium (Phobos AnimClass_Middle_CraterDestroyTiberium): a
// crater destroys the tiberium under it unless the type or [General] says no.
int YR_Ext_Anim_Crater_Destroy_Tiberium(AnimTypeClass *type)
{
	return type ? yr_ext_anim_crater_destroy_tiberium(type, 1) : 1;
}

// DetachedReport (Phobos AnimClass_Start_DetachedReport): the anim plays its
// own voice at the start, or -1 for none.
int YR_Ext_Anim_Detached_Report(AnimTypeClass *type)
{
	return type ? yr_ext_anim_detached_report(type) : -1;
}

// Tiled.Interval / Tiled.AlignToCenter (Phobos AnimClass_DrawIt_Tiled_*): the
// tiled draw height, and the vertical centering offset.
int YR_Ext_Anim_Tiled_Interval(AnimTypeClass *type, int fallback)
{
	return type ? yr_ext_anim_tiled_interval(type, fallback) : fallback;
}

int YR_Ext_Anim_Tiled_Center(AnimTypeClass *type, int height)
{
	return type ? yr_ext_anim_tiled_align_to_center(type, height / 2) : height / 2;
}

// TheaterPalette (Phobos CellClass_RecalcAttributes_TileAnimDrawer): whether the
// tile's anim uses the theater palette (the engine's default) or its own.
int YR_Ext_Anim_Theater_Palette(AnimTypeClass *type)
{
	return type ? yr_ext_anim_theater_palette(type, 1) : 1;
}

// HideIfNoOre.Threshold (Phobos AnimClass_AI_Early): the absolute threshold the
// cell's contained tiberium value is compared against.
int YR_Ext_Anim_Hide_If_No_Ore(AnimTypeClass *type)
{
	return type ? yr_ext_anim_hide_if_no_ore(type) : 0;
}

// ExtraShadow (Phobos AnimClass_DrawIt_ExtraShadow): the type may skip the
// extra shadow draw (default on).
int YR_Ext_Anim_Extra_Shadow(AnimTypeClass *type)
{
	return type ? yr_ext_anim_extra_shadow(type) : 1;
}

// FixRepairStepCost (Phobos TechnoTypeClass_GetRepairStepCost): the engine's
// repair cost formula, optionally with the intermediate division unrounded.
int YR_Ext_Repair_Step_Cost(int raw_cost, int max_strength, int repair_step, int repair_percent)
{
	return yr_ext_repair_step_cost(raw_cost, max_strength, repair_step, repair_percent);
}

// DrainMoneyAmount / DrainMoneyFrameDelay (Phobos TechnoClass_AI_DrainMoney):
// the draining techno's type overrides the rules values.
int YR_Ext_Drain_Money_Amount(TechnoTypeClass const *type, int fallback)
{
	return type ? yr_ext_techno_drain_money_amount(type, fallback) : fallback;
}

int YR_Ext_Drain_Money_Frame_Delay(TechnoTypeClass const *type, int fallback)
{
	return type ? yr_ext_techno_drain_money_frame_delay(type, fallback) : fallback;
}

// DefaultMirageDisguises (Phobos UnitClass_UpdateDisguise_DefaultMirageDisguises):
// the unit type's list replaces the rules list; null means use the engine's.
TerrainTypeClass * YR_Ext_Default_Mirage_Disguise(UnitTypeClass *type)
{
	int count = yr_ext_default_mirage_disguise_count(type);
	if (count <= 0) return NULL;
	char name[64];
	if (!yr_ext_default_mirage_disguise(type, Random_Pick(0, count - 1), name, sizeof(name))) return NULL;
	TerrainType index = TerrainTypeClass::From_Name(name);
	return index == TERRAIN_NONE ? NULL : TerrainTypes[index];
}

// BuildingOccupyROFMult / BuildingBunkerROFMult (Phobos
// TechnoClass_RearmDelay_Building*ROFMult): the building type overrides the
// rules ROF multiplier.
double YR_Ext_Occupy_ROF_Multiplier(TechnoTypeClass const *type, double fallback)
{
	return type ? yr_ext_techno_occupy_rof_multiplier(type, fallback) : fallback;
}

double YR_Ext_Bunker_ROF_Multiplier(TechnoTypeClass const *type, double fallback)
{
	return type ? yr_ext_techno_bunker_rof_multiplier(type, fallback) : fallback;
}

// ConsideredVehicle (Phobos BuildingTypeClass_IsVehicle): -1 keeps the engine's
// answer, else the type's override.
int YR_Ext_Considered_Vehicle(BuildingTypeClass const *type)
{
	return type ? yr_ext_building_considered_vehicle(type) : -1;
}

// Layer.UseObjectLayer (Phobos AnimClass_InWhichLayer_AttachedObjectLayer):
// -1 keeps the engine's layer (ground for an owned anim), else the chosen one.
int YR_Ext_Anim_Which_Layer(AnimTypeClass *type, int object_layer, int type_layer)
{
	int use = type ? yr_ext_anim_use_object_layer(type) : -1;
	if (use < 0) return -1;
	return use ? object_layer : type_layer;
}

// TerrainType IsPassable (Phobos TerrainClass_SetOccupyBit_PassableTerrain):
// passable terrain does not set the cell's occupy bits.
int YR_Ext_Terrain_Passable(TerrainTypeClass *type, int spawns_tiberium)
{
	return type ? yr_ext_terrain_passable(type, spawns_tiberium) : 0;
}

// UseDisguiseMovementSpeed (Phobos TechnoClass_GetMaxSpeed): -1 keeps the
// engine's speed, else a disguised unit moves at its disguise type's speed.
int YR_Ext_Max_Speed(TechnoClass const *techno)
{
	if (!techno || !yr_ext_techno_use_disguise_speed(techno->Techno_Type_Class()) ||
	    !techno->IsDisguised() || !techno->Disguise)
		return -1;
	TechnoTypeClass const *type = NULL;
	switch (techno->Disguise->Fetch_RTTI()) {
	case RTTI_UNITTYPE:
	case RTTI_INFANTRYTYPE:
	case RTTI_AIRCRAFTTYPE:
	case RTTI_BUILDINGTYPE:
		type = (TechnoTypeClass const *)techno->Disguise;
		break;
	default:
		break;
	}
	return type ? type->MaxSpeed : -1;
}

// Factory-plant cost multipliers (Phobos HouseClass_CalculateCostMultipliers):
// the engine's product of each plant's bonuses, with a per-building-type cap.
void YR_Ext_Cost_Multipliers(HouseClass *house)
{
	if (!house) return;
	double infantry = 1.0, units = 1.0, aircraft = 1.0, buildings = 1.0, defenses = 1.0;
	yr_ext_cost_multipliers_begin();
	for (int index = 0; index < house->FactoryPlants.Count(); ++index) {
		BuildingClass *plant = house->FactoryPlants[index];
		if (!plant || !plant->Class) continue;
		if (yr_ext_factory_plant_is_restricted(plant->Class)) continue;
		int max_count = yr_ext_factory_plant_max_count(plant->Class, -1);
		if (!yr_ext_factory_plant_counts((int)plant->Class->HeapID, max_count)) continue;
		infantry *= plant->Class->InfantryCostBonus;
		units *= plant->Class->UnitsCostBonus;
		aircraft *= plant->Class->AircraftCostBonus;
		buildings *= plant->Class->BuildingsCostBonus;
		defenses *= plant->Class->DefensesCostBonus;
	}
	house->CostInfantryMult = (float)infantry;
	house->CostUnitsMult = (float)units;
	house->CostAircraftMult = (float)aircraft;
	house->CostBuildingsMult = (float)buildings;
	house->CostDefensesMult = (float)defenses;
}

// FactoryPlant.AllowTypes / DisallowTypes are product-specific, so those
// plants are excluded from HouseClass::CalculateCostMultipliers above and
// applied here at the exact TechnoTypeClass cost/refund functions instead.
float YR_Ext_Restricted_Factory_Plant_Multiplier(HouseClass *house, TechnoTypeClass const *type)
{
	if (!house || !type || !type->Name()) return 1.0f;
	int category = -1;
	switch (type->Fetch_RTTI()) {
	case RTTI_INFANTRYTYPE: category = 0; break;
	case RTTI_UNITTYPE: category = 1; break;
	case RTTI_AIRCRAFTTYPE: category = 2; break;
	case RTTI_BUILDINGTYPE:
		category = ((BuildingTypeClass const *)type)->BuildCat == 5 ? 4 : 3;
		break;
	default: return 1.0f;
	}

	float product = 1.0f;
	for (int index = 0; index < house->Buildings.Count(); ++index) {
		BuildingClass *plant = house->Buildings[index];
		if (!plant || !plant->Class || !plant->Class->FactoryPlant ||
			!yr_ext_factory_plant_applies(plant->Class, type->Name())) continue;

		int max_count = yr_ext_factory_plant_max_count(plant->Class, -1);
		if (max_count > -1) {
			int eligible_before = 0;
			for (int prior = 0; prior < index; ++prior) {
				BuildingClass *previous = house->Buildings[prior];
				if (previous && previous->Class && previous->Class->FactoryPlant &&
					previous->Class->HeapID == plant->Class->HeapID &&
					yr_ext_factory_plant_applies(previous->Class, type->Name())) ++eligible_before;
			}
			if (eligible_before >= max_count) continue;
		}

		switch (category) {
		case 0: product *= plant->Class->InfantryCostBonus; break;
		case 1: product *= plant->Class->UnitsCostBonus; break;
		case 2: product *= plant->Class->AircraftCostBonus; break;
		case 3: product *= plant->Class->BuildingsCostBonus; break;
		case 4: product *= plant->Class->DefensesCostBonus; break;
		}
	}
	double type_multiplier = yr_ext_techno_factory_plant_multiplier(type);
	return (float)(1.0 - ((1.0 - product) * type_multiplier));
}

// Units_RepairRate (Phobos BuildingClass_Mission_Repair_UnitRepair): the
// building type overrides the rules repair rate.
double YR_Ext_Units_Repair_Rate(TechnoTypeClass const *type, double fallback)
{
	return type ? yr_ext_building_units_repair_rate(type, fallback) : fallback;
}

// AttackMove.IgnoreWeaponCheck (Phobos TechnoTypeClass_CanAttackMove_IgnoreWeapon):
// the weapon check before the PreventAttackMove check is skipped when on.
int YR_Ext_AttackMove_Ignore_Weapon_Check(void)
{
	return yr_ext_attack_move_ignore_weapon_check();
}

// CurleyShuffle: the aircraft type's override of the rules value, read at the
// four places AircraftClass::Do_MISSION_ATTACK uses it (Phobos's four hooks).
int YR_Ext_Aircraft_CurleyShuffle(TechnoClass *techno, int fallback)
{
	return techno ? yr_ext_aircraft_curley_shuffle(techno->Techno_Type_Class(), fallback) : fallback;
}

// HarvesterDumpRate: the unit type's dump rate at the unload animation stage.
double YR_Ext_Harvester_Dump_Rate(TechnoClass *techno, double fallback)
{
	return techno ? yr_ext_unit_harvester_dump_rate(techno->Techno_Type_Class(), fallback) : fallback;
}

// HarvesterLoadRate: the unit type's load rate for the harvest animations.
double YR_Ext_Harvester_Load_Rate(TechnoClass *techno, double fallback)
{
	return techno ? yr_ext_unit_harvester_load_rate(techno->Techno_Type_Class(), fallback) : fallback;
}

// Bullet Gravity=: the type's gravity (halved for a floater), else the engine's.
double YR_Ext_Bullet_Gravity(BulletTypeClass const *type, double fallback, int floater)
{
	return type ? yr_ext_bullet_gravity(type, fallback, floater) : fallback;
}

// ClusterScatter.Min/Max for BulletClass::Bullet_Explodes.
int YR_Ext_Bullet_Cluster_Scatter(BulletTypeClass const *type)
{
	int minimum = 256, maximum = 512;
	yr_ext_bullet_cluster_scatter_bounds(type, &minimum, &maximum);
	return maximum <= minimum ? minimum : Random_Pick(minimum, maximum);
}

// BulletType AAOnly: the weapon can only engage air targets.
int YR_Ext_Bullet_AA_Only(BulletTypeClass const *type)
{
	return type ? yr_ext_bullet_aa_only(type) : 0;
}

// MissileSafetyAltitude: the type's altitude, else the rules value.
int YR_Ext_Bullet_Safety_Altitude(BulletTypeClass const *type, int fallback)
{
	return type ? yr_ext_bullet_safety_altitude(type, fallback) : fallback;
}

// Parallel AI queues: the factory a house is producing from, per category,
// keyed at the Factory_AI entry and cleared when the product exits.
void YR_Ext_House_Factory_Claim(HouseClass *house, BuildingClass *factory)
{
	if (!house || !factory || !factory->Class) return;
	int category = -1;
	switch (factory->Class->ToBuild) {
	case RTTI_BUILDINGTYPE: category = 0; break;
	case RTTI_UNITTYPE: category = factory->Class->Naval ? 2 : 1; break;
	case RTTI_INFANTRYTYPE: category = 3; break;
	case RTTI_AIRCRAFTTYPE: category = 4; break;
	default: return;
	}
	yr_ext_house_factory_claim(house, category, factory);
}

void YR_Ext_House_Factory_Clear(HouseClass *house, BuildingClass *factory, TechnoClass *product)
{
	if (!house || !factory || !product) return;
	int category = -1;
	switch (product->Fetch_RTTI()) {
	case RTTI_BUILDING: category = 0; break;
	case RTTI_UNIT: category = ((UnitClass *)product)->Class->Naval ? 2 : 1; break;
	case RTTI_INFANTRY: category = 3; break;
	case RTTI_AIRCRAFT: category = 4; break;
	default: return;
	}
	yr_ext_house_factory_clear(house, category, factory);
}

void YR_Ext_House_Factory_Destroyed(BuildingClass *factory)
{
	if (!factory) return;
	yr_ext_house_factory_destroyed(factory);
	yr_ext_building_factory_owner_forget(factory);
}

namespace {

TechnoTypeClass *find_build_limit_type(char const *name)
{
	if (!name || !*name) return NULL;
	for (int i = 0; i < BuildingTypes.Count(); ++i)
		if (BuildingTypes[i] && stricmp(BuildingTypes[i]->Name(), name) == 0) return BuildingTypes[i];
	for (int i = 0; i < UnitTypes.Count(); ++i)
		if (UnitTypes[i] && stricmp(UnitTypes[i]->Name(), name) == 0) return UnitTypes[i];
	for (int i = 0; i < InfantryTypes.Count(); ++i)
		if (InfantryTypes[i] && stricmp(InfantryTypes[i]->Name(), name) == 0) return InfantryTypes[i];
	for (int i = 0; i < AircraftTypes.Count(); ++i)
		if (AircraftTypes[i] && stricmp(AircraftTypes[i]->Name(), name) == 0) return AircraftTypes[i];
	return NULL;
}

int build_limit_count_owned(HouseClass *house, TechnoTypeClass *type)
{
	if (!house || !type) return -1;
	int const id = type->Fetch_Heap_ID();
	if (id < 0) return -1;
	switch (type->Fetch_RTTI()) {
	case RTTI_BUILDINGTYPE: return house->BQuantity.Value(id);
	case RTTI_UNITTYPE: return house->UQuantity.Value(id);
	case RTTI_INFANTRYTYPE: return house->IQuantity.Value(id);
	case RTTI_AIRCRAFTTYPE: return house->AQuantity.Value(id);
	default: return -1;
	}
}

int build_limit_owned(void *context, char const *name, int include_deploy,
	                  char const *const *upgrade_targets, int target_count, int *supported)
{
	if (supported) *supported = 0;
	HouseClass *house = (HouseClass *)context;
	TechnoTypeClass *type = find_build_limit_type(name);
	if (!house || !type) return 0;
	if (target_count > 0) {
		int count = 0;
		for (int target_index = 0; target_index < target_count; ++target_index) {
			BuildingTypeClass *target = NULL;
			char const *target_name = upgrade_targets[target_index];
			for (int i = 0; target_name && i < BuildingTypes.Count(); ++i)
				if (BuildingTypes[i] && stricmp(BuildingTypes[i]->Name(), target_name) == 0) {
					target = BuildingTypes[i];
					break;
				}
			if (!target) return 0;
			for (int i = 0; i < house->Buildings.Count(); ++i) {
				BuildingClass *building = house->Buildings[i];
				if (!building || !building->UpgradeLevel || building->Class != target) continue;
				for (int slot = 0; slot < BUILDING_UPGRADE_MAX; ++slot)
					if (building->Upgrades[slot] == type) ++count;
			}
		}
		if (supported) *supported = 1;
		return count;
	}
	int count = build_limit_count_owned(house, type);
	if (count < 0) return 0;
	if (include_deploy) {
		if (type->DeploysInto) {
			int deployed = build_limit_count_owned(house, type->DeploysInto);
			if (deployed < 0) return 0;
			count += deployed;
		}
		if (type->UndeploysInto) {
			int undeployed = build_limit_count_owned(house, type->UndeploysInto);
			if (undeployed < 0) return 0;
			count += undeployed;
		}
	}
	if (supported) *supported = 1;
	return count;
}

int build_limit_queued(void *context, char const *name, int *supported)
{
	if (supported) *supported = 0;
	HouseClass *house = (HouseClass *)context;
	TechnoTypeClass *type = find_build_limit_type(name);
	if (!house || !type) return 0;
	for (int i = 0; i < Factories.Count(); ++i) {
		FactoryClass *factory = Factories[i];
		// BuildLimitGroupUpgradeCheck uses FindByOwnerAndProduct, which is a
		// presence check over CountTotal and therefore includes an active item.
		if (factory && factory->Get_House() == house && factory->Total(type) > 0) {
			if (supported) *supported = 1;
			return 1;
		}
	}
	if (supported) *supported = 1;
	return 0;
}

int build_limit_remove_queue(void *context, char const *name, int count)
{
	HouseClass *house = (HouseClass *)context;
	TechnoTypeClass *type = find_build_limit_type(name);
	if (!house || !type) return 0;
	int build_category = 0;
	if (type->Fetch_RTTI() == RTTI_BUILDINGTYPE)
		build_category = ((BuildingTypeClass *)type)->BuildCat;
	FactoryClass *factory = house->Fetch_Factory(type->Fetch_RTTI(), type->Naval, build_category);
	if (!factory) return 1;
	int queued = factory->Total(type);
	if (count >= 0 && queued > count) queued = count;
	for (int i = 0; i < queued; ++i) factory->Remove_From_Queue(type);
	return 1;
}

} // namespace

// Class-A-cached BuildLimitGroup rules feed the same owned, queue and removal
// behavior used by Phobos's HouseExt check, through vendor-decomp APIs only.
int YR_Ext_House_Can_Build_Group(HouseClass *house, TechnoTypeClass *type, int include_queued)
{
	int handled = 0;
	int result = yr_ext_build_limit_group(type, house, build_limit_owned,
		build_limit_queued, build_limit_remove_queue, include_queued, &handled);
	return handled ? result : 0;
}

// Ares-documented alternate prerequisite lists. The host parses the type's
// side-table INI values; this adapter resolves each documented BuildingType
// against verified engine registries and owned/installed building upgrades.
static int YR_Ext_Prerequisite_Building_Owned(void *context, char const *name)
{
	HouseClass *house = (HouseClass *)context;
	if (!house || !name || !*name) return -1;
	StructType index = BuildingTypeClass::From_Name(name);
	if (index == STRUCT_NONE || index < STRUCT_FIRST || index >= BuildingTypes.Count()) {
		extern int Yr_Mod_Prereq_Resolve_Any_Group(char const *);
		extern int Yr_Mod_Prereq_House_Has_Group(HouseClass const *, int);
		int gid = Yr_Mod_Prereq_Resolve_Any_Group(name);
		if (gid < 0) {
			TypeList<int> const *group = NULL;
			switch (gid) {
			case -1: group = &Rule->PrerequisitePower; break;
			case -2: group = &Rule->PrerequisiteFactory; break;
			case -3: group = &Rule->PrerequisiteBarracks; break;
			case -4: group = &Rule->PrerequisiteRadar; break;
			case -5: group = &Rule->PrerequisiteTech; break;
			case -6: group = &Rule->PrerequisiteProc; break;
			default: break;
			}
			if (group) {
				for (int j = 0; j < group->Count(); ++j)
					if (house->ABQuantity.Value((*group)[j]) > 0) return 1;
				if (gid == -6 && Rule->PrerequisiteProcAlternate &&
					house->AUQuantity.Value(Rule->PrerequisiteProcAlternate->HeapID) > 0) return 1;
			}
			return Yr_Mod_Prereq_House_Has_Group(house, gid) ? 1 : 0;
		}
		UnitType u = UnitTypeClass::From_Name(name);
		if (u != UNIT_NONE && u >= UNIT_FIRST && u < UnitTypes.Count())
			return house->AUQuantity.Value(u) > 0 ? 1 : 0;
		InfantryType inf = InfantryTypeClass::From_Name(name);
		if (inf != INFANTRY_NONE && inf >= INFANTRY_FIRST && inf < InfantryTypes.Count())
			return house->AIQuantity.Value(inf) > 0 ? 1 : 0;
		AircraftType ac = AircraftTypeClass::From_Name(name);
		if (ac != AIRCRAFT_NONE && ac >= AIRCRAFT_FIRST && ac < AircraftTypes.Count())
			return house->AAQuantity.Value(ac) > 0 ? 1 : 0;
		if (ra2port_mod_active()) return 0;
		return -1;
	}
	BuildingTypeClass *required = BuildingTypes[index];
	if (!required) return -1;
	if (required->PowersUpBuilding[0] == '\0')
		return house->ABQuantity.Value(index) > 0 ? 1 : 0;
	for (int i = house->Buildings.Count() - 1; i >= 0; --i) {
		BuildingClass *building = house->Buildings[i];
		if (!building || building->House != house || building->IsInLimbo || !building->IsOn) continue;
		if (building->Get_Mission() == MISSION_DECONSTRUCTION || building->MissionQueue == MISSION_DECONSTRUCTION) continue;
		for (int level = 0; level < BUILDING_UPGRADE_MAX; ++level)
			if (building->Upgrades[level] == required) return 1;
	}
	return 0;
}

static bool YR_Ext_House_Default_Prerequisites(HouseClass *house, TechnoTypeClass *type)
{
	extern int Yr_Mod_Prereq_House_Has_Group(HouseClass const *, int);
	TypeList<int> const &pre = type->Prerequisite;
	for (int i = 0; i < pre.Count(); ++i) {
		TypeList<int> const *group = 0;
		switch (pre[i]) {
		case -1: group = &Rule->PrerequisitePower; break;
		case -2: group = &Rule->PrerequisiteFactory; break;
		case -3: group = &Rule->PrerequisiteBarracks; break;
		case -4: group = &Rule->PrerequisiteRadar; break;
		case -5: group = &Rule->PrerequisiteTech; break;
		case -6: group = &Rule->PrerequisiteProc; break;
		default: {
			if (pre[i] < 0) {
				if (!Yr_Mod_Prereq_House_Has_Group(house, pre[i])) return false;
				continue;
			}
			int owned = pre[i] < BuildingTypes.Count()
				? YR_Ext_Prerequisite_Building_Owned(house, BuildingTypes[pre[i]]->Name()) : -1;
			if (owned <= 0) return false;
			continue;
		}
		}
		bool found = false;
		for (int j = 0; j < group->Count(); ++j)
			if (house->ABQuantity.Value((*group)[j]) > 0) { found = true; break; }
		if (pre[i] == -6 && Rule->PrerequisiteProcAlternate &&
			house->AUQuantity.Value(Rule->PrerequisiteProcAlternate->HeapID) > 0) found = true;
		if (!found && Yr_Mod_Prereq_House_Has_Group(house, pre[i])) found = true;
		if (!found) return false;
	}
	return true;
}

int YR_Ext_House_Prerequisite_Alternatives(HouseClass const *house, TechnoTypeClass const *type)
{
	int result = yr_ext_prerequisite_alternatives(type, (void *)house, YR_Ext_Prerequisite_Building_Owned);
	if (result || !house || house->Is_Human_Player() ||
		!yr_ext_ini_has(type, "Prerequisite.Lists") || yr_ext_ini_int((void *)type, "Prerequisite.Lists", 0) <= 0)
		return result;
	return YR_Ext_House_Default_Prerequisites((HouseClass *)house, (TechnoTypeClass *)type) ? 1 : -1;
}

int YR_Ext_House_Prerequisite_Stolen_Techs(HouseClass const *house, TechnoTypeClass const *type)
{
	return yr_ext_prerequisite_stolen_techs(type, house);
}

static int YR_Ext_Factory_Owner_Resolve(void *, char const *name)
{
	if (!name || !*name) return -1;
	HousesType owner = HouseTypeClass::From_Name(name);
	return owner >= HOUSE_FIRST && owner < HouseTypes.Count() && owner < 32 ? (int)owner : -1;
}

int YR_Ext_House_Factory_Owners(HouseClass const *house, TechnoTypeClass const *type)
{
	if (!house || !type) return -1;
	if (!yr_ext_factory_owners_configured(type)) return 1;
	int origins[256];
	int count = 0;
	unsigned int plans = yr_ext_house_factory_plan_mask(house);
	for (int i = 0; i < house->Buildings.Count(); ++i) {
		BuildingClass *building = house->Buildings[i];
		if (!building || building->House != house || building->IsInLimbo || !building->Class) continue;
		int origin = yr_ext_building_factory_owner(building);
		if (origin < 0 || origin >= 32) {
			if (building->Class->Is_Factory() || yr_ext_ini_bool(building->Class, "FactoryOwners.HasAllPlans", 0)) return -1;
			continue;
		}
		if (building->Class->Is_Factory()) {
			if (count >= 256) return -1;
			origins[count++] = origin;
		}
		if (yr_ext_ini_bool(building->Class, "FactoryOwners.HasAllPlans", 0))
			plans |= (1u << origin);
		for (int level = 0; level < BUILDING_UPGRADE_MAX; ++level)
			if (building->Upgrades[level] &&
				yr_ext_ini_bool((void *)building->Upgrades[level], "FactoryOwners.HasAllPlans", 0))
				plans |= (1u << origin);
	}
	return yr_ext_factory_owners_allowed(type, origins, count, plans,
		type->Fetch_RTTI() == RTTI_BUILDINGTYPE, house->Is_Human_Player() ? 0 : 1,
		YR_Ext_Factory_Owner_Resolve, 0);
}

void YR_Ext_Building_Factory_Owner_Initialized(BuildingClass *building)
{
	if (!building || !building->House) return;
	yr_ext_building_factory_owner_register(building, (int)building->House->Class->House);
}

void YR_Ext_Building_Factory_Owner_Captured(BuildingClass *building, HouseClass *newowner)
{
	if (!building || !newowner) return;
	yr_ext_building_factory_owner_capture(building, building->Class, newowner);
	for (int i = 0; i < BUILDING_UPGRADE_MAX; ++i)
		if (building->Upgrades[i]) yr_ext_building_factory_owner_capture(building, building->Upgrades[i], newowner);
}

void YR_Ext_Building_Steal_Tech(BuildingClass *building, HouseClass *house)
{
	if (building && house && yr_ext_building_steal_tech(building->Class, house) > 0)
		house->IsRecalcNeeded = true;
}

int YR_Ext_House_Negative_Prerequisites(HouseClass const *house, TechnoTypeClass const *type)
{
	return yr_ext_negative_prerequisites(type, (void *)house, YR_Ext_Prerequisite_Building_Owned);
}

int YR_Ext_House_Required_Theater(TechnoTypeClass const *type)
{
	static char const *names[] = { "TEMPERATE", "SNOW", "URBAN", "DESERT", "NEWURBAN", "LUNAR" };
	if (!Scen || Scen->Theater < THEATER_FIRST || Scen->Theater >= THEATER_COUNT) return -1;
	return yr_ext_required_theater(type, names[Scen->Theater]);
}

// Dumps one type's INI section into the host table: the generic half of the
// class-A conversion (tools/ini_converter.py proposes the rows). The host owns
// the typed parsing; this only reads every entry of the section.
void YR_Ext_Ini_Loaded(void *object, char const *name, void *ini_ptr)
{
	if (!object || !name || !ini_ptr) return;
	INIClass *ini = (INIClass *)ini_ptr;
	int count = ini->Entry_Count(name);
	for (int i = 0; i < count; ++i) {
		char const *key = ini->Get_Entry(name, i);
		char buffer[512];
		ini->Get_String(name, key, "", buffer, sizeof(buffer));
		yr_ext_ini_store(object, key, buffer);
	}
}

namespace {

// Makes one anim attached to the techno, or null when the name is unknown.
AnimClass *make_attached_anim(void *techno, char const *name)
{
	int index = AnimTypeClass::From_Name(name);
	if (index < 0 || index >= AnimTypes.Count()) return NULL;
	AnimTypeClass *type = AnimTypes[index];
	if (!type) return NULL;
	AnimClass *made = new AnimClass(type, ((TechnoClass *)techno)->Center_Coord(), 0, 1, ShapeFlags_Type(0x600), 0, false);
	made->Attach_To((ObjectClass *)techno);
	return made;
}

}  // namespace

void drain_pending_anims(void)
{
	while (yr_ext_pending_anim_count() > 0) {
		int remove = 0;
		char name[128];
		void *anim = NULL;
		void *techno = yr_ext_pending_anim_take(&remove, name, sizeof(name), &anim);
		if (!techno) break;
		if (remove == 1) {
			if (anim) delete (AnimClass *)anim;
			continue;
		}
		AnimClass *made = make_attached_anim(techno, name);
		if (remove == 2) continue;   // a one-shot: it ends and deletes itself
		if (made) yr_ext_pending_anim_created(techno, name, made);
	}
}

void YR_Ext_Techno_AI(TechnoClass *techno)
{
	if (!techno) return;
	TechnoTypeClass const *tt = techno->Techno_Type_Class();
	if (!tt) return;
	yr_ext_techno_ai(techno, tt, tt->Name());
	if (!techno->IsActive || techno->IsInLimbo) return;
	// DiscardOn=: the engine state the model needs, read here. Only what the
	// pinned subset really has is passed; health ratio, target range, harvesting
	// and the infantry sequence stay deferred (docs/subsystems/wave2-techno.md).
	if (yr_ext_techno_has_effects(techno)) {
		CellClass *cell = techno->Get_Cell_Ptr();
		FootClass *foot = techno->Is_Foot() ? static_cast<FootClass *>(techno) : NULL;
		int moving = (foot && foot->Locomotion && foot->Locomotion->Is_Really_Moving_Now()) ? 1 : 0;
		HouseClass *owner = techno->Owner_HouseClass();
		yr_ext_techno_discard(techno, moving, 0, 0, 0, 0, 0, 0, 0, techno->Ammo, 1.0,
		                      cell ? Name_From_Land(cell->Land_Type()) : "",
		                      MissionClass::Mission_Name(techno->Get_Mission()),
		                      owner && owner->IsHuman ? 1 : 0,
		                      techno->Fetch_RTTI() == RTTI_INFANTRY ? 1 : 0, "", 0, 0);
	}
	drain_pending_anims();
	if (!yr_ext_techno_trails_count(techno)) return;
	Coord here = techno->Center_Coord();
	yr_ext_techno_trails_update(techno, here.X, here.Y, here.Z);
}

// LaserTrail's draw (Phobos LaserTrailClass::Draw): the recorded positions
// joined as age-faded depth-shaded lines, honoring type Thickness (clamped 1..4)
// and skipping segments outside the viewport.
void YR_Ext_Techno_Draw_Trails(TechnoClass *techno)
{
	if (!techno || !TacticalMap || !DSurface::Composite) return;
	int count = yr_ext_techno_trails_count(techno);
	Rect const &vb = DSurface::ViewBounds;
	for (int index = 0; index < count; ++index) {
		int house_color = 0, red = 0, green = 0, blue = 0;
		if (!yr_ext_techno_trail_info(techno, index, &house_color, &red, &green, &blue)) continue;
		if (house_color && techno->House) {
			red = techno->House->RemapColorRGB.Get_Red();
			green = techno->House->RemapColorRGB.Get_Green();
			blue = techno->House->RemapColorRGB.Get_Blue();
		}
		int thickness = 1, fade_dur = 12;
		yr_ext_techno_trail_style(techno, index, &thickness, &fade_dur);
		if (thickness < 1) thickness = 1;
		if (thickness > 4) thickness = 4;
		if (fade_dur < 1) fade_dur = 1;
		int points = yr_ext_techno_trail_points(techno, index);
		bool have_previous = false;
		Point2D previous;
		int prev_depth = 0;
		for (int point = 0; point < points; ++point) {
			int x = 0, y = 0, z = 0;
			if (!yr_ext_techno_trail_point(techno, index, point, &x, &y, &z)) continue;
			Point2D pixel_point;
			TacticalMap->Coord_To_Pixel(Coord(x, y, z), pixel_point);
			int depth = -Tactical::Z_Lepton_To_Pixel(z) - 2;
			if (have_previous) {
				int age = yr_ext_techno_trail_point_age(techno, index, point);
				bool prev_out = previous.X < vb.X - 4 || previous.X >= vb.X + vb.Width + 4 ||
				                previous.Y < vb.Y - 4 || previous.Y >= vb.Y + vb.Height + 4;
				bool curr_out = pixel_point.X < vb.X - 4 || pixel_point.X >= vb.X + vb.Width + 4 ||
				                pixel_point.Y < vb.Y - 4 || pixel_point.Y >= vb.Y + vb.Height + 4;
				if (!(prev_out && curr_out)) {
					float fade = 1.0f - (float)age / (float)(fade_dur + 1);
					if (fade < 0.15f) fade = 0.15f;
					if (fade > 1.0f) fade = 1.0f;
					int pixel = DSurface::Build_Hicolor_Pixel(
						(int)(red * fade), (int)(green * fade), (int)(blue * fade));
					DSurface::Composite->Draw_Depth_Shaded_Line(vb, previous, pixel_point, pixel, prev_depth, depth);
					if (thickness >= 2) {
						DSurface::Composite->Draw_Depth_Shaded_Line(
							vb, Point2D(previous.X + 1, previous.Y), Point2D(pixel_point.X + 1, pixel_point.Y),
							pixel, prev_depth, depth);
					}
					if (thickness >= 3) {
						DSurface::Composite->Draw_Depth_Shaded_Line(
							vb, Point2D(previous.X, previous.Y + 1), Point2D(pixel_point.X, pixel_point.Y + 1),
							pixel, prev_depth, depth);
					}
					if (thickness >= 4) {
						DSurface::Composite->Draw_Depth_Shaded_Line(
							vb, Point2D(previous.X - 1, previous.Y), Point2D(pixel_point.X - 1, pixel_point.Y),
							pixel, prev_depth, depth);
					}
				}
			}
			previous = pixel_point;
			prev_depth = depth;
			have_previous = true;
		}
	}
}

// The shield bar (Phobos DrawShieldBar): the same pip row and step as the
// health pips, with the shield type's PIPS.SHP frames, the fill count from the
// shield strength and BracketDelta. start is the row's first pip position.
void YR_Ext_Shield_Pips(TechnoClass *techno, Point2D const &start, int length, int step_x, int step_y,
                        int is_building, Rect const &cliprect)
{
	if (!techno || length <= 0 || !Rule || !LogicalSurface || !NormalDrawer) return;
	int filled = 0, frame = 0, empty_frame = 0, delta = 0;
	if (!yr_ext_shield_pips(techno, is_building, length, Rule->ConditionYellow, Rule->ConditionRed,
	                        &filled, &frame, &empty_frame, &delta)) return;
	Point2D origin = start + Point2D(0, delta);
	ShapeSet const *shapes = (ShapeSet const *)ObjectTypeClass::PipShapes;
	if (!shapes) return;
	for (int i = 0; i < filled; ++i)
		Draw_Shape(*LogicalSurface, *NormalDrawer, shapes, frame, origin + Point2D(step_x * i, step_y * i),
		           cliprect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER));
	if (!is_building) return;
	for (int i = filled; i < length; ++i)
		Draw_Shape(*LogicalSurface, *NormalDrawer, shapes, empty_frame, origin + Point2D(step_x * i, step_y * i),
		           cliprect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER));
}

int YR_Ext_Techno_Damage(TechnoClass *techno, TechnoClass *source, int damage)
{
	return techno ? yr_ext_techno_damage(techno, source, damage) : damage;
}

int YR_Ext_Warhead_Has_Crit(WarheadTypeClass const *warhead)
{
	return warhead ? yr_ext_warhead_has_crit(warhead) : 0;
}

int YR_Ext_Techno_Damage_Warhead(TechnoClass *techno, TechnoClass *source,
                                 WarheadTypeClass const *warhead, int damage, int crit_roll)
{
	if (!techno) return damage;
	if (warhead) {
		extern int Yr_Mod_Combat_Check_Immunity(TechnoClass const *, WarheadTypeClass const *);
		if (Yr_Mod_Combat_Check_Immunity(techno, warhead)) return 0;

		TechnoTypeClass const *tt = techno->Techno_Type_Class();
		double health_frac = (tt && tt->MaxStrength > 0) ? (double)techno->Strength / (double)tt->MaxStrength : 1.0;
		int in_air = techno->In_Air() ? 1 : 0;
		int is_neutral = (techno->House && techno->House->Class && techno->House->Class->IsMultiplayPassive) ? 1 : 0;
		if (!yr_ext_warhead_can_affect_target(warhead, health_frac, in_air, is_neutral)) return 0;

		if (source && source->House && techno->House) {
			int is_owner = (source->House == techno->House) ? 1 : 0;
			int is_ally = (is_owner || source->House->Is_Ally(techno->House)) ? 1 : 0;
			int is_enemy = is_ally ? 0 : 1;
			if (!yr_ext_warhead_affects_house(warhead, is_owner, is_ally)) return 0;
			double rel_mult = yr_ext_warhead_house_damage_mult(warhead, is_owner, is_ally && !is_owner ? 1 : 0, is_enemy, source->Berzerk ? 1 : 0);
			if (rel_mult != 1.0 && damage > 0) {
				damage = (int)((double)damage * rel_mult);
				if (damage < 0) damage = 0;
			}
		}

		int hit_flags = yr_ext_warhead_hit_flags(warhead);
		if (hit_flags) {
			if ((hit_flags & 1) && techno->Disguised) {
				techno->ClearDisguise();
			}
			if ((hit_flags & 2) && techno->MindControlledBy && techno->MindControlledBy->CaptureManager) {
				techno->MindControlledBy->CaptureManager->FreeUnit(techno);
			}
			if ((hit_flags & 4) && techno->Cloak != 0) {
				techno->Do_Uncloak(false);
			}
		}
	}
	if (warhead && crit_roll < 10000) {
		int kind = -1;
		switch (techno->Fetch_RTTI()) {
		case RTTI_INFANTRY: kind = 0; break;
		case RTTI_UNIT: kind = 1; break;
		case RTTI_BUILDING: kind = 2; break;
		case RTTI_AIRCRAFT: kind = 3; break;
		default: break;
		}
		if (kind >= 0 && !yr_ext_warhead_crit_affects(warhead, kind)) crit_roll = 10000;
	}
	return yr_ext_techno_damage_ex(techno, source, warhead, damage, crit_roll);
}

void YR_Ext_Techno_Post_Damage(TechnoClass *target, TechnoClass *source,
                               WarheadTypeClass const *warhead, int destroyed)
{
	if (!target) return;
	if (warhead) {
		int reveal = 0, gap = 0;
		if (yr_ext_warhead_reveal_gap(warhead, &reveal, &gap)) {
			Coord c = target->Center_Coord();
			if (reveal > 0 && source && source->House) {
				Map.RevealArea2(&c, reveal, source->House, false, false, false, false, false);
			}
			if (gap > 0) {
				Map.Shroud_Gap_Area(c, gap);
			}
		}
		static int s_return_wh_depth = 0;
		if (source && source->IsActive && !source->IsInLimbo && source->Strength > 0 && s_return_wh_depth < 2) {
			char ret_name[64];
			int ret_dmg = 0;
			double ret_chance = 1.0;
			if (yr_ext_warhead_return_info(warhead, ret_name, sizeof(ret_name), &ret_dmg, &ret_chance) && ret_dmg > 0) {
				bool fire = (ret_chance >= 1.0) || (ret_chance > 0.0 && Random_Pick(0, 9999) < (int)(ret_chance * 10000.0));
				if (fire) {
					WarheadTypeClass *ret_wh = NULL;
					for (int i = 0; i < Warheads.Count(); ++i) {
						if (Warheads[i] && stricmp(Warheads[i]->Name(), ret_name) == 0) { ret_wh = Warheads[i]; break; }
					}
					if (ret_wh) {
						++s_return_wh_depth;
						source->Take_Damage(ret_dmg, 0, ret_wh, target, false, true, target->House);
						--s_return_wh_depth;
					}
				}
			}
		}
	}
	{
		extern void Yr_Mod_Combat_Post_Hit(TechnoClass *, WarheadTypeClass const *, TechnoClass *, int);
		Yr_Mod_Combat_Post_Hit(target, warhead, source, destroyed);
	}
}

void YR_Ext_Anim_Create_Unit(AnimClass *anim)
{
	if (!anim || !anim->Type) return;
	char const *unit_name = yr_ext_ini_string(anim->Type, "CreateUnit");
	if (!unit_name || !*unit_name || stricmp(unit_name, "none") == 0 || stricmp(unit_name, "<none>") == 0) return;

	HouseClass *owner = anim->Owner;
	if (!owner) {
		HousesType ht = HouseTypeClass::From_Name("Neutral");
		if (ht >= 0) owner = House_From_HousesType(ht);
	}
	if (!owner) return;

	Coord pos = anim->Center_Coord();
	for (int i = 0; i < UnitTypes.Count(); ++i) {
		if (UnitTypes[i] && stricmp(UnitTypes[i]->Name(), unit_name) == 0) {
			UnitClass *u = new UnitClass(UnitTypes[i], owner);
			if (u && !u->Unlimbo(pos, DIR_N)) delete u;
			return;
		}
	}
	for (int i = 0; i < InfantryTypes.Count(); ++i) {
		if (InfantryTypes[i] && stricmp(InfantryTypes[i]->Name(), unit_name) == 0) {
			InfantryClass *inf = new InfantryClass(InfantryTypes[i], owner);
			if (inf && !inf->Unlimbo(pos, DIR_N)) delete inf;
			return;
		}
	}
}

int YR_Ext_Warhead_Post_Damage(TechnoClass *source, WarheadTypeClass const *warhead)
{
	if (!warhead) return 0;
	if (source && source->House) {
		int money = yr_ext_warhead_transact_money(warhead);
		if (money > 0) source->House->Refund_Money(money);
		else if (money < 0) source->House->Spend_Money(-money);
	}
	return yr_ext_warhead_nonprovocative(warhead);
}

int YR_Ext_Techno_Speed(FootClass *foot, int speed)
{
	return foot ? yr_ext_techno_speed(foot, speed) : speed;
}

// ---- weapon extensions (yr/glue/yr_weapon.hpp) ------------------------------------
int YR_Ext_Weapon_LaserThickness(WeaponTypeClass const *weapon, int fallback)
{
	return weapon ? yr_ext_weapon_laser_thickness(weapon, fallback) : fallback;
}

int YR_Ext_Weapon_SingleColor(WeaponTypeClass const *weapon)
{
	return weapon ? yr_ext_weapon_single_color(weapon) : 0;
}

int YR_Ext_Weapon_BurstDelay(WeaponTypeClass const *weapon, int burst_index)
{
	return weapon ? yr_ext_weapon_burst_delay(weapon, burst_index) : -1;
}

int YR_Ext_Weapon_ROF_Random_Delay(WeaponTypeClass const *weapon)
{
	int minimum = 0;
	int maximum = 2;
	yr_ext_weapon_rof_random_delay(weapon, &minimum, &maximum);
	return minimum >= maximum ? minimum : Random_Pick(minimum, maximum);
}

// Phobos DiskLaser_Circle changes the shared 16-point table when the firing
// weapon's type radius changes. Update it at the start of each DiskLaser AI,
// where the exact weapon pointer is available (no saved-class state added).
void YR_Ext_DiskLaser_Radius(WeaponTypeClass const *weapon)
{
	static double const cosine[16] = {
		0.0, 0.37460659341591196, 0.7071067811865474, 0.9205048534524403,
		1.0, 0.9271838545667874, 0.7071067811865476, 0.3907311284892737,
		0.0, -0.37460659341591207, -0.7071067811865475, -0.9205048534524404,
		-1.0, -0.9271838545667874, -0.5735764363510464, -0.22495105434386525
	};
	static double const sine[16] = {
		-1.0, -0.9271838545667874, -0.7071067811865477, -0.3907311284892739,
		0.0, 0.374606593415912, 0.7071067811865476, 0.9205048534524404,
		1.0, 0.9271838545667874, 0.7071067811865476, 0.39073112848927377,
		0.0, -0.37460659341591207, -0.8191520442889916, -0.9743700647852351
	};
	double radius = weapon ? yr_ext_weapon_disk_laser_radius(weapon, 240.0) : 240.0;
	static double last_radius = 240.0;
	if (radius == last_radius) return;
	for (int i = 0; i < 16; ++i) {
		DiskLaserClass::DrawCoords[i].X = (int)(cosine[i] * radius);
		DiskLaserClass::DrawCoords[i].Y = (int)(sine[i] * radius);
	}
	last_radius = radius;
}

int YR_Ext_Weapon_ExtraWarhead(WeaponTypeClass const *weapon, int weapon_damage, int *damage, int *full);
char const *YR_Ext_Weapon_ExtraWarheadName(WeaponTypeClass const *weapon, int index);

// One ExtraWarheads decision and the engine's application of it at Detonate's
// end (Phobos BulletExt::DetonateExtras): the warhead is resolved by name in the
// engine's own array, the damage is the override or the weapon's, and
// MapClass::DamageArea applies it like the main hit.
void YR_Ext_Bullet_Extra_Warheads(BulletClass *bullet, Coord const &coord, TechnoClass *firer)
{
	if (!bullet || !bullet->WeaponType) return;
	int damage = 0, full = 1;
	int extra = YR_Ext_Weapon_ExtraWarhead(bullet->WeaponType, bullet->WeaponType->Attack, &damage, &full);
	if (extra < 0) return;
	char const *name = YR_Ext_Weapon_ExtraWarheadName(bullet->WeaponType, extra);
	WarheadTypeClass *warhead = NULL;
	for (int i = 0; name && *name && i < Warheads.Count(); ++i)
		if (Warheads[i] && !stricmp(Warheads[i]->Name(), name)) { warhead = Warheads[i]; break; }
	if (!warhead) {
		fprintf(stderr, "ext: extra warhead %s not found\n", name ? name : "");
		return;
	}
	// FullDetonation=no has no exact equivalent here (the reconstruction has no
	// WarheadTypeClass::DetonateAt): DamageArea is the first cut for both.
	Map.DamageArea(coord, damage, firer, warhead, true,
	               firer ? firer->House : NULL);
}

int YR_Ext_Weapon_ExtraWarhead(WeaponTypeClass const *weapon, int weapon_damage, int *damage, int *full)
{
	if (!weapon) return -1;
	double dice0 = Random_Pick(0, 9999) / 10000.0;
	double dice1 = Random_Pick(0, 9999) / 10000.0;
	return yr_ext_weapon_extra_warhead(weapon, weapon_damage, dice0, dice1, damage, full);
}

char const *YR_Ext_Weapon_ExtraWarheadName(WeaponTypeClass const *weapon, int index)
{
	return weapon ? yr_ext_weapon_extra_warhead_name(weapon, index) : "";
}

int YR_Ext_Techno_ROF(TechnoClass const *techno, int rof)
{
	if (!techno) return rof;
	rof = yr_ext_techno_rof(const_cast<TechnoClass *>(techno), rof);
	{ extern int Yr_Mod_Berserk_ROF(TechnoClass const *, int); rof = Yr_Mod_Berserk_ROF(techno, rof); }
	return rof;
}

int YR_Ext_Techno_Weapon_Range(TechnoClass const *techno, int range)
{
	return techno ? yr_ext_techno_weapon_range(const_cast<TechnoClass *>(techno), range) : range;
}

int YR_Ext_Warhead_Penetrates_IC(WarheadTypeClass const *warhead, int force_shielded)
{
	if (!warhead) return 0;
	int flags = yr_ext_warhead_hit_flags(warhead);
	return (force_shielded ? (flags & 16) : (flags & 8)) ? 1 : 0;
}

int YR_Ext_Weapon_Can_Target(TechnoClass const *firer, WeaponTypeClass const *weapon, TechnoClass const *target)
{
	if (!firer || !weapon || !target) return 1;
	int kind = -1;
	switch (target->Fetch_RTTI()) {
	case RTTI_INFANTRY: kind = 0; break;
	case RTTI_UNIT: kind = 1; break;
	case RTTI_BUILDING: kind = 2; break;
	case RTTI_AIRCRAFT: kind = 3; break;
	default: return 1;
	}
	int is_owner = (firer->House && target->House && firer->House == target->House) ? 1 : 0;
	int is_ally = (is_owner || (firer->House && target->House && firer->House->Is_Ally(target->House))) ? 1 : 0;
	int is_neutral = (target->House && target->House->Class && target->House->Class->IsMultiplayPassive) ? 1 : 0;
	TechnoTypeClass const *tt = target->Techno_Type_Class();
	double hp = (tt && tt->MaxStrength > 0) ? (double)target->Strength / (double)tt->MaxStrength : 1.0;
	int vet = target->Veterancy.Is_Elite() ? 2 : (target->Veterancy.Is_Veteran() ? 1 : 0);
	return yr_ext_weapon_can_target(weapon, kind, is_owner, is_ally, is_neutral, hp, vet, target->IsIronCurtained() ? 1 : 0);
}

int YR_Ext_Techno_Weapons_Disabled(TechnoClass const *techno)
{
	return techno ? yr_ext_techno_weapons_disabled(const_cast<TechnoClass *>(techno)) : 0;
}

int YR_Ext_Techno_CanFire_BridgeChecks(int bridge_mismatch, int target_in_air)
{
    return yr_ext_techno_canfire_bridge_checks(bridge_mismatch, target_in_air);
}

void YR_Ext_Infantry_FireOnce(TechnoClass *techno, WeaponTypeClass *weapon)
{
	if (techno && weapon && techno->Fetch_RTTI() == RTTI_INFANTRY)
		yr_ext_infantry_mark_fire_once((InfantryClass *)techno, weapon);
}

int YR_Ext_Infantry_Consume_FireOnce(InfantryClass *infantry)
{
	return yr_ext_infantry_consume_fire_once_skip(infantry);
}

void YR_Ext_Techno_Destroy(TechnoClass *techno)
{
	if (techno) {
		{ extern void Yr_Mod_Techno_Clear_Temp_Cloak(TechnoClass const *); Yr_Mod_Techno_Clear_Temp_Cloak(techno); }
		yr_ext_techno_destroy(techno);
	}
}

// ---- projectile trajectories (Phobos Straight, first cut) ------------------------
// The bullet's fields cross to the host as plain numbers; the host owns the side
// table and the guidance (yr/glue/yr_trajectory_engine.hpp). Only plain ballistic
// bullets take a trajectory in the first cut: a homing (ROT > 0) or vertical
// bullet keeps the engine's own movement.
namespace {

bool bullet_takes_trajectory(BulletClass *bullet)
{
	return bullet && bullet->Class && bullet->Class->ROT == 0 && !bullet->Class->Vertical;
}

}

void YR_Ext_Bullet_Unlimbo(BulletClass *bullet)
{
	if (!bullet_takes_trajectory(bullet)) return;
	double gravity = YR_Ext_Bullet_Gravity(bullet->Class, bullet->Class->IsFloater ? Get_Floater_Gravity() : (double)Rule->Gravity, bullet->Class->IsFloater ? 1 : 0);
	double vx = bullet->Velocity.X, vy = bullet->Velocity.Y, vz = bullet->Velocity.Z;
	int can_lead = bullet->TarCom && (bullet->TarCom->AbstractFlags & 4) ? 1 : 0;
	Coord target = bullet->TargetCoords;
	yr_ext_bullet_unlimbo_ex(bullet, bullet->Class,
	                         bullet->SourceCoords.X, bullet->SourceCoords.Y, bullet->SourceCoords.Z,
	                         target.X, target.Y, target.Z, can_lead, gravity,
	                         &vx, &vy, &vz);
	bullet->Velocity.X = vx;
	bullet->Velocity.Y = vy;
	bullet->Velocity.Z = vz;
}

int YR_Ext_Bullet_AI(BulletClass *bullet)
{
	if (!bullet || !bullet->Class) return 0;
	double gravity = YR_Ext_Bullet_Gravity(bullet->Class, bullet->Class->IsFloater ? Get_Floater_Gravity() : (double)Rule->Gravity, bullet->Class->IsFloater ? 1 : 0);
	Coord position = bullet->PositionCoord;
	Coord current = bullet->TarCom ? bullet->TarCom->As_Coord() : bullet->TargetCoords;
	int tx = bullet->TargetCoords.X, ty = bullet->TargetCoords.Y, tz = bullet->TargetCoords.Z;
	double vx = bullet->Velocity.X, vy = bullet->Velocity.Y, vz = bullet->Velocity.Z;
	int detonate = yr_ext_bullet_ai(bullet,
	                                position.X, position.Y, position.Z,
	                                current.X, current.Y, current.Z,
	                                gravity, &tx, &ty, &tz, &vx, &vy, &vz);
	bullet->TargetCoords.X = tx;
	bullet->TargetCoords.Y = ty;
	bullet->TargetCoords.Z = tz;
	bullet->Velocity.X = vx;
	bullet->Velocity.Y = vy;
	bullet->Velocity.Z = vz;
	if (!detonate) {
		int subj = yr_ext_bullet_subject_flags(bullet->Class);
		if ((subj & 3) && position != COORD_NONE) {
			Cell bcell = position.As_Cell();
			if (Map.In_Radar(bcell)) {
				int ground = Map.Get_Height_GL(position);
				if (position.Z - ground <= 20) {
					CellClass *cptr = &Map[bcell];
					bool on_water = (cptr->Land_Type() == LAND_WATER || cptr->Land_Type() == LAND_BEACH);
					if (((subj & 2) && on_water) || ((subj & 1) && !on_water)) {
						detonate = 1;
					}
				}
			}
		}
	}
	return detonate;
}

void YR_Ext_Weapon_Feedback(TechnoClass *firer, WeaponTypeClass const *weapon)
{
	if (!firer || !weapon || !firer->IsActive || firer->IsInLimbo || firer->Strength <= 0 || firer->IsBeingWarpedOut()) return;
	static int s_fb_depth = 0;
	if (s_fb_depth >= 2) return;
	char const *fb_name = yr_ext_ini_string(weapon, "FeedbackWeapon");
	if (!fb_name || !*fb_name || stricmp(fb_name, "none") == 0 || stricmp(fb_name, "<none>") == 0) return;
	WeaponTypeClass *fb = NULL;
	for (int i = 0; i < Weapons.Count(); ++i) {
		if (Weapons[i] && stricmp(Weapons[i]->Name(), fb_name) == 0) { fb = Weapons[i]; break; }
	}
	if (!fb || !fb->WarheadPtr || fb->Attack == 0) return;
	++s_fb_depth;
	Explosion_Damage(firer->Center_Coord(), fb->Attack, firer, fb->WarheadPtr, false, firer->House);
	--s_fb_depth;
}

void YR_Ext_Bullet_Load_Begin(BulletClass *bullet)
{
	if (bullet) yr_ext_bullet_load_begin(bullet);
}

void YR_Ext_Bullet_Load_End(BulletClass *bullet)
{
	if (!bullet || !bullet->Class) return;
	Coord position = bullet->PositionCoord;
	Coord target = bullet->TargetCoords;
	yr_ext_bullet_load_end(bullet, bullet->Class,
	                       position.X, position.Y, position.Z,
	                       target.X, target.Y, target.Z);
}

void YR_Ext_Bullet_Destroy(BulletClass *bullet)
{
	if (bullet) yr_ext_bullet_destroy(bullet);
}

// ---- the extension's save block (docs/PHOBOS-PERSISTENCE.md) ----------------------
// The engine's save stream is an IStream; the state itself is the host side's
// (yr_ext_save.hpp). Objects cross this bridge by pointer only; their stable ids
// and type names are the save format's.
namespace {

int save_write_stream(void *context, void const *data, int size)
{
	IStream *stream = (IStream *)context;
	return stream && SUCCEEDED(stream->Write(data, size, NULL));
}

int save_read_stream(void *context, void *data, int size)
{
	IStream *stream = (IStream *)context;
	return stream && SUCCEEDED(stream->Read(data, size, NULL));
}

unsigned long long save_object_id(void *object, void *)
{
	if (!object) return 0;
	int id = ((TechnoClass *)object)->Fetch_ID();
	return id > 0 ? (unsigned long long)(unsigned int)id : 0;
}

char const *save_object_type(void *object, void *)
{
	if (!object) return "";
	TechnoTypeClass const *type = ((TechnoClass *)object)->Techno_Type_Class();
	return type ? type->Name() : "";
}

void *save_find_object(unsigned long long id, void *)
{
	for (int i = 0; i < Units.Count(); ++i)
		if (Units[i] && (unsigned long long)(unsigned int)Units[i]->Fetch_ID() == id) return Units[i];
	for (int i = 0; i < Infantry.Count(); ++i)
		if (Infantry[i] && (unsigned long long)(unsigned int)Infantry[i]->Fetch_ID() == id) return Infantry[i];
	for (int i = 0; i < Buildings.Count(); ++i)
		if (Buildings[i] && (unsigned long long)(unsigned int)Buildings[i]->Fetch_ID() == id) return Buildings[i];
	for (int i = 0; i < Aircraft.Count(); ++i)
		if (Aircraft[i] && (unsigned long long)(unsigned int)Aircraft[i]->Fetch_ID() == id) return Aircraft[i];
	return NULL;
}

// The RadSite section's identities: a site's stable id, the site a saved id
// names, and a cell's coordinates both ways.
unsigned long long save_site_id(void *site, void *)
{
	if (!site) return 0;
	int id = ((AbstractClass *)site)->Fetch_ID();
	return id > 0 ? (unsigned long long)(unsigned int)id : 0;
}

void *save_find_site(unsigned long long id, void *)
{
	for (int i = 0; i < RadSites.Count(); ++i)
		if (RadSites[i] && (unsigned long long)(unsigned int)RadSites[i]->Fetch_ID() == id) return RadSites[i];
	return NULL;
}

int save_cell_xy(void *cell, int *x, int *y, void *)
{
	if (!cell || !x || !y) return 0;
	Cell id = ((CellClass *)cell)->Fetch_CellID();
	*x = id.X;
	*y = id.Y;
	return 1;
}

void *save_cell_at(int x, int y, void *)
{
	return &Map[Cell(x, y)];
}

unsigned long long save_house_id(void *house, void *)
{
	return house ? (unsigned long long)((HouseClass *)house)->HeapID + 1ull : 0ull;
}

void *save_find_house(unsigned long long id, void *)
{
	if (id == 0 || id > 0x10000ull) return NULL;
	for (int i = 0; i < Houses.Count(); ++i)
		if (Houses[i] && (unsigned long long)Houses[i]->HeapID + 1ull == id) return Houses[i];
	return NULL;
}

}  // namespace

// Writes the length-prefixed block after the engine's own data (0 bytes when the
// layer is off: nothing is written and an old reader never sees it).
int YR_Ext_Save_Write(void *stream)
{
	return yr_ext_save_write(save_object_id, save_object_type, save_site_id, save_cell_xy,
	                         save_house_id, save_write_stream, stream);
}

// Loads it if it is there, after every object exists; a vanilla save has none.
int YR_Ext_Save_Read(void *stream)
{
	return yr_ext_save_read(save_find_object, save_object_type, save_find_site, save_cell_at,
	                        save_find_house, save_read_stream, stream);
}

// Load begin: the previous scenario's object tables go before reused addresses.
void YR_Ext_Save_Begin(void)
{
	yr_ext_save_begin();
}

// ---- multi-type radiation fields (Phobos RadSite, first cut) -----------------------
// The engine keeps one RadSiteClass per base cell and one double RadLevel per
// cell; the host side keeps the per-site type and per-cell (site, level) lists
// (yr/glue/yr_radsite.hpp, port/src/yr_ext_host.cpp). These wrappers are the
// fixups' seams. Every one is a no-op when the layer is off or the site has no
// RadType, so the original radiation path is unchanged then.

namespace {

// The weapon whose detonation is being applied: the site it creates takes that
// weapon's RadType before its first Radiate, and (for RadHasOwner/RadHasInvoker)
// the house and techno that fired it.
WeaponTypeClass *pending_rad_weapon = NULL;
HouseClass *pending_rad_house = NULL;
TechnoClass *pending_rad_invoker = NULL;

}  // namespace

void YR_Ext_Radiation_Note(BulletClass *bullet, TechnoClass *invoker)
{
	pending_rad_weapon = bullet ? bullet->WeaponType : NULL;
	pending_rad_house = invoker ? invoker->House : NULL;
	pending_rad_invoker = invoker;
}

void YR_Ext_Radiation_Note_End(void)
{
	pending_rad_weapon = NULL;
	pending_rad_house = NULL;
	pending_rad_invoker = NULL;
}

void YR_Ext_RadSite_InitType(RadSiteClass *site)
{
	if (site) yr_ext_radsite_set_type(site, pending_rad_weapon, pending_rad_house, pending_rad_invoker);
}

void YR_Ext_RadSite_Destroy(RadSiteClass *site)
{
	if (!site) return;
	yr_ext_radsite_forget(site);
	// The engine's destructor cleared its cell's site pointer before this
	// seam: an extra site hands it back to the first site still alive there.
	void *cell = NULL;
	void *replacement = yr_ext_radsite_forget_extra(site, &cell);
	if (cell && replacement) ((CellClass *)cell)->Set_Rad_Site((RadSiteClass *)replacement);
}

// Several RadSites on one base cell (Phobos's list per cell; the engine reuses
// its one site and adds the level to it, so the first type would win): a typed
// detonation on a cell that already has a site makes another site of its own,
// leaving the engine's pointer and level alone. Returns 1 when it did, so the
// engine's Add is skipped.
int YR_Ext_Radiation_MultiSite(CellClass *cell, RadSiteClass *existing, int spread, int amount)
{
	if (!cell || !existing || !pending_rad_weapon) return 0;
	if (!yr_ext_weapon_has_rad_type(pending_rad_weapon)) return 0;
	RadSiteClass *site = new RadSiteClass();
	Cell base = cell->Fetch_CellID();
	site->SetBaseCell(&base);
	site->SetSpread(spread);
	YR_Ext_RadSite_InitType(site);
	site->SetRadLevel(amount);
	site->Activate();
	yr_ext_radsite_track_extra(site, cell, existing);
	return 1;
}

int YR_Ext_RadSite_DurationMultiple(RadSiteClass *site, int fallback)
{
	return site ? yr_ext_radsite_duration_multiple(site, fallback) : fallback;
}

namespace {

// A RadType delay, kept inside the engine's own arithmetic: a delay larger than
// the site's duration would make LevelSteps/IntensitySteps 0 and divide by zero
// in Deactivate/DecreaseRadiance and Activate's decrement (the original's
// values never do; a mod's type could).
int capped_delay(RadSiteClass *site, int fallback, bool light)
{
    int delay = light ? yr_ext_radsite_light_delay(site, fallback)
                      : yr_ext_radsite_level_delay(site, fallback);
    if (delay <= 0) return fallback;
    if (site && site->RadDuration > 0 && delay > site->RadDuration) delay = site->RadDuration;
    return delay;
}

}  // namespace

void YR_Ext_RadSite_Delays(RadSiteClass *site, int *level_delay, int *light_delay)
{
	if (level_delay) *level_delay = capped_delay(site, *level_delay, false);
	if (light_delay) *light_delay = capped_delay(site, *light_delay, true);
}

int YR_Ext_RadSite_LevelDelay(RadSiteClass *site, int fallback)
{
	return capped_delay(site, fallback, false);
}

int YR_Ext_RadSite_LightDelay(RadSiteClass *site, int fallback)
{
	return capped_delay(site, fallback, true);
}

void YR_Ext_RadSite_Activate_Color(RadSiteClass *site, int *red, int *green, int *blue,
                                   double *light_factor, double *tint_factor)
{
	yr_ext_radsite_activate_color(site, red, green, blue, light_factor, tint_factor);
}

void YR_Ext_RadSite_Update(RadSiteClass *site, CellClass *cell, int phase, int level)
{
	yr_ext_radsite_update(site, cell, phase, level);
}

void YR_Ext_RadSite_Decrease(RadSiteClass *site, CellClass *cell, double amount,
                             int level_steps, int rad_time_left, int fallback_delay)
{
	yr_ext_radsite_decrease(site, cell, amount, level_steps, rad_time_left, fallback_delay);
}

namespace {

// Applies one distributed hit to the foot, the engine's own Take_Damage call.
void apply_rad_hit(void *context, int, int damage, void *warhead, void *house, void *invoker)
{
	FootClass *foot = (FootClass *)context;
	if (!foot || !foot->IsActive || !warhead || damage <= 0) return;
	foot->Take_Damage(damage, 0, (WarheadTypeClass *)warhead, (TechnoClass *)invoker, false, true, (HouseClass *)house);
}

// Applies one distributed hit to the building, the engine's own Take_Damage call.
void apply_rad_hit_building(void *context, int, int damage, void *warhead, void *house, void *invoker)
{
	BuildingClass *building = (BuildingClass *)context;
	if (!building || !building->IsActive || !warhead || damage <= 0) return;
	building->Take_Damage(damage, 0, (WarheadTypeClass *)warhead, (TechnoClass *)invoker, false, true, (HouseClass *)house);
}

}  // namespace

// One damage application from the foot's cell, per RadType. Returns 0 to let the
// engine's own damage block run (no typed radiation on the cell).
int YR_Ext_Foot_Radiation(FootClass *foot, int frame)
{
	if (!foot) return 0;
	Cell cell = foot->Center_Coord();
	return yr_ext_radsite_damage(&Map[cell], frame, apply_rad_hit, foot);
}

// Building radiation damage (Phobos BuildingClass_AI_Radiation): applies typed
// radiation on the building's center cell when the building is not immune.
void YR_Ext_Building_Radiation(BuildingClass *building, int frame)
{
	if (!building || !building->IsActive || building->IsInLimbo) return;
	if (building->Class && building->Class->ImmuneToRadiation) return;
	Cell cell = building->Center_Coord();
	yr_ext_radsite_damage(&Map[cell], frame, apply_rad_hit_building, building);
}

int YR_Ext_ChargeTurretDelay(WeaponTypeClass *weapon, int burst_index, int fallback)
{
	return weapon ? yr_ext_weapon_charge_turret(weapon, burst_index, fallback) : fallback;
}

int YR_Ext_Weapon_OmniTurn(WeaponTypeClass const *weapon)
{
	return weapon ? yr_ext_weapon_omni_turn(weapon) : 0;
}

int YR_Ext_Warhead_AllowZeroDamage(WarheadTypeClass const *warhead)
{
	return warhead ? yr_ext_warhead_allow_zero_damage(warhead) : 0;
}

int YR_Ext_Warhead_CellSpread_MaxAffect(WarheadTypeClass const *warhead)
{
	return warhead ? yr_ext_warhead_cell_spread_max_affect(warhead) : -1;
}

// OmniFire.TurnToTarget (Phobos UnitClass_UpdateFiring_OmniFireTurnToTarget):
// a turretless, non-spinning unit that can fire turns its body toward the
// target. may_turn is (ok == FIRE_OK || ok == FIRE_REARM), decided in the unit
// where the FireError enum lives (fire.hh).
void YR_Ext_Unit_Omni_Turn(UnitClass *unit, int weapon_index, int may_turn)
{
	if (!unit || !may_turn) return;
	WeaponDataStruct const *data = unit->Get_Class_Weapon_Data(weapon_index);
	WeaponTypeClass *weapon = data ? data->Weapon : NULL;
	if (!weapon || !weapon->OmniFire || !YR_Ext_Weapon_OmniTurn(weapon)) return;
	if (!unit->Locomotion || unit->Locomotion->Is_Moving()) return;
	UnitTypeClass const *type = unit->Class;
	if (type->HasTurret || type->TurretSpins) return;
	if ((type->DeployFire || type->DeployFireWeapon == weapon_index) && unit->CurrentMission == MISSION_UNLOAD) return;
	DirType dir = unit->GetTargetDirection(unit->TarCom);
	if (unit->PrimaryFacing.Current() != dir) unit->PrimaryFacing.Set_Desired(dir);
}
