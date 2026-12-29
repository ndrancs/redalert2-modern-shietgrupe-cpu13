// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares building & anim extensions:
// - Foundation=Custom (Foundation.X/Y, Foundation.N, FoundationOutline.*)
// - Per-building BuildupTime=, SellTime=, IsPassable=
// - Anim CustomPalette= (with ~~~ theater token substitution)
// Pure C storage (no C++ STL headers) because yr_units_objs defines WIN32
// under NDK libc++.
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "ccini.h"
#include "_rules.h"
#include "_theater.h"
#include "_palette.h"
#include "_surface.h"
#include "builtype.h"
#include "building.h"
#include "anim.h"
#include "animtype.h"
#include "house.h"
#include "map.h"
#include "mission.h"
#include "ccfile.h"
#include "convert.h"
#include "data.h"
#include "palette.h"
#include "rgb.h"
#include "scenario.h"
#include "sun.h"
#include "yr_mod_building_helpers.hpp"

#include <stdio.h>
#include <string.h>

extern "C" int ra2port_mod_active();

namespace {

static const int kMaxBuildings = 2048;
static const int kMaxOccupy = 256;
static const int kMaxOutline = 160;
static const int kMinOutlineSlots = 30;
static const int kMaxAnimPalettes = 1024;
static const int kMaxCachedPalFiles = 128;

struct BuildingExtData {
    BuildingTypeClass const *btype;
    bool has_custom_foundation;
    int custom_w;
    int custom_h;
    Cell occupy[kMaxOccupy + 4];
    Cell outline[kMaxOutline + 4];
    double buildup_time;
    double sell_time;
    bool is_passable;
    char rubble_destroyed[32];
    char rubble_anim[32];
};

struct AnimPalExtData {
    AnimTypeClass const *atype;
    char custom_palette[64];
    int cached_theater;
    ConvertClass *cached_convert;
};

struct CachedPaletteEntry {
    char filename[64];
    ConvertClass *convert;
};

static inline uint32_t bldg_ptr_hash(void const *p)
{
    uintptr_t v = (uintptr_t)p;
    v ^= v >> 16;
    return (uint32_t)((v >> 4) * 2654435761u);
}

static const int kBldgHashMask = 4095;
static const int kAnimPalHashMask = 2047;

BuildingExtData g_bldg[kMaxBuildings];
int g_bldg_hash[kBldgHashMask + 1];  // 1-based index into g_bldg, 0 = empty
int g_bldg_count = 0;

AnimPalExtData g_anim_pal[kMaxAnimPalettes];
int g_anim_pal_hash[kAnimPalHashMask + 1];  // 1-based index into g_anim_pal, 0 = empty
int g_anim_pal_count = 0;

CachedPaletteEntry g_pal_cache[kMaxCachedPalFiles];
int g_pal_cache_count = 0;

BuildingExtData *get_bldg(BuildingTypeClass const *btype, bool create)
{
    if (!btype) return NULL;
    if (!create && g_bldg_count == 0) return NULL;
    uint32_t idx = bldg_ptr_hash(btype) & kBldgHashMask;
    while (g_bldg_hash[idx] != 0) {
        int slot_i = g_bldg_hash[idx] - 1;
        if (g_bldg[slot_i].btype == btype) return &g_bldg[slot_i];
        idx = (idx + 1u) & kBldgHashMask;
    }
    if (!create || g_bldg_count >= kMaxBuildings) return NULL;
    int slot_i = g_bldg_count++;
    g_bldg_hash[idx] = slot_i + 1;
    BuildingExtData *slot = &g_bldg[slot_i];
    memset(slot, 0, sizeof(*slot));
    slot->btype = btype;
    slot->buildup_time = -1.0;
    slot->sell_time = -1.0;
    return slot;
}

AnimPalExtData *get_anim_pal(AnimTypeClass const *atype, bool create)
{
    if (!atype) return NULL;
    if (!create && g_anim_pal_count == 0) return NULL;
    uint32_t idx = bldg_ptr_hash(atype) & kAnimPalHashMask;
    while (g_anim_pal_hash[idx] != 0) {
        int slot_i = g_anim_pal_hash[idx] - 1;
        if (g_anim_pal[slot_i].atype == atype) return &g_anim_pal[slot_i];
        idx = (idx + 1u) & kAnimPalHashMask;
    }
    if (!create || g_anim_pal_count >= kMaxAnimPalettes) return NULL;
    int slot_i = g_anim_pal_count++;
    g_anim_pal_hash[idx] = slot_i + 1;
    AnimPalExtData *slot = &g_anim_pal[slot_i];
    memset(slot, 0, sizeof(*slot));
    slot->atype = atype;
    slot->cached_theater = -1;
    return slot;
}

ConvertClass *load_or_find_palette(char const *filename)
{
    if (!filename || !filename[0] || !VisibleSurface) return NULL;

    for (int i = 0; i < g_pal_cache_count; ++i) {
        if (stricmp(g_pal_cache[i].filename, filename) == 0) {
            return g_pal_cache[i].convert;
        }
    }

    CCFileClass file(filename);
    ConvertClass *conv = NULL;
    if (file.Is_Available() && file.Size() >= 768) {
        unsigned char *raw = (unsigned char *)Load_Alloc_Data(file);
        if (raw != NULL) {
            PaletteClass pal;
            for (int i = 0; i < 256; ++i) {
                pal[i] = RGBClass(
                    (unsigned char)(raw[i * 3 + 0] << 2),
                    (unsigned char)(raw[i * 3 + 1] << 2),
                    (unsigned char)(raw[i * 3 + 2] << 2));
            }
            delete[] raw;
            conv = new ConvertClass(pal, GamePalette, *VisibleSurface, 0x35, false);
        }
        file.Close();
    }

    if (g_pal_cache_count < kMaxCachedPalFiles) {
        CachedPaletteEntry *entry = &g_pal_cache[g_pal_cache_count++];
        strncpy(entry->filename, filename, sizeof(entry->filename) - 1);
        entry->filename[sizeof(entry->filename) - 1] = '\0';
        entry->convert = conv;
    }
    return conv;
}

}  // namespace

static int g_custom_foundation_logged = 0;

void Yr_Mod_Building_Clear(void)
{
    g_custom_foundation_logged = 0;
    for (int i = 0; i < g_pal_cache_count; ++i) {
        if (g_pal_cache[i].convert) {
            delete g_pal_cache[i].convert;
            g_pal_cache[i].convert = NULL;
        }
    }
    g_pal_cache_count = 0;
    for (int i = 0; i < g_anim_pal_count; ++i) {
        g_anim_pal[i].cached_theater = -1;
        g_anim_pal[i].cached_convert = NULL;
    }
}

void Yr_Mod_Building_Read_INI(BuildingTypeClass *btype, CCINIClass const &ini)
{
    if (!ra2port_mod_active() || !btype) return;

    char buf[128];
    char key[48];
    bool interesting = false;
    bool has_custom = false;
    int custom_w = 1;
    int custom_h = 1;
    int occ_x[kMaxOccupy];
    int occ_y[kMaxOccupy];
    int occ_count = 0;
    int out_x[kMaxOutline];
    int out_y[kMaxOutline];
    int out_count = 0;
    double buildup_time = -1.0;
    double sell_time = -1.0;
    bool is_passable = false;
    char rubble_destroyed[32];
    char rubble_anim[32];
    rubble_destroyed[0] = '\0';
    rubble_anim[0] = '\0';

    // Match builtype.cpp:1275-1278 precedence: IniName overrides GraphicName if present.
    char const *fsec = NULL;
    if (btype->IniName[0] && ArtINI.Is_Present(btype->IniName, "Foundation")) {
        fsec = btype->IniName;
    } else if (btype->GraphicName[0] && ArtINI.Is_Present(btype->GraphicName, "Foundation")) {
        fsec = btype->GraphicName;
    }

    if (fsec) {
        buf[0] = '\0';
        ArtINI.Get_String(fsec, "Foundation", "", buf, sizeof(buf));
        int parsed_w = 0, parsed_h = 0;
        if (yr_mod_building::is_custom_foundation_token(buf)) {
            has_custom = true;
            interesting = true;
            char const *dsec = fsec;
            if (!ArtINI.Is_Present(dsec, "Foundation.X") && btype->GraphicName[0] &&
                ArtINI.Is_Present(btype->GraphicName, "Foundation.X")) {
                dsec = btype->GraphicName;
            }
            custom_w = yr_mod_building::clamp_foundation_dim(ArtINI.Get_Int(dsec, "Foundation.X", 1));
            custom_h = yr_mod_building::clamp_foundation_dim(ArtINI.Get_Int(dsec, "Foundation.Y", 1));

            int max_cells = custom_w * custom_h;
            if (max_cells > kMaxOccupy) max_cells = kMaxOccupy;

            for (int i = 0; i < max_cells; ++i) {
                sprintf(key, "Foundation.%d", i);
                if (!ArtINI.Is_Present(dsec, key)) continue;
                buf[0] = '\0';
                ArtINI.Get_String(dsec, key, "", buf, sizeof(buf));
                int cx = 0, cy = 0;
                if (yr_mod_building::parse_cell_pair(buf, cx, cy)) {
                    occ_x[occ_count] = cx;
                    occ_y[occ_count] = cy;
                    ++occ_count;
                }
            }

            if (occ_count == 0) {
                occ_count = yr_mod_building::generate_default_rect_cells(
                    custom_w, custom_h, occ_x, occ_y, kMaxOccupy);
            }

            int outline_len = ArtINI.Get_Int(dsec, "FoundationOutline.Length", 0);
            if (outline_len > 0) {
                if (outline_len > kMaxOutline) outline_len = kMaxOutline;
                for (int i = 0; i < outline_len; ++i) {
                    sprintf(key, "FoundationOutline.%d", i);
                    if (!ArtINI.Is_Present(dsec, key)) continue;
                    buf[0] = '\0';
                    ArtINI.Get_String(dsec, key, "", buf, sizeof(buf));
                    int ox = 0, oy = 0;
                    if (yr_mod_building::parse_cell_pair(buf, ox, oy)) {
                        out_x[out_count] = ox;
                        out_y[out_count] = oy;
                        ++out_count;
                    }
                }
            }

            if (out_count == 0) {
                out_count = yr_mod_building::generate_perimeter_outline(
                    occ_x, occ_y, occ_count, out_x, out_y, kMaxOutline);
            }
        } else if (yr_mod_building::parse_wxh_foundation(buf, parsed_w, parsed_h) &&
                   !yr_mod_building::is_stock_foundation_dims(parsed_w, parsed_h)) {
            has_custom = true;
            interesting = true;
            custom_w = parsed_w;
            custom_h = parsed_h;
            occ_count = yr_mod_building::generate_default_rect_cells(
                custom_w, custom_h, occ_x, occ_y, kMaxOccupy);
            out_count = yr_mod_building::generate_perimeter_outline(
                occ_x, occ_y, occ_count, out_x, out_y, kMaxOutline);
        }
    }

    char const *sec = btype->IniName;
    if (sec && sec[0]) {
        if (ini.Is_Present(sec, "BuildupTime")) {
            buildup_time = ini.Get_Float(sec, "BuildupTime", -1.0);
            if (buildup_time >= 0.0) interesting = true;
        }
        if (ini.Is_Present(sec, "SellTime")) {
            sell_time = ini.Get_Float(sec, "SellTime", -1.0);
            if (sell_time >= 0.0) interesting = true;
        }
        if (ini.Is_Present(sec, "IsPassable")) {
            buf[0] = '\0';
            ini.Get_String(sec, "IsPassable", "", buf, sizeof(buf));
            if (yr_mod_building::parse_optional_bool(buf) == 1) {
                is_passable = true;
                interesting = true;
            }
        }
        if (ini.Is_Present(sec, "Rubble.Destroyed")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Rubble.Destroyed", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_building::is_clear_token(buf)) {
                strncpy(rubble_destroyed, buf, sizeof(rubble_destroyed) - 1);
                rubble_destroyed[sizeof(rubble_destroyed) - 1] = '\0';
                interesting = true;
            }
        }
        if (ini.Is_Present(sec, "Rubble.Destroyed.Anim")) {
            buf[0] = '\0';
            ini.Get_String(sec, "Rubble.Destroyed.Anim", "", buf, sizeof(buf));
            if (buf[0] && !yr_mod_building::is_clear_token(buf)) {
                strncpy(rubble_anim, buf, sizeof(rubble_anim) - 1);
                rubble_anim[sizeof(rubble_anim) - 1] = '\0';
                interesting = true;
            }
        }
    }

    if (!interesting) return;
    BuildingExtData *slot = get_bldg(btype, true);
    if (!slot) return;

    if (has_custom) {
        slot->has_custom_foundation = true;
        slot->custom_w = custom_w;
        slot->custom_h = custom_h;

        for (int i = 0; i < occ_count; ++i) {
            slot->occupy[i] = Cell((short)occ_x[i], (short)occ_y[i]);
        }
        slot->occupy[occ_count] = REFRESH_EOL;

        for (int i = 0; i < out_count; ++i) {
            slot->outline[i] = Cell((short)out_x[i], (short)out_y[i]);
        }
        int pad_end = out_count < kMinOutlineSlots ? kMinOutlineSlots : out_count;
        if (pad_end > kMaxOutline) pad_end = kMaxOutline;
        for (int i = out_count; i <= pad_end; ++i) {
            slot->outline[i] = REFRESH_EOL;
        }

        btype->OccupyList = slot->occupy;
        btype->ExitList = slot->outline;
        if (g_custom_foundation_logged < 5) {
            ++g_custom_foundation_logged;
            fprintf(stderr, "mod: custom foundation [%s] %dx%d (%d cells, %d outline)\n",
                    (char const *)btype->IniName, custom_w, custom_h, occ_count, out_count);
        }
    }

    if (buildup_time >= 0.0) slot->buildup_time = buildup_time;
    if (sell_time >= 0.0) slot->sell_time = sell_time;
    if (is_passable) slot->is_passable = true;
    if (rubble_destroyed[0]) {
        strncpy(slot->rubble_destroyed, rubble_destroyed, sizeof(slot->rubble_destroyed) - 1);
        slot->rubble_destroyed[sizeof(slot->rubble_destroyed) - 1] = '\0';
    }
    if (rubble_anim[0]) {
        strncpy(slot->rubble_anim, rubble_anim, sizeof(slot->rubble_anim) - 1);
        slot->rubble_anim[sizeof(slot->rubble_anim) - 1] = '\0';
    }
}

void Yr_Mod_Building_On_Destroy(BuildingClass *bldg)
{
    if (!ra2port_mod_active() || !bldg || !bldg->Class || !bldg->House) return;
    if (bldg->Get_Mission() == MISSION_DECONSTRUCTION || bldg->MissionQueue == MISSION_DECONSTRUCTION) return;
    BuildingExtData *slot = get_bldg(bldg->Class, false);
    if (!slot || !slot->rubble_destroyed[0]) return;

    static bool s_rubble_busy = false;
    if (s_rubble_busy) return;

    BuildingTypeClass *rbt = NULL;
    for (int i = 0; i < BuildingTypes.Count(); ++i) {
        if (BuildingTypes[i] && stricmp(BuildingTypes[i]->Name(), slot->rubble_destroyed) == 0) {
            rbt = BuildingTypes[i];
            break;
        }
    }
    if (!rbt) return;

    Coord where = bldg->Center_Coord();
    HouseClass *owner = bldg->House;
    s_rubble_busy = true;
    BuildingClass *rubble = new BuildingClass(rbt, owner);
    if (rubble) {
        if (rubble->Unlimbo(where, DIR_N)) {
            rubble->QueueMission(MISSION_GUARD, false);
            owner->IsRecalcNeeded = true;
        } else {
            delete rubble;
        }
    }
    if (slot->rubble_anim[0]) {
        int aidx = AnimTypeClass::From_Name(slot->rubble_anim);
        if (aidx >= 0 && aidx < AnimTypes.Count() && AnimTypes[aidx]) {
            new AnimClass(AnimTypes[aidx], where, 0, 1, ShapeFlags_Type(0x600), 0, false);
        }
    }
    s_rubble_busy = false;
}

void Yr_Mod_Building_Post_Load(BuildingTypeClass *btype)
{
    if (!ra2port_mod_active() || !btype) return;
    BuildingExtData *slot = get_bldg(btype, false);
    if (slot && slot->has_custom_foundation) {
        btype->OccupyList = slot->occupy;
        btype->ExitList = slot->outline;
    }
}

int Yr_Mod_Building_Width(BuildingTypeClass const *btype)
{
    if (!ra2port_mod_active() || !btype) return -1;
    BuildingExtData *slot = get_bldg(btype, false);
    return (slot && slot->has_custom_foundation) ? slot->custom_w : -1;
}

int Yr_Mod_Building_Height(BuildingTypeClass const *btype)
{
    if (!ra2port_mod_active() || !btype) return -1;
    BuildingExtData *slot = get_bldg(btype, false);
    return (slot && slot->has_custom_foundation) ? slot->custom_h : -1;
}

Cell const *Yr_Mod_Building_Exit_List(BuildingTypeClass const *btype)
{
    if (!ra2port_mod_active() || !btype) return NULL;
    BuildingExtData *slot = get_bldg(btype, false);
    return (slot && slot->has_custom_foundation) ? slot->outline : NULL;
}

double Yr_Mod_Building_Buildup_Time(BuildingTypeClass const *btype)
{
    if (!ra2port_mod_active() || !btype) return -1.0;
    BuildingExtData *slot = get_bldg(btype, false);
    return (slot && slot->buildup_time >= 0.0) ? slot->buildup_time : -1.0;
}

int Yr_Mod_Building_Is_Passable(BuildingTypeClass const *btype)
{
    if (!ra2port_mod_active() || !btype) return 0;
    BuildingExtData *slot = get_bldg(btype, false);
    return (slot && slot->is_passable) ? 1 : 0;
}

void Yr_Mod_Anim_Read_INI(AnimTypeClass *atype)
{
    if (!ra2port_mod_active() || !atype) return;

    char const *sec = NULL;
    if (atype->IniName[0] && ArtINI.Is_Present(atype->IniName, "CustomPalette")) {
        sec = atype->IniName;
    } else if (atype->GraphicName[0] && ArtINI.Is_Present(atype->GraphicName, "CustomPalette")) {
        sec = atype->GraphicName;
    }
    if (!sec) return;

    char raw[64];
    raw[0] = '\0';
    ArtINI.Get_String(sec, "CustomPalette", "", raw, sizeof(raw));
    char trimmed[64];
    yr_mod_building::copy_trimmed(raw, trimmed, sizeof(trimmed));
    if (!trimmed[0] || yr_mod_building::is_clear_token(trimmed)) return;

    AnimPalExtData *slot = get_anim_pal(atype, true);
    if (!slot) return;
    strncpy(slot->custom_palette, trimmed, sizeof(slot->custom_palette) - 1);
    slot->custom_palette[sizeof(slot->custom_palette) - 1] = '\0';
    slot->cached_theater = -1;
    slot->cached_convert = NULL;
}

ConvertClass *Yr_Mod_Anim_Custom_Palette(AnimTypeClass const *atype)
{
    if (!ra2port_mod_active() || !atype || !Scen) return NULL;
    AnimPalExtData *slot = get_anim_pal(atype, false);
    if (!slot || !slot->custom_palette[0]) return NULL;

    int theater = (int)Scen->Theater;
    if (theater < 0 || theater >= THEATER_COUNT) theater = 0;

    if (slot->cached_theater == theater) {
        return slot->cached_convert;
    }

    char resolved[64];
    if (!yr_mod_building::substitute_theater_token(
            slot->custom_palette, Theaters[theater].Suffix, resolved, (int)sizeof(resolved))) {
        slot->cached_theater = theater;
        slot->cached_convert = NULL;
        return NULL;
    }

    slot->cached_convert = load_or_find_palette(resolved);
    slot->cached_theater = theater;
    return slot->cached_convert;
}
