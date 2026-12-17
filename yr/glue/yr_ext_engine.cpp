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
#include "bullet.h"
#include "bullettype.h"
#include "combat.h"
#include "ra2port/yr_ext_host.h"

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

void YR_Ext_Load_Rules(CCINIClass &ini)
{
	yr_ext_load_rules(engine_read, engine_entries, engine_armor_name, ARMOR_COUNT, &ini);
	for (int i = 0; i < InfantryTypes.Count(); ++i) if (InfantryTypes[i]) yr_ext_cache_type(InfantryTypes[i], InfantryTypes[i]->Name());
	for (int i = 0; i < UnitTypes.Count(); ++i) if (UnitTypes[i]) yr_ext_cache_type(UnitTypes[i], UnitTypes[i]->Name());
	for (int i = 0; i < AircraftTypes.Count(); ++i) if (AircraftTypes[i]) yr_ext_cache_type(AircraftTypes[i], AircraftTypes[i]->Name());
	for (int i = 0; i < BuildingTypes.Count(); ++i) if (BuildingTypes[i]) yr_ext_cache_type(BuildingTypes[i], BuildingTypes[i]->Name());
	for (int i = 0; i < Warheads.Count(); ++i) if (Warheads[i]) yr_ext_cache_warhead(Warheads[i], Warheads[i]->Name());
	for (int i = 0; i < BulletTypes.Count(); ++i) if (BulletTypes[i]) yr_ext_cache_bullet_type(BulletTypes[i], BulletTypes[i]->Name());
	yr_ext_source_release();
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
	yr_ext_techno_init(techno, techno->Techno_Type_Class(), techno->Techno_Type_Class()->Name());
}

void YR_Ext_Techno_AI(TechnoClass *techno)
{
	if (techno) yr_ext_techno_ai(techno, techno->Techno_Type_Class(), techno->Techno_Type_Class()->Name());
}

int YR_Ext_Techno_Damage(TechnoClass *techno, TechnoClass *source, int damage)
{
	return techno ? yr_ext_techno_damage(techno, source, damage) : damage;
}

int YR_Ext_Techno_Speed(FootClass *foot, int speed)
{
	return foot ? yr_ext_techno_speed(foot, speed) : speed;
}

void YR_Ext_Techno_Destroy(TechnoClass *techno)
{
	if (techno) yr_ext_techno_destroy(techno);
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
	double vx = bullet->Velocity.X, vy = bullet->Velocity.Y, vz = bullet->Velocity.Z;
	int can_lead = bullet->TarCom && (bullet->TarCom->AbstractFlags & 4) ? 1 : 0;
	Coord target = bullet->TargetCoords;
	yr_ext_bullet_unlimbo(bullet, bullet->Class,
	                      bullet->SourceCoords.X, bullet->SourceCoords.Y, bullet->SourceCoords.Z,
	                      target.X, target.Y, target.Z, can_lead,
	                      &vx, &vy, &vz);
	bullet->Velocity.X = vx;
	bullet->Velocity.Y = vy;
	bullet->Velocity.Z = vz;
}

int YR_Ext_Bullet_AI(BulletClass *bullet)
{
	if (!bullet || !bullet->Class) return 0;
	double gravity = bullet->Class->IsFloater ? Get_Floater_Gravity() : (double)Rule->Gravity;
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
	return detonate;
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

}  // namespace

// Writes the length-prefixed block after the engine's own data (0 bytes when the
// layer is off: nothing is written and an old reader never sees it).
int YR_Ext_Save_Write(void *stream)
{
	return yr_ext_save_write(save_object_id, save_object_type, save_write_stream, stream);
}

// Loads it if it is there, after every object exists; a vanilla save has none.
int YR_Ext_Save_Read(void *stream)
{
	return yr_ext_save_read(save_find_object, save_object_type, save_read_stream, stream);
}

// Load begin: the previous scenario's object tables go before reused addresses.
void YR_Ext_Save_Begin(void)
{
	yr_ext_save_begin();
}
