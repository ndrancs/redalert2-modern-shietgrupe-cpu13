// SPDX-License-Identifier: GPL-3.0-or-later
// Generic Ares PCX sidebar cameo support: CameoPCX=, AltCameoPCX=, and
// SuperWeaponType SidebarPCX=, clipped to 60x48 without stretching.
// Pure C storage (no C++ STL headers) because yr_units_objs defines WIN32
// under NDK libc++.
#include "always.h"
#include "globals.h"
#include "ini.h"
#include "ccini.h"
#include "_rules.h"
#include "techtype.h"
#include "surface.h"
#include "rect.h"
#include "srfcache.h"
#include "yr_mod_cameo_helpers.hpp"

#include <stdio.h>
#include <string.h>

extern "C" int ra2port_mod_active();
extern int Yr_Mod_SW_Cameo_Priority(int sw_id);
extern TechnoTypeClass const * __fastcall Fetch_Techno_Type(RTTIType type, int id);

namespace {

static const int kMaxTechnoCameos = 4096;
static const int kTechnoHashMask = 8191;
static const int kMaxSuperCameos = 2048;

struct TechnoCameoEntry {
    TechnoTypeClass const *type;
    char normal_pcx[32];
    char alt_pcx[32];
    int priority;
};

struct SuperCameoEntry {
    bool valid;
    char pcx[32];
};

static inline uint32_t cameo_ptr_hash(void const *p)
{
    uintptr_t v = (uintptr_t)p;
    v ^= v >> 16;
    return (uint32_t)((v >> 4) * 2654435761u);
}

TechnoCameoEntry g_techno_cameos[kMaxTechnoCameos];
int g_techno_hash[kTechnoHashMask + 1];  // 1-based index into g_techno_cameos, 0 = empty
int g_techno_count = 0;

SuperCameoEntry g_super_cameos[kMaxSuperCameos];

TechnoCameoEntry *find_or_add_techno(TechnoTypeClass const *type)
{
    if (!type) return NULL;
    uint32_t idx = cameo_ptr_hash(type) & kTechnoHashMask;
    while (g_techno_hash[idx] != 0) {
        int slot_i = g_techno_hash[idx] - 1;
        if (g_techno_cameos[slot_i].type == type) return &g_techno_cameos[slot_i];
        idx = (idx + 1u) & kTechnoHashMask;
    }
    if (g_techno_count >= kMaxTechnoCameos) return NULL;
    int slot_i = g_techno_count++;
    g_techno_hash[idx] = slot_i + 1;
    TechnoCameoEntry *e = &g_techno_cameos[slot_i];
    memset(e, 0, sizeof(*e));
    e->type = type;
    return e;
}

TechnoCameoEntry const *find_techno(TechnoTypeClass const *type)
{
    if (!type || g_techno_count == 0) return NULL;
    uint32_t idx = cameo_ptr_hash(type) & kTechnoHashMask;
    while (g_techno_hash[idx] != 0) {
        int slot_i = g_techno_hash[idx] - 1;
        if (g_techno_cameos[slot_i].type == type) return &g_techno_cameos[slot_i];
        idx = (idx + 1u) & kTechnoHashMask;
    }
    return NULL;
}

SuperCameoEntry *find_or_add_super(int sw_index)
{
    if (sw_index < 0 || sw_index >= kMaxSuperCameos) return NULL;
    SuperCameoEntry *e = &g_super_cameos[sw_index];
    if (!e->valid) {
        e->pcx[0] = '\0';
        e->valid = true;
    }
    return e;
}

SuperCameoEntry const *find_super(int sw_index)
{
    if (sw_index < 0 || sw_index >= kMaxSuperCameos) return NULL;
    SuperCameoEntry const *e = &g_super_cameos[sw_index];
    return e->valid ? e : NULL;
}

int blit_pcx_cameo(Surface *dst, char const *name, int x, int y,
                   int clip_x, int clip_y, int clip_w, int clip_h)
{
    if (!dst || !name || !*name) return 0;
    Surface *pcx = SurfaceCache.GetSurface(name, NULL);
    if (!pcx) return 0;
    Rect src_rect = pcx->Get_Rect();
    int w = 0;
    int h = 0;
    yr_mod_cameo::clamp_cameo_extent(src_rect.Width, src_rect.Height, &w, &h);
    if (w <= 0 || h <= 0) return 0;
    int sx = 0, sy = 0, dx = x, dy = y, cw = w, ch = h;
    if (!yr_mod_cameo::clip_cameo_blit(x, y, w, h, clip_x, clip_y, clip_w, clip_h,
                                       &sx, &sy, &dx, &dy, &cw, &ch)) {
        return 1; // Fully clipped out of the cameo viewport; suppress SHP fallback bleed.
    }
    Rect clip_src(sx, sy, cw, ch);
    Rect dst_rect(dx, dy, cw, ch);
    dst->Blit_From(dst_rect, *pcx, clip_src, false, false);
    return 1;
}

}  // namespace

void Yr_Mod_Cameo_Read_Techno(TechnoTypeClass const *type, char const *graphic_name)
{
    if (!ra2port_mod_active() || !type || !graphic_name || !*graphic_name) return;
    char raw[128];
    bool has_normal = ArtINI.Is_Present(graphic_name, "CameoPCX");
    bool has_alt = ArtINI.Is_Present(graphic_name, "AltCameoPCX");
    if (!has_normal && !has_alt) return;
    TechnoCameoEntry *e = find_or_add_techno(type);
    if (!e) return;
    if (has_normal) {
        raw[0] = '\0';
        ArtINI.Get_String(graphic_name, "CameoPCX", "", raw, sizeof(raw));
        yr_mod_cameo::normalize_pcx_name(raw, e->normal_pcx, sizeof(e->normal_pcx));
    }
    if (has_alt) {
        raw[0] = '\0';
        ArtINI.Get_String(graphic_name, "AltCameoPCX", "", raw, sizeof(raw));
        yr_mod_cameo::normalize_pcx_name(raw, e->alt_pcx, sizeof(e->alt_pcx));
    }
}

void Yr_Mod_Cameo_Read_Priority(TechnoTypeClass const *type, CCINIClass const &ini)
{
    if (!ra2port_mod_active() || !type) return;
    char const *sec = type->Name();
    if (!sec || !*sec || !ini.Is_Present(sec, "CameoPriority")) return;
    TechnoCameoEntry *e = find_or_add_techno(type);
    if (!e) return;
    e->priority = ini.Get_Int(sec, "CameoPriority", e->priority);
}

int Yr_Mod_Cameo_Priority(RTTIType type, int id)
{
    if (!ra2port_mod_active()) return 0;
    if (type == RTTI_SPECIAL || type == RTTI_SUPERWEAPON || type == RTTI_SUPERWEAPONTYPE) {
        return Yr_Mod_SW_Cameo_Priority(id);
    }
    TechnoTypeClass const *obj = Fetch_Techno_Type(type, id);
    if (!obj) return 0;
    TechnoCameoEntry const *e = find_techno(obj);
    return e ? e->priority : 0;
}

void Yr_Mod_Cameo_Read_Super(int sw_index, CCINIClass const &ini, char const *section)
{
    if (!ra2port_mod_active() || sw_index < 0 || !section || !*section) return;
    if (!ini.Is_Present(section, "SidebarPCX")) return;
    char raw[128];
    raw[0] = '\0';
    ini.Get_String(section, "SidebarPCX", "", raw, sizeof(raw));
    SuperCameoEntry *e = find_or_add_super(sw_index);
    if (!e) return;
    yr_mod_cameo::normalize_pcx_name(raw, e->pcx, sizeof(e->pcx));
}

int Yr_Mod_Cameo_Blit_PCX_Clipped(Surface *dst, int buildable_type, int buildable_id,
                                  TechnoTypeClass const *obj, int x, int y,
                                  int clip_x, int clip_y, int clip_w, int clip_h)
{
    if (!ra2port_mod_active() || !dst) return 0;
    if (buildable_type == RTTI_SPECIAL) {
        SuperCameoEntry const *se = find_super(buildable_id);
        if (!se || !se->pcx[0]) return 0;
        return blit_pcx_cameo(dst, se->pcx, x, y, clip_x, clip_y, clip_w, clip_h);
    }
    TechnoCameoEntry const *te = find_techno(obj);
    if (!te) return 0;
    bool is_elite = false;
    if (obj && obj->AltCameoData != NULL && obj->Get_Cameo_Data() == obj->AltCameoData) {
        is_elite = true;
    }
    char const *chosen = yr_mod_cameo::pick_cameo_pcx(te->normal_pcx, te->alt_pcx, is_elite);
    if (chosen && blit_pcx_cameo(dst, chosen, x, y, clip_x, clip_y, clip_w, clip_h)) {
        return 1;
    }
    if (is_elite && te->normal_pcx[0]) {
        return blit_pcx_cameo(dst, te->normal_pcx, x, y, clip_x, clip_y, clip_w, clip_h);
    }
    return 0;
}

int Yr_Mod_Cameo_Blit_PCX(Surface *dst, int buildable_type, int buildable_id,
                          TechnoTypeClass const *obj, int x, int y)
{
    if (!dst) return 0;
    return Yr_Mod_Cameo_Blit_PCX_Clipped(dst, buildable_type, buildable_id, obj, x, y,
                                         0, 0, dst->Get_Width(), dst->Get_Height());
}
