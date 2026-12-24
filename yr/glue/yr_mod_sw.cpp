// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares superweapon extensions:
// - SW.InitialReady=, SW.ShowCameo=, SW.AutoFire=
// - SW.Sound=, SW.Animation=, SW.EVA.Ready= / EVA.Ready=, SW.EVA.Activated= / EVA.Activated=
// - Money.Amount= affordability & settlement (overflow-safe for INT_MIN)
// - Type=GenericWarhead (SW.Warhead=, SW.Damage=)
// Pure C storage (no C++ STL headers) because yr_units_objs defines WIN32
// under NDK libc++.
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "ccini.h"
#include "_rules.h"
#include "rules.h"
#include "_warhead.h"
#include "warhead.h"
#include "super.h"
#include "suprtype.h"
#include "house.h"
#include "cell.h"
#include "map.h"
#include "combat.h"
#include "anim.h"
#include "animtype.h"
#include "voc.h"
#include "vox.h"
#include "yr_mod_sw_helpers.hpp"

#include <stdio.h>
#include <string.h>

extern "C" int ra2port_mod_active();

namespace {

static const int kMaxSW = 128;

struct SWExtData {
    SuperWeaponTypeClass const *sw;
    bool initial_ready;
    bool show_cameo;
    bool auto_fire;
    int money_amount;
    int sound_index;
    AnimTypeClass const *anim;
    char eva_ready[48];
    char eva_activated[48];
    int custom_kind;          // yr_mod_sw::CustomSWKind
    WarheadTypeClass const *warhead;
    int damage;
};

SWExtData g_sw[kMaxSW];
int g_sw_count = 0;

SWExtData *get_sw(SuperWeaponTypeClass const *sw, bool create)
{
    if (!sw) return NULL;
    for (int i = 0; i < g_sw_count; ++i) {
        if (g_sw[i].sw == sw) return &g_sw[i];
    }
    if (!create || g_sw_count >= kMaxSW) return NULL;
    SWExtData *slot = &g_sw[g_sw_count++];
    memset(slot, 0, sizeof(*slot));
    slot->sw = sw;
    slot->show_cameo = true;
    slot->sound_index = -1;
    return slot;
}

WarheadTypeClass const *find_warhead(char const *name)
{
    if (!name || !*name) return NULL;
    for (int i = 0; i < Warheads.Count(); ++i) {
        if (Warheads[i] && stricmp(Warheads[i]->Name(), name) == 0) return Warheads[i];
    }
    return NULL;
}

void read_eva_pair(CCINIClass const &ini, char const *sec,
                   char const *key1, char const *key2, char out[48])
{
    char buf[64];
    char const *key = ini.Is_Present(sec, key1) ? key1 : (ini.Is_Present(sec, key2) ? key2 : NULL);
    if (!key) return;
    buf[0] = '\0';
    ini.Get_String(sec, key, "", buf, sizeof(buf));
    if (!buf[0]) return;
    if (yr_mod_sw::is_clear_token(buf)) {
        out[0] = '\0';
    } else {
        strncpy(out, buf, 47);
        out[47] = '\0';
    }
}

}  // namespace

void Yr_Mod_SW_Read_INI(SuperWeaponTypeClass const *sw, CCINIClass const &ini)
{
    if (!ra2port_mod_active() || !sw) return;
    char const *sec = sw->Name();
    if (!sec || !*sec || !ini.Is_Present(sec)) return;

    SWExtData *slot = get_sw(sw, true);
    if (!slot) return;

    char buf[128];
    if (ini.Is_Present(sec, "SW.InitialReady")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.InitialReady", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->initial_ready = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.ShowCameo")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.ShowCameo", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->show_cameo = (b == 1);
    }
    if (ini.Is_Present(sec, "SW.AutoFire")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.AutoFire", "", buf, sizeof(buf));
        int b = yr_mod_sw::parse_optional_bool(buf);
        if (b >= 0) slot->auto_fire = (b == 1);
    }
    if (ini.Is_Present(sec, "Money.Amount")) {
        slot->money_amount = ini.Get_Int(sec, "Money.Amount", slot->money_amount);
    }
    if (ini.Is_Present(sec, "SW.Sound")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Sound", "", buf, sizeof(buf));
        if (buf[0]) {
            slot->sound_index = yr_mod_sw::is_clear_token(buf) ? -1 : VocClass::Find_Index(buf);
        }
    }
    if (ini.Is_Present(sec, "SW.Animation")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Animation", "", buf, sizeof(buf));
        if (buf[0]) {
            if (yr_mod_sw::is_clear_token(buf)) {
                slot->anim = NULL;
            } else {
                int aidx = AnimTypeClass::From_Name(buf);
                if (aidx >= 0 && aidx < AnimTypes.Count() && AnimTypes[aidx]) {
                    slot->anim = AnimTypes[aidx];
                }
            }
        }
    }
    read_eva_pair(ini, sec, "SW.EVA.Ready", "EVA.Ready", slot->eva_ready);
    read_eva_pair(ini, sec, "SW.EVA.Activated", "EVA.Activated", slot->eva_activated);

    if (ini.Is_Present(sec, "Type")) {
        buf[0] = '\0';
        ini.Get_String(sec, "Type", "", buf, sizeof(buf));
        int kind = (int)yr_mod_sw::parse_custom_sw_kind(buf);
        if (kind != 0) slot->custom_kind = kind;
    }
    if (ini.Is_Present(sec, "SW.Warhead")) {
        buf[0] = '\0';
        ini.Get_String(sec, "SW.Warhead", "", buf, sizeof(buf));
        if (buf[0]) {
            if (yr_mod_sw::is_clear_token(buf)) {
                slot->warhead = NULL;
            } else {
                WarheadTypeClass const *wh = find_warhead(buf);
                if (wh) slot->warhead = wh;
            }
        }
    }
    if (ini.Is_Present(sec, "SW.Damage")) {
        slot->damage = ini.Get_Int(sec, "SW.Damage", slot->damage);
    }
}

void Yr_Mod_SW_On_Grant(SuperClass *super, bool announce)
{
    if (!ra2port_mod_active() || !super || !super->Class) return;
    SWExtData *slot = get_sw(super->Class, false);
    if (slot && slot->initial_ready) {
        super->Forced_Charge(announce);
    }
}

int Yr_Mod_SW_Show_Cameo(SuperWeaponTypeClass const *sw)
{
    if (!ra2port_mod_active() || !sw) return 1;
    SWExtData *slot = get_sw(sw, false);
    return (!slot || slot->show_cameo) ? 1 : 0;
}

int Yr_Mod_SW_Play_Ready_EVA(SuperWeaponTypeClass const *sw)
{
    if (!ra2port_mod_active() || !sw) return 0;
    SWExtData *slot = get_sw(sw, false);
    if (!slot || !slot->eva_ready[0]) return 0;
    VoxClass::Play(slot->eva_ready);
    return 1;
}

void Yr_Mod_SW_On_AI_Ready(SuperClass *super)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return;
    if (!super->Is_Ready() || super->IsSuspended) return;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot || !slot->auto_fire) return;
    Cell target = super->House->BaseCenter;
    if (target == CELL_NONE) target = Cell(0, 0);
    super->Discharged(false, target);
}

int Yr_Mod_SW_Check_Afford(SuperClass *super)
{
    if (!ra2port_mod_active() || !super || !super->Class || !super->House) return 1;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot || slot->money_amount == 0) return 1;

    int avail = (int)super->House->Available_Money();
    if (!yr_mod_sw::can_afford(avail, slot->money_amount)) {
        if (super->House->Is_Human_Player()) {
            VoxClass::Play("EVA_InsufficientFunds");
        }
        return 0;
    }
    if (slot->money_amount < 0) {
        super->House->Spend_Money(-slot->money_amount);
    } else {
        super->House->Refund_Money(slot->money_amount);
    }
    return 1;
}

void Yr_Mod_SW_Post_Launch(SuperClass *super, Cell const &cell)
{
    if (!ra2port_mod_active() || !super || !super->Class) return;
    SWExtData *slot = get_sw(super->Class, false);
    if (!slot) return;

    Coord coord = Map[cell].Center_Coord();
    if (slot->sound_index >= 0) {
        VocClass::PlayIndexAtPos(slot->sound_index, coord, 0);
    }
    if (slot->anim) {
        new AnimClass(slot->anim, coord, 0, 1, ShapeFlags_Type(0x600), 0, false);
    }
    if (slot->eva_activated[0]) {
        VoxClass::Play(slot->eva_activated);
    }
    if ((slot->custom_kind == (int)yr_mod_sw::SW_KIND_GENERIC_WARHEAD ||
         (super->Class->Type == SUPER_NONE && slot->warhead != NULL)) &&
        slot->warhead != NULL) {
        Explosion_Damage(coord, slot->damage, NULL, slot->warhead, false, super->House);
    }
}
