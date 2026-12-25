// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares custom missile support (Missile.Custom=yes on AircraftTypes).
// Pure C storage (no C++ STL headers) because yr_units_objs defines WIN32
// under NDK libc++.
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "ccini.h"
#include "_rules.h"
#include "_map.h"
#include "rules.h"
#include "map.h"
#include "cell.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "combat.h"
#include "weapon.h"
#include "warhead.h"
#include "_warhead.h"
#include "yr_mod_combat_helpers.hpp"
#include "yr_mod_missile_helpers.hpp"

#include <string.h>

extern "C" int ra2port_mod_active();

namespace {

static const int kMaxCustomMissiles = 256;

struct CustomMissileData {
    AircraftTypeClass const *type;
    RocketStruct rocket;
    bool has_damage;
    bool has_elite_damage;
    bool has_takeoff_anim;
    AnimTypeClass const *takeoff_anim;
    bool has_trailer_anim;
    AnimTypeClass const *trailer_anim;
    bool has_trailer_sep;
    int trailer_sep;
    WeaponTypeClass const *weapon;
    WeaponTypeClass const *elite_weapon;
    WarheadTypeClass const *warhead;
    WarheadTypeClass const *elite_warhead;
};

CustomMissileData g_missiles[kMaxCustomMissiles];
int g_missile_count = 0;

CustomMissileData const *find_missile(AircraftTypeClass const *type)
{
    if (!type) return NULL;
    for (int i = 0; i < g_missile_count; ++i) {
        if (g_missiles[i].type == type) return &g_missiles[i];
    }
    return NULL;
}

AnimTypeClass const *find_anim_safe(char const *name)
{
    if (!name || !*name) return NULL;
    int idx = AnimTypeClass::From_Name(name);
    if (idx < 0 || idx >= AnimTypes.Count()) return NULL;
    return AnimTypes[idx];
}

WeaponTypeClass const *find_weapon_safe(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < Weapons.Count(); ++i) {
        if (Weapons[i] && stricmp(Weapons[i]->Name(), name) == 0) return Weapons[i];
    }
    return NULL;
}

WarheadTypeClass const *find_warhead_safe(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < Warheads.Count(); ++i) {
        if (Warheads[i] && stricmp(Warheads[i]->Name(), name) == 0) return Warheads[i];
    }
    return NULL;
}

}  // namespace

void Yr_Mod_Missile_Read_INI(CCINIClass const &ini)
{
    g_missile_count = 0;
    if (!ra2port_mod_active() || !Rule) return;

    char buf[128];
    for (int i = 0; i < AircraftTypes.Count(); ++i) {
        AircraftTypeClass const *ac = AircraftTypes[i];
        if (!ac) continue;
        char const *sec = ac->Name();
        if (!sec || !*sec || !ini.Is_Present(sec)) continue;
        if (!ini.Is_Present(sec, "Missile.Custom")) continue;

        buf[0] = '\0';
        ini.Get_String(sec, "Missile.Custom", "", buf, sizeof(buf));
        if (!yr_mod_missile::is_custom_missile_enabled(yr_mod_combat::parse_optional_bool(buf))) {
            continue;
        }
        if (g_missile_count >= kMaxCustomMissiles) break;

        CustomMissileData *slot = &g_missiles[g_missile_count++];
        memset(slot, 0, sizeof(*slot));
        slot->type = ac;

        // Default base from Rule->DMisl (matching Ares Missile.Custom defaults).
        slot->rocket = Rule->DMisl;
        slot->rocket.Type = ac;

        if (ini.Is_Present(sec, "Missile.PauseFrames"))
            slot->rocket.PauseFrames = ini.Get_Int(sec, "Missile.PauseFrames", slot->rocket.PauseFrames);
        if (ini.Is_Present(sec, "Missile.TiltFrames"))
            slot->rocket.TiltFrames = ini.Get_Int(sec, "Missile.TiltFrames", slot->rocket.TiltFrames);
        if (ini.Is_Present(sec, "Missile.PitchInitial"))
            slot->rocket.PitchInitial = (float)ini.Get_Float(sec, "Missile.PitchInitial", slot->rocket.PitchInitial);
        if (ini.Is_Present(sec, "Missile.PitchFinal"))
            slot->rocket.PitchFinal = (float)ini.Get_Float(sec, "Missile.PitchFinal", slot->rocket.PitchFinal);
        if (ini.Is_Present(sec, "Missile.TurnRate"))
            slot->rocket.TurnRate = (float)ini.Get_Float(sec, "Missile.TurnRate", slot->rocket.TurnRate);
        if (ini.Is_Present(sec, "Missile.RaiseRate"))
            slot->rocket.RaiseRate = ini.Get_Int(sec, "Missile.RaiseRate", slot->rocket.RaiseRate);
        if (ini.Is_Present(sec, "Missile.Acceleration"))
            slot->rocket.Acceleration = (float)ini.Get_Float(sec, "Missile.Acceleration", slot->rocket.Acceleration);
        if (ini.Is_Present(sec, "Missile.Altitude"))
            slot->rocket.Altitude = ini.Get_Int(sec, "Missile.Altitude", slot->rocket.Altitude);
        if (ini.Is_Present(sec, "Missile.BodyLength"))
            slot->rocket.BodyLength = ini.Get_Int(sec, "Missile.BodyLength", slot->rocket.BodyLength);
        if (ini.Is_Present(sec, "Missile.LazyCurve")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Missile.LazyCurve", "", buf, sizeof(buf));
            int b = yr_mod_combat::parse_optional_bool(buf);
            if (b >= 0) slot->rocket.LazyCurve = (b == 1);
        }
        if (ini.Is_Present(sec, "Missile.Damage")) {
            slot->rocket.Damage = ini.Get_Int(sec, "Missile.Damage", slot->rocket.Damage);
            slot->has_damage = true;
        }
        if (ini.Is_Present(sec, "Missile.EliteDamage")) {
            slot->rocket.EliteDamage = ini.Get_Int(sec, "Missile.EliteDamage", slot->rocket.EliteDamage);
            slot->has_elite_damage = true;
        }
        if (ini.Is_Present(sec, "Missile.TakeOffAnim")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Missile.TakeOffAnim", "", buf, sizeof(buf));
            if (buf[0]) {
                slot->has_takeoff_anim = true;
                slot->takeoff_anim = yr_mod_combat::is_clear_token(buf) ? NULL : find_anim_safe(buf);
            }
        }
        if (ini.Is_Present(sec, "Missile.TrailerAnim")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Missile.TrailerAnim", "", buf, sizeof(buf));
            if (buf[0]) {
                slot->has_trailer_anim = true;
                slot->trailer_anim = yr_mod_combat::is_clear_token(buf) ? NULL : find_anim_safe(buf);
            }
        }
        if (ini.Is_Present(sec, "Missile.TrailerSeparation")) {
            slot->has_trailer_sep = true;
            slot->trailer_sep = yr_mod_missile::clamp_trailer_separation(
                ini.Get_Int(sec, "Missile.TrailerSeparation", 3));
        }
        if (ini.Is_Present(sec, "Missile.Weapon")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Missile.Weapon", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                slot->weapon = find_weapon_safe(buf);
            }
        }
        if (ini.Is_Present(sec, "Missile.EliteWeapon")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Missile.EliteWeapon", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                slot->elite_weapon = find_weapon_safe(buf);
            }
        }
        if (ini.Is_Present(sec, "Missile.Warhead")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Missile.Warhead", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                slot->warhead = find_warhead_safe(buf);
            }
        }
        if (ini.Is_Present(sec, "Missile.EliteWarhead")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Missile.EliteWarhead", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_combat::is_clear_token(buf)) {
                slot->elite_warhead = find_warhead_safe(buf);
            }
        }
    }
}

int Yr_Mod_Missile_Is_Custom(AircraftTypeClass const *type)
{
    if (!ra2port_mod_active() || !type) return 0;
    return find_missile(type) != NULL ? 1 : 0;
}

RocketStruct const *Yr_Mod_Missile_Rocket_Data(AircraftTypeClass const *type)
{
    if (!Rule) return NULL;
    if (type == Rule->V3Rocket.Type) return &Rule->V3Rocket;
    if (type == Rule->CMisl.Type) return &Rule->CMisl;
    if (ra2port_mod_active()) {
        CustomMissileData const *m = find_missile(type);
        if (m) return &m->rocket;
    }
    return &Rule->DMisl;
}

int Yr_Mod_Missile_Use_Raise_State(AircraftTypeClass const *type, RocketStruct const *data)
{
    if (!Rule) return 0;
    if (data && data->Type == Rule->CMisl.Type) return 1;
    if (ra2port_mod_active() && data && find_missile(type)) {
        return yr_mod_missile::should_use_vertical_raise(
            data->RaiseRate, (double)data->PitchInitial, (double)data->PitchFinal) ? 1 : 0;
    }
    return 0;
}

AnimTypeClass const *Yr_Mod_Missile_TakeOff_Anim(AircraftTypeClass const *type, char const *fallback_name)
{
    if (ra2port_mod_active()) {
        CustomMissileData const *m = find_missile(type);
        if (m && m->has_takeoff_anim) return m->takeoff_anim;
    }
    return find_anim_safe(fallback_name);
}

AnimTypeClass const *Yr_Mod_Missile_Trailer_Anim(AircraftTypeClass const *type, char const *fallback_name)
{
    if (ra2port_mod_active()) {
        CustomMissileData const *m = find_missile(type);
        if (m && m->has_trailer_anim) return m->trailer_anim;
    }
    return find_anim_safe(fallback_name);
}

int Yr_Mod_Missile_Trailer_Sep(AircraftTypeClass const *type, int fallback_sep)
{
    if (ra2port_mod_active()) {
        CustomMissileData const *m = find_missile(type);
        if (m && m->has_trailer_sep) return m->trailer_sep;
    }
    return yr_mod_missile::clamp_trailer_separation(fallback_sep);
}

int Yr_Mod_Missile_Detonate(TechnoClass *linked, AircraftTypeClass const *type,
                            int is_elite, Coord const &coord, RocketStruct const *data)
{
    if (!ra2port_mod_active() || !linked || !Rule) return 0;
    CustomMissileData const *m = find_missile(type);
    if (!m) return 0;

    WeaponTypeClass const *wpn = is_elite
        ? (m->elite_weapon ? m->elite_weapon : m->weapon)
        : m->weapon;
    WarheadTypeClass const *wh = is_elite
        ? (m->elite_warhead ? m->elite_warhead : m->warhead)
        : m->warhead;
    if (!wh && wpn) wh = wpn->WarheadPtr;
    if (!wh) wh = is_elite ? Rule->DMislEliteWarhead : Rule->DMislWarhead;
    if (!wh) return 1;  // No valid warhead; skip detonation safely so caller deletes missile.

    int fallback_dmg = data ? (is_elite ? data->EliteDamage : data->Damage)
                            : (is_elite ? m->rocket.EliteDamage : m->rocket.Damage);
    int damage = yr_mod_missile::pick_missile_damage(
        is_elite != 0,
        m->has_damage, m->rocket.Damage,
        m->has_elite_damage, m->rocket.EliteDamage,
        m->weapon != NULL, m->weapon ? m->weapon->Attack : 0,
        m->elite_weapon != NULL, m->elite_weapon ? m->elite_weapon->Attack : 0,
        fallback_dmg);

    LandType land = LAND_CLEAR;
    Cell cell = coord;
    if (Map.In_Radar(cell)) {
        land = Map[cell].Land_Type();
    }
    AnimTypeClass const *anim = Combat_Anim(damage, wh, land, coord);
    if (anim) {
        new AnimClass(anim, coord, 0, 1, ShapeFlags_Type(0x2600), Get_Explosion_Z(coord), false);
    }
    Combat_Lighting(coord, damage, wh);
    Explosion_Damage(coord, damage, linked, wh, true, NULL);
    return 1;
}
