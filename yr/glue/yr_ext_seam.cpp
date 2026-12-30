// SPDX-License-Identifier: GPL-3.0-or-later
// The shared native seams of the two extension systems (PLANTOMODS M1): the
// places where the Phobos port and Antares both edit the same engine text.
// yr/fixups.json owns each location once and calls these functions; with an
// external extension configured, the rows listed in yr/ext_overlap.json are left
// out, so no source location is edited twice and no seam is silently lost.
//
// The Ares calls are declarations of the separate pinned tree (BSD-4-Clause):
// this file includes its public hook header and calls it only behind
// RA2_HAVE_ARES and ares::enabled. No Ares implementation is merged here.
#include "always.h"
#include "_convert.h"
#include "_tactica.h"
#include "convert.h"
#include "dsurface.h"
#include "ebolt.h"
#include "globals.h"
#include "laser.h"
#include "tactical.h"
#include "tevent.h"
#include "techno.h"
#include "warhead.h"
#include "_warhead.h"
#include "ra2port/yr_ext_host.h"

#ifdef RA2_HAVE_ARES
#include "ares_hooks.h"
#endif

#include <ctype.h>
#include <stdio.h>
#include <string.h>

// The unit side of the Phobos host (yr/glue/yr_ext_engine.cpp).
void YR_Ext_Techno_AI(TechnoClass *techno);
// The weapon extension reads (yr/glue/yr_ext_engine.cpp).
int YR_Ext_Weapon_LaserThickness(WeaponTypeClass const *weapon, int fallback);
int YR_Ext_Weapon_SingleColor(WeaponTypeClass const *weapon);
float YR_Ext_Restricted_Factory_Plant_Multiplier(HouseClass *house, TechnoTypeClass const *type);

namespace {
// The targeting flags that follow from a versus value when the layer has no
// explicit flags. The thresholds live in the host side (yr/glue/yr_warhead.hpp)
// and cross the C bridge: the units compile with the VC6 headers, where the
// C++ standard library the host headers use does not.
bool derived_flag(int which, double value)
{
    int force_fire = 1, retaliate = 1, passive_acquire = 1;
    yr_ext_versus_flags(value, &force_fire, &retaliate, &passive_acquire);
    int flag = which == 0 ? force_fire : which == 1 ? retaliate : passive_acquire;
    return flag != 0;
}

#ifdef RA2_HAVE_ARES
bool ares_on()
{
    return ares::enabled;
}

bool same_name(char const *first, char const *second)
{
    if (!first || !second) return false;
    for (; *first && *second; ++first, ++second)
        if (tolower((unsigned char)*first) != tolower((unsigned char)*second)) return false;
    return *first == *second;
}
#endif
}  // namespace

// Cost_Of/GetRefund share the engine's factory multiplier input with Ares.
// Ares's build_cost_mult composes its type multiplier with the engine-wide
// factor; Phobos then multiplies the restricted-plant factor onto that result.
float YR_Ext_Factory_Plant_Cost_Multiplier(HouseClass *house, TechnoTypeClass const *type, float multiplier)
{
#ifdef RA2_HAVE_ARES
	if (ares_on()) multiplier = ares::build_cost_mult(type, multiplier);
#endif
	return multiplier * YR_Ext_Restricted_Factory_Plant_Multiplier(house, type);
}

// WaveClass::Set_Sonic_Pixel clamps its color index before entering this seam.
// Keep Ares's verified Wave.Color override at the same source location.
bool YR_Ext_Wave_Sonic_Tint(unsigned short color, int intensity, unsigned short *dest)
{
#ifdef RA2_HAVE_ARES
	if (ares_on()) return ares::wave_tint(color, intensity, dest);
#else
	(void)color;
	(void)intensity;
	(void)dest;
#endif
	return false;
}

// The one warhead-versus value for this run. With Ares enabled its registry is
// the authority (a custom armor may be past the engine's eleven); otherwise the
// engine's Modifier[] holds its own eleven and the Phobos host table the custom
// types it registered. The two registries are never both consulted for one read.
double YR_Ext_Warhead_Multiplier(WarheadTypeClass const *warhead, int armor)
{
    if (!warhead) return 1.0;
#ifdef RA2_HAVE_ARES
    if (ares_on()) return ares::verses(warhead, armor).value;
#endif
    double cached = 1.0;
    if (yr_ext_warhead_versus_cached(warhead, armor, &cached)) return cached;
    if (armor >= 0 && armor < ARMOR_COUNT) return warhead->Modifier[armor];
    return yr_ext_warhead_versus(warhead, armor);
}

// The three targeting decisions. Ares has explicit flags per armor; without
// Ares the game's own thresholds are derived from the same multiplier, so an
// Ares-off run keeps exactly the original behavior.
bool YR_Ext_Warhead_ForceFire(WarheadTypeClass const *warhead, int armor)
{
#ifdef RA2_HAVE_ARES
    if (ares_on()) return warhead ? ares::verses(warhead, armor).force_fire : true;
#endif
    int flag = warhead ? yr_ext_warhead_versus_flag(warhead, armor, 0) : -1;
    if (flag >= 0) return flag != 0;
    return derived_flag(0, YR_Ext_Warhead_Multiplier(warhead, armor));
}

bool YR_Ext_Warhead_Retaliate(WarheadTypeClass const *warhead, int armor)
{
#ifdef RA2_HAVE_ARES
    if (ares_on()) return warhead ? ares::verses(warhead, armor).retaliate : true;
#endif
    int flag = warhead ? yr_ext_warhead_versus_flag(warhead, armor, 1) : -1;
    if (flag >= 0) return flag != 0;
    return derived_flag(1, YR_Ext_Warhead_Multiplier(warhead, armor));
}

bool YR_Ext_Warhead_PassiveAcquire(WarheadTypeClass const *warhead, int armor)
{
#ifdef RA2_HAVE_ARES
    if (ares_on()) return warhead ? ares::verses(warhead, armor).passive_acquire : true;
#endif
    int flag = warhead ? yr_ext_warhead_versus_flag(warhead, armor, 2) : -1;
    if (flag >= 0) return flag != 0;
    return derived_flag(2, YR_Ext_Warhead_Multiplier(warhead, armor));
}

// TechnoClass::AI's start: one call per simulation update. Antares's own order
// is conversion, passenger turret, techno art, then the attach update (the
// latter two were chained onto the conversion line by upstream's rows). The
// conversion can change the type in place, so the Phobos tick follows it and
// notices the change; each layer checks its own enabled state, so either one
// off leaves the other's effects alone.
void YR_Ext_Techno_AI_Tick(TechnoClass *techno)
{
    if (!techno) return;
#ifdef RA2_HAVE_ARES
    if (ares_on()) ares::convert_amphibious(techno);
    if (ares_on()) ares::passenger_turret(techno);
    if (ares_on()) ares::technoart_update(techno);
#endif
    { extern void Yr_Mod_Techno_Combat_AI(TechnoClass *); Yr_Mod_Techno_Combat_AI(techno); }
    YR_Ext_Techno_AI(techno);
#ifdef RA2_HAVE_ARES
    if (ares_on()) ares::attach_update(techno);
#endif
}

// The armor index of a name from Ares's registry - the same registry the
// versus accessor above reads - when Ares is enabled this run. False when it
// is absent or off: the Phobos host's registry answers then. One authority for
// an identity, never two indices for one name.
bool YR_Ext_Ares_Armor_Index(char const *name, int *index)
{
#ifdef RA2_HAVE_ARES
    if (ares::enabled) {
        *index = -1;
        if (name) {
            int count = ares::armor_types_count();
            for (int i = 0; i < count; ++i)
                if (same_name(ares::armor_name(i), name)) {
                    // The engine's own armor names keep the engine's path
                    // (ArmorType::Find): the Ares index equals theirs only by
                    // coincidence of ordering, so -1 means "not a custom type".
                    *index = i < ARMOR_COUNT ? -1 : i;
                    break;
                }
        }
        return true;
    }
#endif
    (void)name;
    (void)index;
    return false;
}

// The one owner of TechnoClass::CreateLaser's tail: our LaserThickness and
// IsSingleColor, then Ares's own laser hook (the extension edits the same lines,
// so a build with both applies both here instead of one overwriting the other).
void YR_Ext_Laser_Created(LaserDrawClass *laser, WeaponTypeClass *weapon)
{
	if (!laser) return;
	int thickness = YR_Ext_Weapon_LaserThickness(weapon, laser->Thickness);
	laser->Thickness = thickness;
	if (weapon) {
		int dur = yr_ext_weapon_laser_duration(weapon, laser->Duration);
		if (dur > 0) laser->Duration = dur;
		int or_ = 0, og_ = 0, ob_ = 0;
		if (yr_ext_weapon_laser_outer_color(weapon, &or_, &og_, &ob_)) {
			laser->OuterColor = RGBClass(or_, og_, ob_);
		}
	}
	if (!laser->IsHouseColor && YR_Ext_Weapon_SingleColor(weapon)) laser->IsHouseColor = true;
	if (thickness > 3) laser->IsSupported = true;
#ifdef RA2_HAVE_ARES
	if (ares_on()) ares::laser_created(laser, weapon);
#endif
}

// ---- EBolt extensions --------------------------------------------------------------
// The arc bound of the draw loop (Bolt.Arcs, clamped by the host) and the bolt's
// lifetime entry: one owner of the lines Ares also edits (rows 195, 199 and 200 of
// the pinned tree, listed in yr/ext_overlap.json).
int YR_Ext_EBolt_Arcs(EBolt *bolt, int fallback)
{
	return bolt ? yr_ext_ebolt_arcs(bolt, fallback) : fallback;
}

// EBolt::Draw_Bolt's three arcs. Ares draws them itself when its weapon table has
// Bolt.* settings; otherwise our side table does: a disabled strand is skipped,
// a named colour becomes a hicolor pixel, and an unnamed one keeps the engine's
// palette index (strand 0 is white 15, the other two the bolt colour). False
// lets the engine's own three FUN_004C1E70 calls run unchanged.
int YR_Ext_EBolt_Draw(EBolt *bolt, Coord const *starts, Coord const *ends, int color, int start_depth, int end_depth)
{
#ifdef RA2_HAVE_ARES
	if (ares_on() && ares::ebolt_draw_arcs(bolt, starts, ends, color, start_depth, end_depth)) return 1;
#endif
	if (!bolt || !yr_ext_ebolt_active(bolt)) return 0;
	for (int strand = 0; strand < 3; ++strand) {
		if (!yr_ext_ebolt_drawn(bolt, strand)) continue;
		int red = 0, green = 0, blue = 0;
		// The port's surfaces are 16-bit hicolor, so an RGB colour is the
		// surface pixel directly (as Ares does); a palette index goes through
		// the engine's drawer like FUN_004C1E70.
		int pixel = yr_ext_ebolt_color(bolt, strand, &red, &green, &blue)
			? DSurface::Build_Hicolor_Pixel(red, green, blue)
			: NormalDrawer->Convert_Pixel(strand == 0 ? 15 : color);
		Point2D p1;
		Point2D p2;
		TacticalMap->Coord_To_Pixel(starts[strand], p1);
		TacticalMap->Coord_To_Pixel(ends[strand], p2);
		int d1 = start_depth - Tactical::Z_Lepton_To_Pixel(starts[strand].Z) - 2;
		int d2 = end_depth - Tactical::Z_Lepton_To_Pixel(ends[strand].Z) - 2;
		DSurface::Composite->Draw_Depth_Shaded_Line(DSurface::ViewBounds, p1, p2, pixel, d1, d2);
	}
	return 1;
}

void YR_Ext_EBolt_Created(EBolt *bolt, WeaponTypeClass const *weapon)
{
	yr_ext_ebolt_create(bolt, weapon);
	if (bolt) bolt->Lifetime = yr_ext_ebolt_lifetime(bolt, bolt->Lifetime);
#ifdef RA2_HAVE_ARES
	ares::ebolt_created(bolt, weapon);
#endif
}

void YR_Ext_EBolt_Removed(EBolt *bolt)
{
	yr_ext_ebolt_destroy(bolt);
#ifdef RA2_HAVE_ARES
	ares::ebolt_removed(bolt);
#endif
}

// ---- trigger events ---------------------------------------------------------------
// TEventClass::Is_To_Flag_As_Tripped's answer for one event: a Phobos extended
// event stays tripped; otherwise Ares's own answer (row 609 of the pinned tree,
// owned in yr/ext_overlap.json) or the engine's switch decides. One owner of
// the line Ares edits.
int YR_Ext_TEvent_Persistable(TEventClass *event)
{
	if (!event) return -1;
	int answer = yr_ext_event_persistable((int)event->Event);
	if (answer >= 0) return answer;
#ifdef RA2_HAVE_ARES
	if (ares_on()) return ares::event_persistable((int)event->Event);
#endif
	return -1;
}

// One receipt for the combined rules load: the Phobos host and Antares build
// their [ArmorTypes] registries independently. While Ares is on its registry is
// the only identity authority (YR_Ext_Ares_Armor_Index above); a disagreement
// means a Phobos-only armor name will not resolve, which is an error the
// player's log must carry, not a guess.
void YR_Ext_Check_Armor_Registry()
{
#ifdef RA2_HAVE_ARES
    if (!ares_on()) return;
    int host = yr_ext_armor_count();
    if (host <= 0) return;   // Phobos off: nothing of ours to compare
    int other = ares::armor_types_count();
    bool agree = host == other;
    for (int i = 0; agree && i < host; ++i)
        agree = same_name(yr_ext_armor_name(i), ares::armor_name(i));
    if (agree) {
        fprintf(stderr, "seam: armor registry agrees with Ares (%d types)\n", host);
    } else {
        fprintf(stderr, "seam: ERROR armor registries differ (Phobos %d, Ares %d): Ares owns every "
                        "armor identity while it is enabled, so Phobos-only armor names do not resolve\n",
                host, other);
    }
#endif
}
