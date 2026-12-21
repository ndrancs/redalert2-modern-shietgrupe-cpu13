# Subsystem: Anim / AnimType (Phobos B6c)

Pinned Phobos `6878a4949cc54e19cf998b7b7656091779485d0f`.
Audited against the worktree's `vendor/ra2-decomp` (engine anchors) and
`E:\Temp\ra2yr-ares-2bbe99d` (Ares reference, BSD-4-Clause, never merged).

Upstream files in scope:

| File | Lines | What it owns |
| --- | --- | --- |
| `src/Ext/AnimType/Body.h` | 174 | AnimType extension fields, CreateUnit parasitic type |
| `src/Ext/AnimType/Body.cpp` | 285 | `LoadFromINIFile`, `ProcessDestroyAnims`, CTOR/INI/SDDTOR hooks, save/load |
| `src/Ext/Anim/Body.h` | 124 | per-AnimClass extension state |
| `src/Ext/Anim/Body.cpp` | 600 | constructors/destructor, owner house, ChangeAnimType, fire anims, save/load, CTOR/DTOR hooks |
| `src/Ext/Anim/Hooks.cpp` | 757 | 40 AI/draw/expire hooks and 4 patches |
| `src/Ext/Anim/Hooks.AnimCreateUnit.cpp` | 78 | Anim-to-Unit hooks |

`AnimExt` is also used from other subsystems (`Techno`, `Warhead`, `Weapon`,
`Shield`, `AttachEffect`, `Building`, `Bullet`, ...): those are dependencies,
not this subsystem's implementation.

## Status vocabulary

- `integrated` - wired into the engine (fixup + host side + glue), CI-built.
- `implemented` - the logic/model exists in the tree but is not wired into the
  engine yet (`yr/glue/yr_anim_ext.hpp` and the host test below).
- `host_tested` - covered by a host test that CI runs.
- `gameplay_validated` - only a P5 device run may claim this.
- `inherited (engine)` / `inherited (Ares)` - already provided by the engine
  or by the Ares layer; never reimplemented.
- `unsupported` - with the reason and impact.

This audit adds `yr/glue/yr_anim_ext.hpp` (pure model, adapted from Phobos)
and `tests/yr_anim_test.cpp`. Nothing in this batch is wired into the engine,
so no row below is `integrated` except the pre-existing `XDrawOffset`.

## Engine anchors (`vendor/ra2-decomp`)

| Anchor | File:line | Phobos hook addresses it hosts |
| --- | --- | --- |
| `AnimClass::AnimClass` | `src/anim.cpp:109` | 0x421EA0, 0x422126, 0x4226F0, 0x4226F6, 0x421EF4, 0x42276D |
| `AnimClass::~AnimClass` | `src/anim.cpp:308` | 0x422967, 0x426598 |
| `AnimClass::Bounce_AI` | `src/anim.cpp:424` | 0x423939 |
| `AnimClass::AI` | `src/anim.cpp:465` | 0x423B95, 0x423CC7, 0x4242E1, 0x424538/0x42453E, 0x42465D, 0x424807, 0x424932 |
| `AnimClass::Attach_To` | `src/anim.cpp:725` | 0x424C3D |
| `AnimClass::In_Which_Layer` | `src/anim.cpp:778` | 0x424CB0 |
| `AnimClass::Start` | `src/anim.cpp:790` | 0x424CF1 |
| `AnimClass::Middle` | `src/anim.cpp:829` | 0x425060, 0x4250C9, 0x4250E1, 0x42511B, 0x42513F |
| `AnimClass::Detach` | `src/anim.cpp:871` | 0x425174 |
| `AnimClass::Draw_It` | `src/anim.cpp:1407` | 0x422CD8, 0x423122, 0x423061, 0x423183, 0x4232BF, 0x4232E2, 0x423365, 0x423654, 0x423660, 0x4236F0, 0x423855 |
| `AnimTypeClass::Read_INI` | `src/animtype.cpp:290` | 0x4287DC (shared with Ares) |
| `AnimTypeClass::~AnimTypeClass` | `src/animtype.cpp:165` | 0x428EA8 |
| `AnimTypeClass::AnimTypeClass` | `src/animtype.cpp:68` | 0x42784B |
| `CellClass::Recalc_Attributes` | `src/cell.cpp:862` | 0x47DA74 |
| `ParticleSystemClass::~ParticleSystemClass` | `src/partsys.cpp:144` | 0x62E08B |
| `UnitClass::Take_Damage` | `src/unit.cpp:945` | 0x737F6D |
| `UnitClass::Destroy` | `src/unit.cpp:5500` | 0x738807 |
| `TechnoClass::Fire_At` | `src/techno.cpp:3520` | 0x6FF42B |
| `AnimClass::_GetCenterCoords` vtable | not in the pinned decomp subset | 0x7E339C (mapped only) |
| `GenerateColorSpread` | not in the pinned decomp subset | 0x68C4C4 |

## AnimType INI capability matrix

Section keys are read from the art INI section named after the type
(`AnimTypeClass::Read_INI`). Evidence column: `H` = `yr/glue/yr_anim_ext.hpp`,
`T` = `tests/yr_anim_test.cpp`, `F` = `yr/fixups.json`.

| INI key | Phobos semantics | Status | Evidence / notes |
| --- | --- | --- | --- |
| `CustomPalette` | custom palette converter for drawing | inherited (Ares) when enabled; `implemented` (name) in H | Ares `src/ares_animpal.cpp` owns it. Phobos-only build has no palette until a draw seam is added. |
| `XDrawOffset` | horizontal draw offset | integrated | F rows 409-413; `yr/glue/yr_anim.hpp`; host test in `tests/yr_ext_host_test.cpp`. |
| `XDrawOffset.ApplyBracketWidth` | align to health-bar bracket width | implemented (parsed) | H. Needs the Draw_It seam plus bracket geometry. |
| `XDrawOffset.InvertBracketShift` | mirror bracket shift | implemented (parsed) | H. |
| `XDrawOffset.BracketAdjust` | extra bracket offset | implemented (parsed) | H. |
| `XDrawOffset.BracketAdjust.Buildings` | building bracket override | implemented (parsed, Nullable) | H. |
| `YDrawOffset.ApplyBracketHeight` | align to bracket height | implemented (parsed) | H. Engine already has plain `YDrawOffset` (`animtype.h:67`). |
| `YDrawOffset.InvertBracketShift` | mirror bracket shift | implemented (parsed) | H. |
| `YDrawOffset.BracketAdjust` | extra bracket offset | implemented (parsed) | H. |
| `YDrawOffset.BracketAdjust.Buildings` | building bracket override | implemented (parsed, Nullable) | H. |
| `HideIfNoOre.Threshold` | hide while contained tiberium <= abs(threshold) | integrated | H `anim_hide_if_no_ore`; T. Hook 0x423B95 wired at `AnimClass::AI`; the threshold comes from the generic INI table. |
| `Layer.UseObjectLayer` | attached anim takes the object's layer | implemented (parsed) | H. Engine `In_Which_Layer` already returns ground for attached anims. Hook 0x424CB0 not wired. |
| `AttachedAnimPosition` | Default / Center / Ground placement | implemented + parse | H; T. Engine `_GetCenterCoords`/`Attach_To` already place attached anims. Hooks 0x424C3D + vtable 0x7E339C not wired. |
| `Weapon` | detonate a weapon instead of the type warhead | implemented (name) | H. Needs `WeaponTypeExt::DetonateAt` (Weapon subsystem). Hook 0x42453E not wired. |
| `Damage.Delay` | one point of damage every N updates | implemented + helper | H `anim_damage_step`; T. Hook 0x42453E. |
| `Damage.DealtByInvoker` | credit the invoker/owner house | implemented (parsed) | H. Needs Anim invoker plumbing + `AnimDamage.DealtByInvoker` rules global. |
| `Damage.ApplyOncePerLoop` | deal damage only on the first frame | implemented + helper | H; T. |
| `Damage.ApplyFirepowerMult` | scale by the invoker's firepower | implemented (parsed) | H. Needs Techno firepower multiplier (Techno subsystem). |
| `ExplodeOnWater` | debris expires even over water | implemented (parsed) | H. Hook 0x423CC7 not wired. |
| `Warhead.Detonate` | `DetonateAt` instead of `DamageArea` | implemented (parsed) | H. Hook 0x423CC7. |
| `WakeAnim` | custom water wake list | implemented (names) | H. Hook 0x423CC7. Engine already spawns `Rule->Wake` and `Rule->SplashList`. |
| `SplashAnims` | custom splash list | implemented (names, Nullable) | H. Hook 0x423CC7. |
| `SplashAnims.PickRandom` | random splash instead of first/last | implemented (parsed) | H. |
| `AttachedSystem` | particle system attached to the anim | implemented (name) | H. Hooks 0x4226F6, 0x423939, 0x424807, 0x62E08B; needs ParticleSystem attach seam. |
| `AltPalette.ApplyLighting` | +1 palette shade | implemented + helper | H `anim_alt_palette_scheme`; T. Hook 0x4232E2. |
| `AltPalette.UseInvokerFallback` | use the invoker house when owner is null | implemented (parsed) | H. Needs invoker plumbing + `AnimRemapUseInvokerFallback`/`AnimRemapDefaultColorScheme` rules globals. |
| `MakeInfantryOwner` | owner of the spawned infantry | inherited (Ares) when enabled; `implemented` (parsed) | Ares `src/ares_combat.cpp` / `ares_weapons.cpp` read the same key at the same animtype row. |
| `ExtraShadow` | draw the extras shadow | integrated | H; hook 0x423365 wired (both shadow draws gated, default on). |
| `DetachedReport` | sound when a detached anim starts | integrated | H; hook 0x424CF1 wired at `AnimClass::Start` (the type's voice index, played at the anim's coords). |
| `VisibleTo` | who may see the anim | implemented + parse | H `parse_affected_house`; T. Hook 0x423061. |
| `VisibleTo.ConsiderInvokerAsOwner` | invoker house counts as owner | implemented (parsed) | H. |
| `RestrictVisibilityIfCloaked` | hide from enemies while cloaked | implemented (parsed) | H. Needs cloak state + sensor check (Techno/Cell). |
| `DetachOnCloak` | keep the anim when the owner cloaks | implemented (parsed) | H. Hook 0x425174. |
| `Translucency` | keyframe translucency | implemented + keyframe evaluator | H `AnimatableInt`; T. Hook 0x423183. Engine has `Translucent` bool + `Translucency` int. |
| `Translucency.Cloaked` | separate keyframes while cloaked | implemented + keyframe evaluator | H; T. Needs cloak state. |
| `ConstrainFireAnimsToCellSpots` | snap fire anims to cell sub-spots | implemented (parsed) | H. Hook 0x425060. |
| `FireAnimDisallowedLandTypes` | skip fire anims on land types | implemented (parsed) | H. |
| `AttachFireAnimsToParent` | attach fire anims to the anim's owner | implemented (parsed) | H. |
| `SmallFireCount/Anims/Chances/Distances` | small fire anim list | implemented + helpers | H `anim_list_value_at`, `anim_pick_type`, `anim_chance_hit`; T. |
| `LargeFireCount/Anims/Chances/Distances` | large fire anim list | implemented + helpers | H; T (count default 1). |
| `Crater.DestroyTiberium` | crater may destroy tiberium | integrated | H; hook 0x4250E1 wired in `AnimClass::Middle` (integrated; the host test covers the bridge). The `[General]` `AnimCraterDestroyTiberium` default is read by the host. |
| `TheaterPalette` | use the theater anim palette | partly integrated | H; hook 0x47DA74 wired (the tile anim drawer). The CTOR/AI hooks (0x4226F6, 0x424807) still need the Anim side table. |
| `Tiled.Interval` | tiled draw height | integrated | H `yr_ext_anim_tiled_interval`; hook 0x423654 wired. |
| `Tiled.AlignToCenter` | center the tiled frame | integrated | H `yr_ext_anim_tiled_align_to_center`; hook 0x423660 wired. |
| `CreateUnit` + `CreateUnit.*` | anim spawns a unit at the end | implemented (model) | H `AnimCreateUnitData`; T. Hooks 0x4226F0, 0x424932, 0x737F6D, 0x738807. Needs TechnoType `CreateUnit` and UnitClass creation (Techno/Unit subsystem). |

Rules-global keys used by these features (the rest are missing from our rules parser):
`Anim.ShouldUseCellDrawer`, `AnimRemapDefaultColorScheme`,
`AnimRemapUseInvokerFallback`, `DestroyAnim.Random`,
`FiringAnim.Update`, `AnimDamage.DealtByInvoker`,
`AnimDamage.ApplyFirepowerMult`, `VeinholeWarhead`.
`AnimCraterDestroyTiberium` is read by the AnimType host bridge (`yr_ext_host.cpp`).

## AnimExt runtime/hook matrix

| Hook (address) | Capability | Status | Notes |
| --- | --- | --- | --- |
| `AnimClass_CTOR_SetContext` (0x421EA0) | creation context for logging/owner | not started | Needs a per-Anim side table. |
| `AnimClass_CTOR_NullType` (0x422126) | log a null Type | not started | Diagnostic only. |
| `AnimClass_CTOR_CreateUnit_MarkOccupationBits` (0x4226F0) | reserve cell for CreateUnit | not started | Depends on CreateUnit. |
| `AnimClass_CTOR` (0x4226F6) | allocate extension, TheaterPalette, AttachedSystem | not started | Needs the side table. |
| `AnimClass_CTOR_ClearD0` (0x421EF4, 0x42276D) + jump 0x42543A | reuse field D0 for the ext pointer | unsupported | x86 field-reuse hack; a native port uses a host side table instead. No behaviour lost. |
| `AnimClass_DTOR` (0x422967) | free extension, invoker/parent refcounts | not started | Needs the side table. |
| `AnimClass_SDDTOR` (0x426598) | second destructor path | unsupported | Phobos itself disables it (it crashes when the anim is `GameDelete`d). |
| `AnimClass_DrawIt_DrawOffset` (0x423122, 0x422CD8) | X/Y draw offset + bracket adjust | integrated (XDrawOffset only) | F rows 409-413. Bracket variants `implemented` in H, not wired. |
| `AnimClass_DrawIt_Visibility` (0x423061) | VisibleTo / cloak visibility | not started | Model in H. |
| `AnimClass_DrawIt_Translucency` (0x423183) | keyframe translucency | not started | Decision in H (`anim_translucency`), T. |
| `AnimClass_DrawIt_MakeInfantry` (0x4232BF) | cell lighting for MakeInfantry anims | not started | |
| `AnimClass_DrawIt_AltPalette` (0x4232E2) | owner colour scheme | not started | Helper in H, T. |
| `AnimClass_DrawIt_ExtraShadow` (0x423365) | skip the extras shadow | integrated | `YR_Ext_Anim_Extra_Shadow` gates both shadow draws. |
| `AnimClass_DrawIt_Tiled_Interval` (0x423654) | tiled height | integrated | `YR_Ext_Anim_Tiled_Interval`; the pure helper stays in H, T. |
| `AnimClass_DrawIt_Tiled_Center` (0x423660) | tiled alignment | integrated | `YR_Ext_Anim_Tiled_Center`; the pure helper stays in H, T. |
| `AnimClass_DrawIt_Tiled_Palette` (0x4236F0) | tiled palette | not started | Overlaps Ares `CustomPalette` at the draw path. |
| `AnimClass_DrawIt_ShadowLocation` (0x423855) | shadow on the ground for airborne deploy anims | not started | |
| `AnimClass_BounceAI_AttachedSystem` (0x423939) | deferred attached system for debris | not started | |
| `AnimClass_AI_Early` (0x423B95) | firing-anim update, HideIfNoOre threshold | partly | HideIfNoOre.Threshold is integrated (`YR_Ext_Anim_Hide_If_No_Ore`); the firing-anim update is not started. |
| `AnimClass_AI_HasExtras_Expired` (0x423CC7) | debris impact: expire/wake/splash anims | not started | Type fields in H. |
| `AnimClass_AI_TrailerAnim` (0x4242E1) | trailer anim keeps owner/invoker | not started | Engine already creates `Type->TrailerAnim` in `AI` (`anim.cpp:562`). |
| `AnimClass_AI_Damage` (patch 0x424538 + hook 0x42453E) | Weapon / Damage.Delay / invoker / firepower | not started | `anim_damage_step` in H, T. The patch replaces Ares's damage hook. |
| `AnimClass_AI_NullTypeCheck` (0x42465D) | fatal error on a null Type | not started | Diagnostic only. |
| `AnimClass_AI_Next` (0x424807) | AttachedSystem + TheaterPalette refresh, Ares alpha cleanup | not started | |
| `AnimClass_AI_CreateUnit_ActualEffects` (0x424932) | spawn the CreateUnit unit | not started | Model in H. Depends on Unit/Techno. |
| `AnimClass_AttachTo_AttachedAnimPosition` (0x424C3D) | Center/Ground placement | not started | Parse in H. |
| `AnimClass_InWhichLayer_AttachedObjectLayer` (0x424CB0) | `Layer.UseObjectLayer` | not started | Field in H. |
| `AnimClass_Start_DetachedReport` (0x424CF1) | `DetachedReport` sound | integrated | `YR_Ext_Anim_Detached_Report` at the head of `AnimClass::Start`; the type's voice index plays when >= 0. |
| `AnimClass_Expire_ScorchFlamer` (0x425060) + patches 0x4250C9/0x42511B/0x42513F | custom fire anims | not started | The engine already spawns fire anims for Flamer/Scorch in `AnimClass::Middle`; the patches disable Ares's implementation. Helper selection in H. |
| `AnimClass_Middle_CraterDestroyTiberium` (0x4250E1) | `Crater.DestroyTiberium` | integrated | The crater branch calls `YR_Ext_Anim_Crater_Destroy_Tiberium(Type)` before `Reduce_Tiberium(6)`; the type value, else `[General] AnimCraterDestroyTiberium`, else on. |
| `AnimClass_Detach_Cloak` (0x425174) | `DetachOnCloak` | not started | Field in H. |
| `AnimTypeClass_CTOR` (0x42784B) | ShouldUseCellDrawer + type ext allocation | not started | Needs the type cache. |
| `AnimTypeClass_LoadFromINI` (0x4287DC) | all AnimType keys | integrated (XDrawOffset only) | F row 408 is the shared seam; Ares reads its tail here (`yr/ext_overlap.json`). |
| `AnimTypeClass_SDDTOR` (0x428EA8) | free the type cache | not started | Ares removes its palette here. |
| `CellClass_RecalcAttributes_TileAnimDrawer` (0x47DA74) | TheaterPalette for tile anims | integrated | `YR_Ext_Anim_Theater_Palette` replaces the hard-coded true. |
| `GenerateColorSpread_ShadeCountSet` (0x68C4C4) | AltPalette draws over shroud | not started | Anchor not in the pinned decomp subset. |
| `ParticleSystemClass_DTOR_DetachAttachedSystem` (0x62E08B) | invalidate attached-system pointers | not started | Anchor `partsys.cpp:144`. |
| `TechnoClass_Fire_Anim` (0x6FF42B) | firing-anim direction/burst tracking | not started | Depends on WeaponType `Anim.Count` (Weapon subsystem). |
| `UnitClass_TakeDamage_Destroy` (0x737F6D) | DestroyAnim on a killed unit | not started | Depends on Unit ext `ReceiveDamage`. |
| `UnitClass_Destroy_DestroyAnim` (0x738807) | DestroyAnim on a destroyed unit | not started | `anim_destroy_index` in H, T. |
| `_GetCenterCoords` vtable (0x7E339C) | Ground/Center center coords | mapped only | Vtable patch; native equivalent is a source override. |

## Dependencies and shared seams

1. **Per-AnimClass side table** (host slot in `port/src/yr_ext_host.cpp`, C
   bridge in `port/include/ra2port/yr_ext_host.h`, Anim CTOR/DTOR fixups).
   This is the single largest blocker: 20+ hooks below need it. It is a
   shared seam owned by the lead (hard-limit files for this batch).
2. **Per-AnimType cache** - exists for `XDrawOffset` only; the model in H is
   ready to be merged into `yr/glue/yr_anim.hpp` and the host map.
3. **Invoker plumbing** - `AnimExt::Invoker/InvokerHouse` is set by the
   Weapon, Warhead, AttachEffect and shield subsystems; `Damage.DealtByInvoker`,
   `AltPalette.UseInvokerFallback` and `VisibleTo.ConsiderInvokerAsOwner` all
   read it.
4. **Rules globals** - the nine `[AudioVisual]`/`[CombatDamage]`/`[General]`
   keys above are not parsed anywhere in the port yet.
5. **House resolution** - `HouseExt::GetHouseKind` maps to our house registry;
   `house_kind_source` in H is the pure decision.
6. **ParticleSystem attach/detach** - `AttachedSystem` needs a host-owned
   system pointer and invalidation on both destructors.
7. **CreateUnit** - needs TechnoType `CreateUnit` and UnitClass creation
   (Techno/Unit subsystem), plus the anim invoker.
8. **Save/load** - every per-Anim field must be added to `yr_ext_save.hpp`
   when the side table lands.
9. **Ares overlap** - `animtype.cpp` read tail (0x4287DC, shared with
   `ares::anim_type_read_ini` and `ares::weapons_read_anim`),
   `animtype.cpp` destructor (Ares palette removal), `anim.cpp` draw/AI rows
   (Ares CustomPalette, MakeInfantry, damage, flamer/scorch, tiberium
   chain reaction), `techno.cpp` pips/AttachEffect. Check `yr/ext_overlap.json`
   before every fixup row.

## What the engine/Ares already provides (never duplicate)

- Engine: `YDrawOffset`, `Tiled`, `AltPalette`, `Translucent`/`Translucency`,
  `HideIfNoOre`, `Flamer`, `Scorch`, `Crater`, `MakeInfantry`, `TrailerAnim`,
  `ExpireAnim`, `Spawns`, `SpawnsParticle`, `Damage`, `Warhead`, `Report`,
  `Layer`, `Shadow`, `UseNormalLight`, `ShouldUseCellDrawer`.
- Ares (when `RA2_HAVE_ARES`): `CustomPalette` for anims,
  `MakeInfantryOwner`, AttachEffect animation management, projectile
  `AttachedSystem`, `Abductor.Anim`.

## Next steps (ordered)

1. Land the per-AnimClass host side table + CTOR/DTOR seam (lead-owned).
2. Merge `AnimTypeIni` into the existing AnimType cache and wire the remaining
   `AnimTypeClass::Read_INI` fields (one row owner, Ares tail preserved).
3. Wire the pure draw decisions first (`Translucency`, `AltPalette`,
   `Tiled.*`, `ExtraShadow`) - they need no invoker.
4. Add invoker plumbing, then the damage/weapon/visibility hooks.
5. Wire `AttachedSystem` with the particle-system invalidation.
6. Add the CreateUnit model last (depends on Techno/Unit).
7. Extend `yr_ext_save.hpp` and the P5 gameplay checklist.

## Tracker notes (files this batch may not edit)

`phobos/hook-status.json` has no entry for any `src/Ext/Anim*` site except the
mapped vtable 0x7E339C, and `phobos/feature-status.json` still lists
`src/Ext/Anim` under "remaining". A proposed feature entry for this batch:

```json
{
 "layer": "phobos",
 "name": "Anim/AnimType extension model (B6c)",
 "status": "implemented",
 "modules": ["src/Ext/Anim", "src/Ext/AnimType"],
 "inherited": "",
 "seam_owner": "YR_Ext_Anim_Type_Loaded (the AnimType read seam)",
 "evidence": ["yr/glue/yr_anim_ext.hpp", "yr/glue/yr_anim.hpp", "yr/ext_overlap.json"],
 "tests": ["tests/yr_anim_test.cpp"],
 "limitations": "Pure model only: the full AnimType INI vocabulary, translucency keyframes, anim damage, DestroyAnim index and draw helpers are parsed/computed and host-tested; no new engine hook is wired. XDrawOffset remains the only integrated AnimType key. No gameplay validation."
}
```
