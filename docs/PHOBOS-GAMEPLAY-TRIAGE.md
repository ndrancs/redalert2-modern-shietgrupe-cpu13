# Phobos gameplay-systems triage

Status: subagent 4 of the six-agent Phobos wave, 2026-12-16. Worktree
`gameplay-systems` at `48acdc1`. This is a TRIAGE of the Phobos hooks in the
subsystems this agent owns, with a portability class and concrete evidence for
each, plus one implemented model (section "Delivered implementation").

The hook inventory is `phobos/hooks.json` (2,099 sites at the pinned revision
`6878a4949cc54e19cf998b7b7656091779485d0f`); the per-hook addresses and Phobos
file:line below come from it. The "our reconstruction" column is the function the
address maps to in `vendor/ra2-decomp/data/manifest.csv` (the pinned YR tree of
this port), with the offset inside it. The classifications are from reading the
Phobos source and, for the classes that claim something about our tree, the
reconstructed source itself (`vendor/ra2-decomp/src`).

**A mapped hook is not an implemented hook.** Nothing in these 296 sites is
ported in this tree today; the tracker's two `implemented` hooks are in
Bullet/Techno, not here. This document does not change that.

## Classification key

| class | meaning |
|---|---|
| **a** | genuine new feature: Phobos adds behaviour, INI keys or a type the original lacks |
| **b** | bug fix: Phobos repairs a defect of the original code. Our tree is a reconstruction of that original, so the defective path is normally present unless a fixup already replaces it (none of these are covered by `yr/fixups.json`, which holds dialect fixes only) |
| **c** | not a portable gameplay feature: Windows/DLL/UI/tooling or debug-only code |
| **d** | redundant with, or dead over, the native path: an Ares-only patch with no Ares in the port, a hook commented out in the pinned source, or a no-op safeguard |

## Summary

| subsystem | Phobos module(s) | hooks | a | b | c | d |
|---|---|---:|---:|---:|---:|---:|
| Anim | `src/Ext/Anim` | 45 | 35 | 3 | 3 | 4 |
| RadSite | `src/Ext/RadSite` | 19 | 12 | 2 | 0 | 5 |
| EBolt | `src/Ext/EBolt` | 21 | 18 | 0 | 0 | 3 |
| LaserDraw | `src/Misc/Hooks.LaserDraw.cpp` | 15 | 12 | 3 | 0 | 0 |
| SWType | `src/Ext/SWType` | 18 | 17 | 1 | 0 | 0 |
| Sidebar | `src/Ext/Sidebar` | 18 | 18 | 0 | 0 | 0 |
| House | `src/Ext/House` | 68 | 48 | 20 | 0 | 0 |
| Foot (DisallowMoving) | `src/Ext/Foot` | 26 | 26 | 0 | 0 | 0 |
| Jumpjet locomotion | `src/Ext/Unit/Hooks.Jumpjet.cpp` | 21 | 9 | 12 | 0 | 0 |
| Teleport locomotion | `src/Ext/TechnoType/Hooks.Teleport.cpp` | 7 | 7 | 0 | 0 | 0 |
| AI/Team | `src/Ext/Team`, `src/Ext/TeamType` | 13 | 12 | 1 | 0 | 0 |
| Triggers | `src/Ext/Trigger`, `src/Ext/TEvent`, `src/Ext/Script` | 25 | 13 | 12 | 0 | 0 |
| **total** | | **296** | **227** | **54** | **3** | **12** |

## What the triage found

1. **The "new feature" majority is mostly type data, not new engine logic.**
   Of the 227 (a) hooks, a large share only read a WeaponType, AnimType,
   TechnoType or SuperWeaponType INI key at an existing engine site (Anim
   drawing, EBolt visuals, Teleport warp anims, SWType keys, House options).
   The reusable port layer is therefore the type extension plus one side table
   per class - exactly the shape `yr/glue/yr_ext.hpp` and `yr_ext_map.hpp`
   already have - and then the sites.

2. **Two Phobos modules contain hooks that are not live code.**
   `src/Ext/RadSite/Hooks.cpp:362-424` is one big comment block around the four
   `RadSiteClass_Activate_*` hooks, so they are dead in the pinned revision (d).
   The three `EBolt` LJMPs (`Hooks.cpp:67,77,87`) exist only to switch off
   Ares's bolt-colour hooks; with no Ares in the port they have no job (d), and
   the Anim patch at `Hooks.cpp:37` plus the three at `:697-699` only disable
   Ares's versions of features Phobos reimplements. The debug hooks
   (`AnimClass_CTOR_SetContext`, `AnimClass_CTOR_NullType`,
   `AnimClass_AI_NullTypeCheck`) are sync-log/crash diagnostics, not gameplay (c).

3. **The locomotion modules are dominated by fixes, not features.**
   Jumpjet is 12 (b) of 21; the fixes cover facing/turret desync, crash speed,
   EMP wobble, tilt crash, piggyback restore and Can_Fire while crashing. In the
   reconstructed `jumpjet.cpp` the vanilla locomotor has its own `LocomotionFacing`
   and copies `JumpjetTurnRate/Crash/Wobbles/...` in `Link_To_Object`
   (`vendor/ra2-decomp/src/jumpjet.cpp:85-98`), which is exactly where the bugs
   live. Teleport is the opposite: all 7 are (a), per-type warp anims, warp
   weapons and chrono delays layered over the hardcoded `Rule->WarpIn/WarpOut/
   Chrono*` in `TeleportLocomotionClass::Process` (teleport.cpp:380-546).

4. **Foot is one feature spread over 26 sites.** Every hook in `src/Ext/Foot`
   is the same `DisallowMoving`/`IsTempImmobilized` check at a different
   movement, path, scatter, fire-error or target-acquisition entry point. It is
   cheap to port as a flag plus a shared predicate, expensive to forget one
   site (a forgotten site is a unit that moves anyway).

5. **House is the largest single module (68) and it is ~20 unrelated features.**
   The biggest coherent groups are limbo tracking (owner-change and auto-death
   bookkeeping), reinforcement plane edge-cell placement, AI power/team-delay/
   superweapon behaviour, player auto-repair, beacon ordering and the naval
   production fix. The naval queue bug alone spans 9 hooks in
   `house.cpp`, `building.cpp`, `factory.cpp`, `reinf.cpp` and `tevent.cpp`,
   which is why it is listed as one fix rather than nine.

6. **The bug-fix lane is worth doing whether or not Phobos is ported.**
   54 hooks are fixes to original behaviour our reconstruction reproduces. Some
   of them duplicate what Ares also fixes (`PHOBOS-HOOK-STATUS.md`'s Ares
   section has 1,190 fixup rows), so the port should decide once which fixes it
   owns natively rather than porting the same fix twice through two seams.

## Subsystem notes

- **Anim** - the original `AnimClass` already has the paths Phobos edits:
  `HideIfNoOre` (`anim.cpp:488`), `MakeInfantry` (`:497`, `:680`), bounce
  extras (`:505`), trailer (`:562`), damage (`:609`), tiled drawing (`:1573`),
  `AltPalette` (`:1527`) and translucency (`:1445-1493`). Phobos layers
  AnimType keys on them and adds Anim-to-Unit and attached particle systems.
  The 3 (b) rows are the owner colour scheme for AltPalette, the deploy-anim
  shadow, and a shroud-drawing workaround in the palette builder.
- **RadSite** - the original keeps one `RadSiteClass` per cell
  (`bullet.cpp:1226-1240`, `cell.cpp:4449-4458`) and one double `RadLevel`
  (`cell.cpp:4467-4487`), computes light/tint in `Activate`
  (`ramfile.cpp:196-244`) and already damages foot units with
  `Rule->RadSiteWarhead` (`foot.cpp:2503-2513`). Phobos replaces all of that
  with per-site lists and per-RadType caps/factors/warheads, and adds building
  damage. The `RadSiteClass` symbols live in `src/ramfile.cpp` in this tree, so
  the manifest maps them there.
- **EBolt** - the original `Draw_Bolt` uses the fixed `AlternateColor ? 5 : 10`
  colours and a fixed arc loop (`ebolt.cpp:108-217`). All Phobos keys are
  WeaponType data (`Bolt.Color1-3`, `Bolt.Disable1-3`, `Bolt.ParticleSystem`,
  `Bolt.Arcs`, `Bolt.Duration`, `Bolt.FollowFLH`, `EBoltZAdjust`), plus bolt
  ownership tracking so the bolt keeps following its firer.
- **LaserDraw** - the original `LaserDrawClass` is static after construction
  (`laser.cpp:65-95`). Phobos adds per-frame position tracking (`LaserPositionUpdate`,
  `LaserPositionUpdate.StopOnFirerConvert`), `LaserZAdjust`, and fixes the beam
  thickness/falloff drawing and a depth-line double increment.
- **SWType** - the original `SuperClass` has `Launch`, `AI`, `Grant`,
  `SetCharge`, `Anim_Stage` (`super.cpp:209-594`). Phobos adds a NewSWType
  dispatch layer, `ShowTimer.Priority`, `UseWeeds`, designator/inhibitor range
  display, per-super sidebar tab indices and a psychic-dominator ownership fix.
- **Sidebar** - all 18 are new: a superweapon sidebar column and message column,
  producing-progress bars, extra SHP files, and a saved SidebarExt.
- **House** - see finding 5. The extension also carries limbo tracking and
  unit power, which the original has no representation for.
- **Foot** - `DisallowMoving` is a per-object flag (permanent) plus
  `IsTempImmobilized` (temporary, with a suspended destination/target).
- **Jumpjet/Teleport** - see finding 3.
- **AI/Team, triggers and scripts** - `TeamMember.ConsideredAs` (4 hooks),
  `SetRecruitableOnLiberate`, `ParaDropAircraft`, the Player @ X trigger owner,
  local/global variable comparison events, `ForceJump`, extended script
  arguments, and a set of engine fixes (transport loading, attack focus,
  chrono AI missions, `NewINIFormat`, spy events).

## Per-hook table

Class column: a/b/c/d as above. "our reconstruction" is the mapped function and
offset from `vendor/ra2-decomp/data/manifest.csv` (a mapped address only says
where the site is, not that anything is ported).

### Anim

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x00421EA0 | src/Ext/Anim/Body.cpp:539 | AnimClass_CTOR_SetContext | A0 lifecycle/context | c | stores ctor args for the sync logger | src/anim.cpp ??0AnimClass@@QAE@PBVAnimTypeClass@@ABVCoord@@HHW4ShapeFlags_Type@@H_N@Z +0x0 |
| 0x00421EF4 | src/Ext/Anim/Body.cpp:594 | AnimClass_CTOR_ClearD0 | A1 extension state | a | clears unused field D0 so it can hold the extension pointer | src/anim.cpp ??0AnimClass@@QAE@PBVAnimTypeClass@@ABVCoord@@HHW4ShapeFlags_Type@@H_N@Z +0x54 |
| 0x00422126 | src/Ext/Anim/Body.cpp:550 | AnimClass_CTOR_NullType | A0 lifecycle/context | c | debug log when an anim is made with a null type | src/anim.cpp ??0AnimClass@@QAE@PBVAnimTypeClass@@ABVCoord@@HHW4ShapeFlags_Type@@H_N@Z +0x286 |
| 0x004226F0 | src/Ext/Anim/Hooks.AnimCreateUnit.cpp:36 | AnimClass_CTOR_CreateUnit_MarkOccupationBits | A2 Anim-to-Unit | a | CreateUnit.Type creates a unit at the anim, with owner/facing/turret data | src/anim.cpp ??0AnimClass@@QAE@PBVAnimTypeClass@@ABVCoord@@HHW4ShapeFlags_Type@@H_N@Z +0x850 |
| 0x004226F6 | src/Ext/Anim/Body.cpp:556 | AnimClass_CTOR | A1 extension state | a | allocates/removes the AnimExt side table | src/anim.cpp ??0AnimClass@@QAE@PBVAnimTypeClass@@ABVCoord@@HHW4ShapeFlags_Type@@H_N@Z +0x856 |
| 0x0042276D | src/Ext/Anim/Body.cpp:595 | AnimClass_CTOR_ClearD0 | A1 extension state | a | clears unused field D0 so it can hold the extension pointer | src/anim.cpp ??0AnimClass@@QAE@XZ +0x4d |
| 0x00422967 | src/Ext/Anim/Body.cpp:570 | AnimClass_DTOR | A1 extension state | a | allocates/removes the AnimExt side table | src/anim.cpp ??1AnimClass@@UAE@XZ +0x87 |
| 0x00422CD8 | src/Ext/Anim/Hooks.cpp:282 | AnimClass_DrawIt_DrawOffset | A4 draw extensions | a | X/YDrawOffset and selection-bracket adjustments | src/anim.cpp AnimClass::Draw_It +0x38 |
| 0x00423061 | src/Ext/Anim/Hooks.cpp:524 | AnimClass_DrawIt_Visibility | A4 draw extensions | a | VisibleTo / RestrictVisibilityIfCloaked | src/anim.cpp AnimClass::Draw_It +0x3c1 |
| 0x00423122 | src/Ext/Anim/Hooks.cpp:283 | AnimClass_DrawIt_DrawOffset | A4 draw extensions | a | X/YDrawOffset and selection-bracket adjustments | src/anim.cpp AnimClass::Draw_It +0x482 |
| 0x00423183 | src/Ext/Anim/Hooks.cpp:573 | AnimClass_DrawIt_Translucency | A4 draw extensions | a | keyframeable Translucency and a cloaked variant | src/anim.cpp AnimClass::Draw_It +0x4e3 |
| 0x004232BF | src/Ext/Anim/Hooks.cpp:508 | AnimClass_DrawIt_MakeInfantry | A4 draw extensions | a | cell lighting for UseNormalLight=no MakeInfantry anims | src/anim.cpp AnimClass::Draw_It +0x61f |
| 0x004232E2 | src/Ext/Anim/Hooks.cpp:636 | AnimClass_DrawIt_AltPalette | A4 draw extensions | b | AltPalette anims use the owners colour scheme | src/anim.cpp AnimClass::Draw_It +0x642 |
| 0x00423365 | src/Ext/Anim/Hooks.cpp:463 | AnimClass_DrawIt_ExtraShadow | A4 draw extensions | a | ExtraShadow=no skips the extra shadow | src/anim.cpp AnimClass::Draw_It +0x6c5 |
| 0x00423654 | src/Ext/Anim/Hooks.cpp:431 | AnimClass_DrawIt_Tiled_Interval | A4 draw extensions | a | Tiled.Interval / AlignToCenter / Palette | src/anim.cpp AnimClass::Draw_It +0x9b4 |
| 0x00423660 | src/Ext/Anim/Hooks.cpp:448 | AnimClass_DrawIt_Tiled_Center | A4 draw extensions | a | Tiled.Interval / AlignToCenter / Palette | src/anim.cpp AnimClass::Draw_It +0x9c0 |
| 0x004236F0 | src/Ext/Anim/Hooks.cpp:420 | AnimClass_DrawIt_Tiled_Palette | A4 draw extensions | a | Tiled.Interval / AlignToCenter / Palette | src/anim.cpp AnimClass::Draw_It +0xa50 |
| 0x00423855 | src/Ext/Anim/Hooks.cpp:482 | AnimClass_DrawIt_ShadowLocation | A4 draw extensions | b | a deploy anim played in the air casts its shadow on the ground | src/anim.cpp AnimClass::Draw_It +0xbb5 |
| 0x00423939 | src/Ext/Anim/Hooks.cpp:201 | AnimClass_BounceAI_AttachedSystem | A3 attached particle system | a | per-type AttachedSystem, deferred for debris anims, pointer invalidation | src/anim.cpp AnimClass::Bounce_AI +0x9 |
| 0x00423B95 | src/Ext/Anim/Hooks.cpp:14 | AnimClass_AI_Early | A8 AI extensions | a | HideIfNoOre.Threshold and firing-anim update | src/anim.cpp AnimClass::AI +0xd5 |
| 0x00423CC7 | src/Ext/Anim/Hooks.cpp:220 | AnimClass_AI_HasExtras_Expired | A8 AI extensions | a | custom debris impact (splash/wake anims, warhead detonate) | src/anim.cpp AnimClass::AI +0x207 |
| 0x004242E1 | src/Ext/Anim/Hooks.cpp:184 | AnimClass_AI_TrailerAnim | A3 attached particle system | a | trailer anim inherits owner and invoker | src/anim.cpp AnimClass::AI +0x821 |
| 0x00424538 | src/Ext/Anim/Hooks.cpp:37 | (patch) | A0 Ares-only patches | d | nukes the Ares animation damage hook; no Ares hook exists in the port | src/anim.cpp AnimClass::AI +0xa78 |
| 0x0042453E | src/Ext/Anim/Hooks.cpp:40 | AnimClass_AI_Damage | A8 AI extensions | a | Damage.Delay, ApplyOncePerLoop, firepower mult, invoker, weapon detonation | src/anim.cpp AnimClass::AI +0xa7e |
| 0x0042465D | src/Ext/Anim/Hooks.cpp:159 | AnimClass_AI_NullTypeCheck | A0 lifecycle/context | c | fatal-error diagnostic for a null anim type | src/anim.cpp AnimClass::AI +0xb9d |
| 0x00424807 | src/Ext/Anim/Hooks.cpp:246 | AnimClass_AI_Next | A3 attached particle system | a | per-type AttachedSystem, deferred for debris anims, pointer invalidation | src/anim.cpp AnimClass::AI +0xd47 |
| 0x00424932 | src/Ext/Anim/Hooks.AnimCreateUnit.cpp:48 | AnimClass_AI_CreateUnit_ActualEffects | A2 Anim-to-Unit | a | CreateUnit.Type creates a unit at the anim, with owner/facing/turret data | src/anim.cpp AnimClass::AI +0xe72 |
| 0x00424C3D | src/Ext/Anim/Hooks.cpp:377 | AnimClass_AttachTo_AttachedAnimPosition | A5 attached-anim position | a | Layer.UseObjectLayer and AttachedAnimPosition | src/anim.cpp AnimClass::Attach_To +0xed |
| 0x00424CB0 | src/Ext/Anim/Hooks.cpp:352 | AnimClass_InWhichLayer_AttachedObjectLayer | A5 attached-anim position | a | Layer.UseObjectLayer and AttachedAnimPosition | src/anim.cpp AnimClass::In_Which_Layer +0x0 |
| 0x00424CF1 | src/Ext/Anim/Hooks.cpp:269 | AnimClass_Start_DetachedReport | A6 misc type keys | a | DetachedReport sound | src/anim.cpp AnimClass::Start +0x11 |
| 0x00425060 | src/Ext/Anim/Hooks.cpp:701 | AnimClass_Expire_ScorchFlamer | A7 scorch/flamer fire anims | a | custom small/large fire anims on scorch/flamer expiry (the patches disable Ares versions) | src/anim.cpp AnimClass::Middle +0x160 |
| 0x004250C9 | src/Ext/Anim/Hooks.cpp:698 | (patch) | A0 Ares-only patches | d | disables the Ares scorch/flamer patch; the bytes are an Ares call, not vanilla code | src/anim.cpp AnimClass::Middle +0x1c9 |
| 0x004250E1 | src/Ext/Anim/Hooks.cpp:715 | AnimClass_Middle_CraterDestroyTiberium | A6 misc type keys | a | Crater.DestroyTiberium toggle | src/anim.cpp AnimClass::Middle +0x1e1 |
| 0x0042511B | src/Ext/Anim/Hooks.cpp:697 | (patch) | A0 Ares-only patches | d | same | src/anim.cpp AnimClass::Middle +0x21b |
| 0x0042513F | src/Ext/Anim/Hooks.cpp:699 | (patch) | A0 Ares-only patches | d | same | src/anim.cpp AnimClass::Middle +0x23f |
| 0x00425174 | src/Ext/Anim/Hooks.cpp:671 | AnimClass_Detach_Cloak | A6 misc type keys | a | DetachOnCloak=no keeps an anim attached | src/anim.cpp AnimClass::Detach +0x24 |
| 0x0042543A | src/Ext/Anim/Body.cpp:592 | (jump) | A1 extension state | a | removes the remaining uses of field D0 | src/anim.cpp AnimClass::Compute_CRC +0x2a |
| 0x00426598 | src/Ext/Anim/Body.cpp:580 | AnimClass_SDDTOR | A1 extension state | a | allocates/removes the AnimExt side table | src/anim.cpp ??_GAnimClass@@UAEPAXI@Z +0x8 |
| 0x0047DA74 | src/Ext/Anim/Hooks.cpp:748 | CellClass_RecalcAttributes_TileAnimDrawer | A6 misc type keys | a | TheaterPalette for tile anims | src/cell.cpp CellClass::Recalc_Attributes +0x7c4 |
| 0x0062E08B | src/Ext/Anim/Hooks.cpp:210 | ParticleSystemClass_DTOR_DetachAttachedSystem | A3 attached particle system | a | per-type AttachedSystem, deferred for debris anims, pointer invalidation | src/partsys.cpp ??1ParticleSystemClass@@UAE@XZ +0x1b |
| 0x0068C4C4 | src/Ext/Anim/Hooks.cpp:659 | GenerateColorSpread_ShadeCountSet | A9 render workaround | b | forces a fully shaded palette so anims do not draw over shroud | src/scheme.cpp ?Build_Light_Converter@@YIPAVConvertClass@@AAVHSVClass@@ABVPaletteClass@@1PAV3@ABVSurface@@HHHHPA_N@Z +0x114 |
| 0x006FF42B | src/Ext/Anim/Hooks.cpp:724 | TechnoClass_Fire_Anim | A8 AI extensions | a | FiringAnim update: anim follows the firer FLH/facing per burst | src/techno.cpp TechnoClass::Fire_At +0x16db |
| 0x00737F6D | src/Ext/Anim/Hooks.AnimCreateUnit.cpp:8 | UnitClass_TakeDamage_Destroy | A2 Anim-to-Unit | a | CreateUnit.Type creates a unit at the anim, with owner/facing/turret data | src/unit.cpp UnitClass::Take_Damage +0x2dd |
| 0x00738807 | src/Ext/Anim/Hooks.AnimCreateUnit.cpp:22 | UnitClass_Destroy_DestroyAnim | A2 Anim-to-Unit | a | CreateUnit.Type creates a unit at the anim, with owner/facing/turret data | src/unit.cpp UnitClass::Explode +0x187 |
| 0x007E339C | src/Ext/Anim/Hooks.cpp:416 | (function_jump) | A5 attached-anim position | a | replaces _GetCenterCoords for AttachedAnimPosition=Ground | (no manifest row) |


### RadSite

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x0043FB23 | src/Ext/RadSite/Hooks.cpp:123 | BuildingClass_AI_Radiation | R7 buildings radiate | a | buildings under radiation take per-type warhead damage | src/building.cpp BuildingClass::AI +0x3 |
| 0x00469150 | src/Ext/RadSite/Hooks.cpp:35 | BulletClass_Detonate_ApplyRadiation | R4 rad type on detonation | a | weapon RadType/CellSpread applied at detonation | src/bullet.cpp BulletClass::Detonate +0xa0 |
| 0x0046ADE0 | src/Ext/RadSite/Hooks.cpp:56 | BulletClass_ApplyRadiation_Unused | R5 dead/safeguard paths | d | safeguard hook on a function Phobos no longer calls | src/bullet.cpp BulletClass::ApplyRadiationToCell +0x0 |
| 0x004DA554 | src/Ext/RadSite/Hooks.cpp:250 | (jump) | R8 foot damage by rad type | a | skips the vanilla Frame % RadApplicationDelay gate | src/foot.cpp FootClass::AI +0x24 |
| 0x004DA59F | src/Ext/RadSite/Hooks.cpp:253 | FootClass_AI_Radiation | R8 foot damage by rad type | a | per-type warheads and level caps replace the single Rules warhead | src/foot.cpp FootClass::AI +0x6f |
| 0x005213B4 | src/Ext/RadSite/Hooks.cpp:63 | InfantryClass_AIDeployment_CheckRad | R6 desolator fixes | b | deployed desolator checks the matching rad site/type before firing | src/infantry.cpp InfantryClass::Update_Deployed_Attack +0x94 |
| 0x00521478 | src/Ext/RadSite/Hooks.cpp:97 | InfantryClass_AIDeployment_FireNotOKCloakFix | R6 desolator fixes | b | deployed desolator can fire while cloaked | src/infantry.cpp InfantryClass::Update_Deployed_Attack +0x158 |
| 0x0065B28D | src/Ext/RadSite/Body.cpp:198 | RadSiteClass_CTOR | R1 extension state | a | RadSiteExt side table and per-cell site list upkeep | src/ramfile.cpp ??0RadSiteClass@@QAE@XZ +0xad |
| 0x0065B2F4 | src/Ext/RadSite/Body.cpp:208 | RadSiteClass_DTOR | R1 extension state | a | RadSiteExt side table and per-cell site list upkeep | src/ramfile.cpp ??1RadSiteClass@@UAE@XZ +0x4 |
| 0x0065B63E | src/Ext/RadSite/Hooks.cpp:405 | RadSiteClass_Activate_LightFactor | R2 per-type light/tint | d | commented out in the pinned source (Hooks.cpp:362-424), so not a live hook | src/ramfile.cpp RadSiteClass::Activate +0xbe |
| 0x0065B6A0 | src/Ext/RadSite/Hooks.cpp:414 | RadSiteClass_Activate_TintFactor | R2 per-type light/tint | d | commented out in the pinned source (Hooks.cpp:362-424), so not a live hook | src/ramfile.cpp RadSiteClass::Activate +0x120 |
| 0x0065B6CA | src/Ext/RadSite/Hooks.cpp:415 | RadSiteClass_Activate_TintFactor | R2 per-type light/tint | d | commented out in the pinned source (Hooks.cpp:362-424), so not a live hook | src/ramfile.cpp RadSiteClass::Activate +0x14a |
| 0x0065B6F2 | src/Ext/RadSite/Hooks.cpp:416 | RadSiteClass_Activate_TintFactor | R2 per-type light/tint | d | commented out in the pinned source (Hooks.cpp:362-424), so not a live hook | src/ramfile.cpp RadSiteClass::Activate +0x172 |
| 0x0065B843 | src/Ext/RadSite/Hooks.cpp:426 | RadSiteClass_AI_LevelDelay | R2 per-type light/tint | a | per-RadType LevelDelay/LightDelay and a deferred light update | src/ramfile.cpp RadSiteClass::AI +0x43 |
| 0x0065B8B9 | src/Ext/RadSite/Hooks.cpp:443 | RadSiteClass_AI_LightDelay | R2 per-type light/tint | a | per-RadType LevelDelay/LightDelay and a deferred light update | src/ramfile.cpp RadSiteClass::AI +0xb9 |
| 0x0065BAC1 | src/Ext/RadSite/Hooks.cpp:466 | RadSiteClass_UpdateLevel | R3 per-site cell levels | a | per-site cell level list with per-type LevelMax (radiate/deactivate/decrease) | src/ramfile.cpp RadSiteClass::Radiate +0x101 |
| 0x0065BB67 | src/Ext/RadSite/Hooks.cpp:453 | RadSite_Deactivate | R3 per-site cell levels | a | per-RadType LevelDelay in the deactivate step count | src/ramfile.cpp RadSiteClass::Deactivate +0x17 |
| 0x0065BC6E | src/Ext/RadSite/Hooks.cpp:465 | RadSiteClass_UpdateLevel | R3 per-site cell levels | a | per-site cell level list with per-type LevelMax (radiate/deactivate/decrease) | src/ramfile.cpp RadSiteClass::Deactivate +0x11e |
| 0x0065BE01 | src/Ext/RadSite/Hooks.cpp:464 | RadSiteClass_UpdateLevel | R3 per-site cell levels | a | per-site cell level list with per-type LevelMax (radiate/deactivate/decrease) | src/ramfile.cpp RadSiteClass::DecreaseRadiation +0x101 |


### EBolt

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x004C1E42 | src/Ext/EBolt/Body.cpp:79 | EBolt_CTOR | E1 extension state | a | EBoltExt side table | src/ebolt.cpp ??0EBolt@@QAE@XZ +0x32 |
| 0x004C1F33 | src/Ext/EBolt/Hooks.cpp:52 | EBolt_Draw_Colors | E2 weapon-driven visuals | a | Bolt.Color/Bolt.Disable/Bolt.Arcs replace the fixed palette colours and arc count | src/ebolt.cpp EBolt::Draw_Bolt +0x13 |
| 0x004C20BC | src/Ext/EBolt/Hooks.cpp:57 | EBolt_DrawArcs | E2 weapon-driven visuals | a | Bolt.Color/Bolt.Disable/Bolt.Arcs replace the fixed palette colours and arc count | src/ebolt.cpp EBolt::Draw_Bolt +0x19c |
| 0x004C24BE | src/Ext/EBolt/Hooks.cpp:67 | (jump) | E3 Ares-path disables | d | low-level jump that disables an Ares bolt hook; meaningless with no Ares hook in the port | src/ebolt.cpp EBolt::Draw_Bolt +0x59e |
| 0x004C24C3 | src/Ext/EBolt/Hooks.cpp:68 | EBolt_DrawFirst_Color | E2 weapon-driven visuals | a | Bolt.Color/Bolt.Disable/Bolt.Arcs replace the fixed palette colours and arc count | src/ebolt.cpp EBolt::Draw_Bolt +0x5a3 |
| 0x004C25CB | src/Ext/EBolt/Hooks.cpp:77 | (jump) | E3 Ares-path disables | d | same | src/ebolt.cpp EBolt::Draw_Bolt +0x6ab |
| 0x004C25D0 | src/Ext/EBolt/Hooks.cpp:78 | EBolt_DrawSecond_Color | E2 weapon-driven visuals | a | Bolt.Color/Bolt.Disable/Bolt.Arcs replace the fixed palette colours and arc count | src/ebolt.cpp EBolt::Draw_Bolt +0x6b0 |
| 0x004C26CF | src/Ext/EBolt/Hooks.cpp:87 | (jump) | E3 Ares-path disables | d | same | src/ebolt.cpp EBolt::Draw_Bolt +0x7af |
| 0x004C26D5 | src/Ext/EBolt/Hooks.cpp:88 | EBolt_DrawThird_Color | E2 weapon-driven visuals | a | Bolt.Color/Bolt.Disable/Bolt.Arcs replace the fixed palette colours and arc count | src/ebolt.cpp EBolt::Draw_Bolt +0x7b5 |
| 0x004C285D | src/Ext/EBolt/Hooks.cpp:148 | EBolt_DrawAll_BurstIndex | E4 bolt tracking | a | bolt remembers owner/weapon/burst index and follows the FLH, removed on expiry | src/ebolt.cpp EBolt::FUN_004C2830 +0x2d |
| 0x004C2951 | src/Ext/EBolt/Body.cpp:88 | EBolt_DTOR | E1 extension state | a | EBoltExt side table | src/ebolt.cpp EBolt::FUN_004C2830 +0x121 |
| 0x004C299F | src/Ext/EBolt/Hooks.cpp:165 | EBolt_DrawAll_EndOfLife | E4 bolt tracking | a | bolt remembers owner/weapon/burst index and follows the FLH, removed on expiry | src/ebolt.cpp EBolt::FUN_004C2830 +0x16f |
| 0x004C2A02 | src/Ext/EBolt/Hooks.cpp:177 | EBolt_DestroyVector | E4 bolt tracking | a | bolt remembers owner/weapon/burst index and follows the FLH, removed on expiry | src/ebolt.cpp ?FUN_004C29E0@@YIXXZ +0x22 |
| 0x004C2AFF | src/Ext/EBolt/Hooks.cpp:14 | (jump) | E2 weapon-driven visuals | a | skips the vanilla spark creation so the weapon particle system replaces it | src/ebolt.cpp EBolt::Fire +0x9f |
| 0x004C2B0F | src/Ext/EBolt/Hooks.cpp:15 | (jump) | E2 weapon-driven visuals | a | same | src/ebolt.cpp EBolt::Fire +0xaf |
| 0x004C2BD0 | src/Ext/EBolt/Hooks.cpp:132 | (function_jump) | E4 bolt tracking | a | EBolt::SetOwner records the bolt on its firer | src/ebolt.cpp EBolt::SetOwner +0x0 |
| 0x006FD494 | src/Ext/EBolt/Hooks.cpp:17 | TechnoClass_FireEBolt_SetExtMap_AfterAres | E4 bolt tracking | a | bolt remembers owner/weapon/burst index and follows the FLH, removed on expiry | src/techno.cpp TechnoClass::CreateEBolt +0x34 |
| 0x006FD4E4 | src/Ext/EBolt/Hooks.cpp:189 | TechnoClass_FireEBolt_Building_ClampPositive | E2 weapon-driven visuals | a | EBoltZAdjust and a building clamp | src/techno.cpp TechnoClass::CreateEBolt +0x84 |
| 0x006FD4ED | src/Ext/EBolt/Hooks.cpp:208 | TechnoClass_FireEBolt_ZAdjust | E2 weapon-driven visuals | a | EBoltZAdjust and a building clamp | src/techno.cpp TechnoClass::CreateEBolt +0x8d |
| 0x006FD55F | src/Ext/EBolt/Hooks.cpp:27 | TechnoClass_FireEBolt_ParticleSystem | E2 weapon-driven visuals | a | Bolt.ParticleSystem (default DefaultSparkSystem) at the bolt point | src/techno.cpp TechnoClass::CreateEBolt +0xff |
| 0x006FD5D6 | src/Ext/EBolt/Hooks.cpp:134 | TechnoClass_InitEBolt | E4 bolt tracking | a | bolt remembers owner/weapon/burst index and follows the FLH, removed on expiry | src/techno.cpp TechnoClass::FireEBolt +0x66 |


### LaserDraw

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x0046A8AC | src/Misc/Hooks.LaserDraw.cpp:332 | (function_jump) | L4 laser position tracking | a | shrapnel-created lasers register tracking data | src/bullet.cpp BulletClass::Shrapnel +0x59c |
| 0x0046AD81 | src/Misc/Hooks.LaserDraw.cpp:333 | (function_jump) | L4 laser position tracking | a | shrapnel-created lasers register tracking data | src/bullet.cpp BulletClass::Shrapnel +0xa71 |
| 0x004A7696 | src/Misc/Hooks.LaserDraw.cpp:336 | DiskLaser_Update_ActivateMainBeam_Tracking | L4 laser position tracking | a | a live laser follows its firer FLH and target as they move | src/disklaser.cpp DiskLaserClass::AI +0x356 |
| 0x004BD096 | src/Misc/Hooks.LaserDraw.cpp:51 | (patch) | L2 depth-line patch | b | removes duplicate X increments in DrawSubtractiveLine_AZ for large ZAdjust | src/dsurface.cpp DSurface::Draw_Depth_Antialiased_Line +0x946 |
| 0x0054FE60 | src/Misc/Hooks.LaserDraw.cpp:197 | LaserDrawClass_CTOR_Update | L4 laser position tracking | a | a live laser follows its firer FLH and target as they move | src/laser.cpp ??0LaserDrawClass@@QAE@VCoord@@0H_NVRGBClass@@22H11MM@Z +0x0 |
| 0x0054FFB0 | src/Misc/Hooks.LaserDraw.cpp:210 | LaserDrawClass_DTOR_Tracking | L4 laser position tracking | a | a live laser follows its firer FLH and target as they move | src/laser.cpp ??1LaserDrawClass@@QAE@XZ +0x0 |
| 0x00550016 | src/Misc/Hooks.LaserDraw.cpp:209 | LaserDrawClass_DTOR_Tracking | L4 laser position tracking | a | a live laser follows its firer FLH and target as they move | src/laser.cpp LaserDrawClass::All_Clear +0x16 |
| 0x005500EF | src/Misc/Hooks.LaserDraw.cpp:208 | LaserDrawClass_DTOR_Tracking | L4 laser position tracking | a | a live laser follows its firer FLH and target as they move | src/laser.cpp LaserDrawClass::AI +0x6f |
| 0x00550173 | src/Misc/Hooks.LaserDraw.cpp:365 | LaserDrawClass_Update_Tracking | L4 laser position tracking | a | a live laser follows its firer FLH and target as they move | src/laser.cpp LaserDrawClass::Update_All +0x23 |
| 0x005501D7 | src/Misc/Hooks.LaserDraw.cpp:207 | LaserDrawClass_DTOR_Tracking | L4 laser position tracking | a | a live laser follows its firer FLH and target as they move | src/laser.cpp LaserDrawClass::Update_All +0x87 |
| 0x00550D1F | src/Misc/Hooks.LaserDraw.cpp:12 | LaserDrawClass_DrawInHouseColor_Context_Set | L1 beam rendering | b | proper thickness/falloff of a laser beam | src/laser.cpp LaserDrawClass::FUN_005509F0 +0x32f |
| 0x00550F47 | src/Misc/Hooks.LaserDraw.cpp:19 | LaserDrawClass_DrawInHouseColor_BetterDrawing | L1 beam rendering | b | proper thickness/falloff of a laser beam | src/laser.cpp LaserDrawClass::FUN_005509F0 +0x557 |
| 0x006FD210 | src/Misc/Hooks.LaserDraw.cpp:269 | TechnoClass_LaserZap_SetTrackingContext | L4 laser position tracking | a | a live laser follows its firer FLH and target as they move | src/techno.cpp TechnoClass::CreateLaser +0x0 |
| 0x006FD3FD | src/Misc/Hooks.LaserDraw.cpp:53 | TechnoClass_LaserZap_ZAdjust | L3 LaserZAdjust | a | LaserZAdjust per weapon/global | src/techno.cpp TechnoClass::CreateLaser +0x1ed |
| 0x006FD446 | src/Misc/Hooks.LaserDraw.cpp:296 | TechnoClass_LaserZap_Tracking | L4 laser position tracking | a | a live laser follows its firer FLH and target as they move | src/techno.cpp TechnoClass::CreateLaser +0x236 |


### SWType

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x0053B276 | src/Ext/SWType/Hooks.cpp:282 | PsyDom_Fire_Select | S3 psychic dominator fix | b | frees the mind-control link and re-selects on ownership change | src/ion.cpp ?FUN_0053B080@@YIXXZ +0x1f6 |
| 0x006A5F6E | src/Ext/SWType/Hooks.cpp:219 | SidebarClass_6A5F20_TabIndex | S2 UI/behaviour keys | a | per-super TabIndex in the sidebar | src/sidebar.cpp SidebarClass::OnTechnoDestroyed +0x4e |
| 0x006A614D | src/Ext/SWType/Hooks.cpp:230 | SidebarClass_6A6140_TabIndex | S2 UI/behaviour keys | a | per-super TabIndex in the sidebar | src/sidebar.cpp SidebarClass::Factory_Link +0xd |
| 0x006A633D | src/Ext/SWType/Hooks.cpp:241 | SidebarClass_AddCameo_TabIndex | S2 UI/behaviour keys | a | per-super TabIndex in the sidebar | src/sidebar.cpp SidebarClass::Add +0x3d |
| 0x006A8D07 | src/Ext/SWType/Hooks.cpp:279 | (jump) | S2 UI/behaviour keys | a | skips the tab-index check for the new sidebar | src/sidebar.cpp ?AI@StripClass@SidebarClass@@QAE_NAAW4KeyNumType@@ABVPoint2D@@@Z +0x1d7 |
| 0x006ABC9D | src/Ext/SWType/Hooks.cpp:252 | SidebarClass_GetObjectTabIndex_Super | S2 UI/behaviour keys | a | per-super TabIndex in the sidebar | src/sidebar.cpp SidebarClass::GetObjectTabIdx +0x3d |
| 0x006AC67A | src/Ext/SWType/Hooks.cpp:268 | SidebarClass_6AC5F0_TabIndex | S2 UI/behaviour keys | a | per-super TabIndex in the sidebar | src/sidebar.cpp SidebarClass::FUN_006AC5F0 +0x8a |
| 0x006CB5EB | src/Ext/SWType/Hooks.cpp:35 | SuperClass_Grant_ShowTimer | S2 UI/behaviour keys | a | ShowTimer.Priority orders the timer list | src/super.cpp SuperClass::Grant +0x8b |
| 0x006CBD2C | src/Ext/SWType/Hooks.cpp:148 | SuperClass_AI_UseWeeds | S2 UI/behaviour keys | a | UseWeeds: the charge is the owners weed storage | src/super.cpp SuperClass::AI +0x8c |
| 0x006CBEF4 | src/Ext/SWType/Hooks.cpp:109 | SuperClass_AnimStage_UseWeeds | S2 UI/behaviour keys | a | UseWeeds: the charge is the owners weed storage | src/super.cpp SuperClass::Anim_Stage +0x14 |
| 0x006CC1E6 | src/Ext/SWType/Hooks.cpp:204 | SuperClass_SetSWCharge_UseWeeds | S2 UI/behaviour keys | a | UseWeeds: the charge is the owners weed storage | src/super.cpp SuperClass::SetCharge +0x6 |
| 0x006CC390 | src/Ext/SWType/Hooks.cpp:4 | SuperClass_Launch | S1 NewSWType framework | a | a superweapon type can be a Phobos-defined class with its own Activate/Fire | src/super.cpp SuperClass::Launch +0x0 |
| 0x006CC390 | src/Ext/SWType/Hooks.cpp:19 | SuperClass_Place_FireExt | S1 NewSWType framework | a | a superweapon type can be a Phobos-defined class with its own Activate/Fire | src/super.cpp SuperClass::Launch +0x0 |
| 0x006CDE40 | src/Ext/SWType/Hooks.cpp:20 | SuperClass_Place_FireExt | S1 NewSWType framework | a | a superweapon type can be a Phobos-defined class with its own Activate/Fire | src/super.cpp SuperClass::Launch +0x1ab0 |
| 0x006CE6F6 | src/Ext/SWType/Body.cpp:359 | SuperWeaponTypeClass_CTOR | S1 NewSWType framework | a | SWTypeExt side table and its INI keys | src/suprtype.cpp ??0SuperWeaponTypeClass@@QAE@PBD@Z +0x146 |
| 0x006CEE43 | src/Ext/SWType/Body.cpp:377 | SuperWeaponTypeClass_LoadFromINI | S1 NewSWType framework | a | SWTypeExt side table and its INI keys | src/suprtype.cpp SuperWeaponTypeClass::Read_INI +0x423 |
| 0x006CEFE0 | src/Ext/SWType/Body.cpp:368 | SuperWeaponTypeClass_SDDTOR | S1 NewSWType framework | a | SWTypeExt side table and its INI keys | src/suprtype.cpp ??_GSuperWeaponTypeClass@@UAEPAXI@Z +0x0 |
| 0x006DBE74 | src/Ext/SWType/Hooks.cpp:54 | Tactical_SuperLinesCircles_ShowDesignatorRange | S2 UI/behaviour keys | a | draws designator/inhibitor ranges | src/tactical.cpp Tactical::Draw_Radial_Indicators +0x54 |


### Sidebar

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x004E13B2 | src/Ext/Sidebar/Hooks.cpp:126 | GadgetClass_DTOR_ClearCurrentOverGadget | SB3 SWSidebar/MessageColumn | a | new sidebar buttons and the message column, with pointer cleanup | src/gadget.cpp ??1GadgetClass@@UAE@XZ +0x22 |
| 0x004E1A84 | src/Ext/Sidebar/Hooks.cpp:127 | GadgetClass_DTOR_ClearCurrentOverGadget | SB3 SWSidebar/MessageColumn | a | new sidebar buttons and the message column, with pointer cleanup | src/gadget.cpp ??_GGadgetClass@@UAEPAXI@Z +0x24 |
| 0x004F92FB | src/Ext/Sidebar/SWSidebar/SWSidebarClass.cpp:302 | HouseClass_UpdateTechTree_SWSidebar | SB3 SWSidebar/MessageColumn | a | superweapons get their own sidebar column | src/house.cpp HouseClass::AI +0xebb |
| 0x00692419 | src/Ext/Sidebar/Hooks.cpp:102 | DisplayClass_ProcessClickCoords_SkipOnNewButtons | SB3 SWSidebar/MessageColumn | a | new sidebar buttons and the message column, with pointer cleanup | src/scroll.cpp ScrollClass::Resolve_Point +0x119 |
| 0x006A4F0B | src/Ext/Sidebar/Body.cpp:140 | SidebarClass_CTOR | SB4 extension state | a | SidebarExt side table and its save chunk | src/sidebar.cpp ??0SidebarClass@@QAE@XZ +0xab |
| 0x006A5082 | src/Ext/Sidebar/Hooks.cpp:112 | SidebarClass_InitClear_InitializeNewButtons | SB3 SWSidebar/MessageColumn | a | new sidebar buttons and the message column, with pointer cleanup | src/sidebar.cpp SidebarClass::Init_Clear +0x52 |
| 0x006A5839 | src/Ext/Sidebar/Hooks.cpp:119 | SidebarClass_InitIO_InitializeNewButtons | SB3 SWSidebar/MessageColumn | a | new sidebar buttons and the message column, with pointer cleanup | src/sidebar.cpp SidebarClass::Init_IO +0x529 |
| 0x006A593E | src/Ext/Sidebar/Hooks.cpp:7 | SidebarClass_InitForHouse_AdditionalFiles | SB1 producing progress | a | tab%02dpp.shp progress bars | src/sidebar.cpp SidebarClass::Init_For_House +0xfe |
| 0x006A5EA1 | src/Ext/Sidebar/Hooks.cpp:20 | SidebarClass_UnloadShapes_AdditionalFiles | SB1 producing progress | a | tab%02dpp.shp progress bars | src/sidebar.cpp SidebarClass::DisposeOfArt +0x2b1 |
| 0x006A6316 | src/Ext/Sidebar/SWSidebar/SWSidebarClass.cpp:316 | SidebarClass_AddCameo_SuperWeapon_SWSidebar | SB3 SWSidebar/MessageColumn | a | superweapons get their own sidebar column | src/sidebar.cpp SidebarClass::Add +0x16 |
| 0x006A6EB1 | src/Ext/Sidebar/Hooks.cpp:34 | SidebarClass_DrawIt_ProducingProgress | SB1 producing progress | a | tab%02dpp.shp progress bars | src/sidebar.cpp SidebarClass::Draw_It +0x281 |
| 0x006AA790 | src/Ext/Sidebar/SWSidebar/SWSidebarClass.cpp:336 | StripClass_RecheckCameo_RemoveCameo | SB3 SWSidebar/MessageColumn | a | superweapons get their own sidebar column | src/sidebar.cpp ?Recalc@StripClass@SidebarClass@@QAE_NXZ +0x190 |
| 0x006AC5D0 | src/Ext/Sidebar/Body.cpp:159 | SidebarClass_SaveLoad_Prefix | SB4 extension state | a | SidebarExt side table and its save chunk | src/sidebar.cpp SidebarClass::Load +0x0 |
| 0x006AC5DA | src/Ext/Sidebar/Body.cpp:169 | SidebarClass_Load_Suffix | SB4 extension state | a | SidebarExt side table and its save chunk | src/sidebar.cpp SidebarClass::Load +0xa |
| 0x006AC5E0 | src/Ext/Sidebar/Body.cpp:160 | SidebarClass_SaveLoad_Prefix | SB4 extension state | a | SidebarExt side table and its save chunk | src/sidebar.cpp SidebarClass::Save +0x0 |
| 0x006AC5EA | src/Ext/Sidebar/Body.cpp:185 | SidebarClass_Save_Suffix | SB4 extension state | a | SidebarExt side table and its save chunk | src/sidebar.cpp SidebarClass::Save +0xa |
| 0x006AC82F | src/Ext/Sidebar/Body.cpp:149 | SidebarClass_DTOR | SB4 extension state | a | SidebarExt side table and its save chunk | src/sidebar.cpp ??_GSidebarClass@@UAEPAXI@Z +0x3f |
| 0x0072FCB5 | src/Ext/Sidebar/Hooks.cpp:83 | InitSideRectangles_CenterBackground | SB2 UI options | a | centre the pause-menu background | src/txtlabel2.cpp ?Layout_Sidebar_Art@@YIXHH@Z +0x55 |


### House

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x00415A7A | src/Ext/House/Hooks.cpp:441 | AircraftClass_Mission_Retreat_PickEdgeCell | H5 reinforcement planes | a | pick a legal edge cell and place the plane there | src/aircraft.cpp AircraftClass::Do_MISSION_RETREAT +0x2a |
| 0x00430C64 | src/Ext/House/Hooks.cpp:856 | BeaconManagerClass_PlaceBeacon_RecordOrder | H12 beacon order | a | AutoRemoveEarliestBeacon | src/beacon.cpp BeaconManagerClass::PlaceBeacon +0xc4 |
| 0x00430E5D | src/Ext/House/Hooks.cpp:855 | BeaconManagerClass_PlaceBeacon_RecordOrder | H12 beacon order | a | AutoRemoveEarliestBeacon | src/beacon.cpp BeaconManagerClass::PlaceBeacon +0x2bd |
| 0x0043131B | src/Ext/House/Hooks.cpp:830 | BeaconManagerClass_DeleteBeacon_RecordOrder | H12 beacon order | a | AutoRemoveEarliestBeacon | src/beacon.cpp BeaconManagerClass::DeleteBeacon +0x15b |
| 0x00444113 | src/Ext/House/Hooks.AINavalProduction.cpp:12 | BuildingClass_ExitObject_NavalProductionFix1 | H14 naval production | b | the AI naval factory is chosen consistently | src/building.cpp BuildingClass::Exit_Object +0x4b3 |
| 0x00444137 | src/Ext/House/Hooks.AINavalProduction.cpp:29 | BuildingClass_ExitObject_NavalProductionFix2 | H14 naval production | b | the AI naval factory is chosen consistently | src/building.cpp BuildingClass::Exit_Object +0x4d7 |
| 0x00450319 | src/Ext/House/Hooks.AINavalProduction.cpp:42 | BuildingClass_AI_Factory_NavalProductionFix | H14 naval production | b | the AI naval factory is chosen consistently | src/building.cpp BuildingClass::Factory_AI +0x229 |
| 0x0045063F | src/Ext/House/Hooks.cpp:802 | BuildingClass_UpdateRepairSell_PlayerAutoRepair | H11 player auto-repair | a | a persistent auto-repair toggle | src/building.cpp BuildingClass::Repair_AI +0xf |
| 0x004AC534 | src/Ext/House/Hooks.cpp:99 | DisplayClass_ComputeStartPosition_IllegalCoords | H3 base centre | a | limbo-delivered and ignored buildings do not move the base centre | src/display.cpp DisplayClass::Compute_Start_Pos +0x44 |
| 0x004AC6CA | src/Ext/House/Hooks.cpp:929 | DisplayClass_SellModeControl_OwnedBuildingsOverride | H13 repair/sell mode | b | repair/sell mode can be entered without owning a normal building | src/display.cpp DisplayClass::Sell_Mode_Control +0x6a |
| 0x004AC92A | src/Ext/House/Hooks.cpp:920 | DisplayClass_RepairModeControl_OwnedBuildingsOverride | H13 repair/sell mode | b | repair/sell mode can be entered without owning a normal building | src/display.cpp DisplayClass::Repair_Mode_Control +0x6a |
| 0x004AC9B2 | src/Ext/House/Hooks.cpp:873 | MouseClass_ToggleBeaconMode_AllUsed | H12 beacon order | a | AutoRemoveEarliestBeacon | src/display.cpp DisplayClass::Place_Beacon_Mode_Control +0x52 |
| 0x004CA0A1 | src/Ext/House/Hooks.AINavalProduction.cpp:95 | FactoryClass_Abandon_NavalProductionFix | H14 naval production | b | the AI naval factory is chosen consistently | src/factory.cpp FactoryClass::Abandon +0xb1 |
| 0x004DE60B | src/Ext/House/Hooks.cpp:157 | (function_jump) | H4 limbo tracking | a | wraps TechnoClass::UnInit to update the tracking | src/foot.cpp FootClass::Delete_Me +0x3b |
| 0x004F6532 | src/Ext/House/Body.cpp:1258 | HouseClass_CTOR | H0 extension state | a | HouseExt side table and INI | src/house.cpp ??0HouseClass@@QAE@PBVHouseTypeClass@@@Z +0x1092 |
| 0x004F7371 | src/Ext/House/Body.cpp:1268 | HouseClass_DTOR | H0 extension state | a | HouseExt side table and INI | src/house.cpp ??1HouseClass@@UAE@XZ +0x231 |
| 0x004F84D9 | src/Ext/House/Hooks.cpp:41 | HouseClass_Update_RecheckUnitPower | H1 unit/AI power | a | unit power drain and AI power accounting | src/house.cpp HouseClass::AI +0x99 |
| 0x004F8ACC | src/Ext/House/Hooks.cpp:598 | HouseClass_Update_ResetTeamDelay | H9 AI behaviour | a | dynamic AI team delays | src/house.cpp HouseClass::AI +0x68c |
| 0x004F8B14 | src/Ext/House/Hooks.cpp:938 | HouseClass_AI_OwnedBuildingsOverride | H13 repair/sell mode | b | repair/sell mode can be entered without owning a normal building | src/house.cpp HouseClass::AI +0x6d4 |
| 0x004F9038 | src/Ext/House/Hooks.cpp:517 | HouseClass_AI_Superweapons | H7 AI superweapons | a | AISuperWeaponDelay | src/house.cpp HouseClass::AI +0xbf8 |
| 0x004F90F0 | src/Ext/House/Hooks.AINavalProduction.cpp:160 | HouseClass_AI_NavalProductionFix | H14 naval production | b | the AI naval factory is chosen consistently | src/house.cpp HouseClass::AI +0xcb0 |
| 0x004F91A4 | src/Ext/House/Hooks.AINavalProduction.cpp:115 | HouseClass_AI_BuildingProductionCheck | H14 naval production | b | the AI naval factory is chosen consistently | src/house.cpp HouseClass::AI +0xd64 |
| 0x004F9250 | src/Ext/House/Hooks.AINavalProduction.cpp:161 | HouseClass_AI_NavalProductionFix | H14 naval production | b | the AI naval factory is chosen consistently | src/house.cpp HouseClass::AI +0xe10 |
| 0x004F9BFC | src/Ext/House/Hooks.ForceEnemy.cpp:22 | HouseClass_ClearForceEnemy | H15 force enemy | b | a forced enemy is cleared and re-evaluated correctly | src/house.cpp HouseClass::Make_Ally +0x8c |
| 0x004FB63A | src/Ext/House/Hooks.UnitFromFactory.cpp:5 | HouseClass_UnitFromFactory_DisablingEVAUnitReady | H16 EVA | b | unit-ready EVA for the produced unit | src/house.cpp HouseClass::Place_Object +0x55a |
| 0x004FB64B | src/Ext/House/Hooks.UnitFromFactory.cpp:13 | HouseClass_UnitFromFactory_VoiceCreated | H16 EVA | b | unit-ready EVA for the produced unit | src/house.cpp HouseClass::Place_Object +0x56b |
| 0x004FB6FC | src/Ext/House/Hooks.AINavalProduction.cpp:172 | HouseClass_JustBuilt_NavalProductionFix | H14 naval production | b | the AI naval factory is chosen consistently | src/house.cpp HouseClass::Just_Built +0x4c |
| 0x004FD166 | src/Ext/House/Hooks.cpp:73 | HouseClass_RecalcCenter_SetContext | H3 base centre | a | limbo-delivered and ignored buildings do not move the base centre | src/house.cpp HouseClass::Recalc_Center +0x16 |
| 0x004FD1CD | src/Ext/House/Hooks.cpp:83 | HouseClass_RecalcCenter_LimboDelivery | H3 base centre | a | limbo-delivered and ignored buildings do not move the base centre | src/house.cpp HouseClass::Recalc_Center +0x7d |
| 0x004FD463 | src/Ext/House/Hooks.cpp:82 | HouseClass_RecalcCenter_LimboDelivery | H3 base centre | a | limbo-delivered and ignored buildings do not move the base centre | src/house.cpp HouseClass::Recalc_Center +0x313 |
| 0x004FD616 | src/Ext/House/Hooks.cpp:705 | HouseClass_UpdateAI_DontAngerOnAlly | H10 AI bug fixes | b | do not raise anger against allies | src/house.cpp HouseClass::Expert_AI +0x116 |
| 0x004FD635 | src/Ext/House/Hooks.cpp:716 | HouseClass_UpdateAI_DistCalcFix | H10 AI bug fixes | b | distance is computed to the target house, not to self | src/house.cpp HouseClass::Expert_AI +0x135 |
| 0x004FD772 | src/Ext/House/Hooks.ForceEnemy.cpp:23 | HouseClass_ClearForceEnemy | H15 force enemy | b | a forced enemy is cleared and re-evaluated correctly | src/house.cpp HouseClass::Expert_AI +0x272 |
| 0x004FD77C | src/Ext/House/Hooks.cpp:507 | HouseClass_ExpertAI_Superweapons | H7 AI superweapons | a | AISuperWeaponDelay | src/house.cpp HouseClass::Expert_AI +0x27c |
| 0x004FD8F7 | src/Ext/House/Hooks.cpp:576 | HouseClass_UpdateAI_OnLastLegs | H9 AI behaviour | a | AIFireSale and AIAllToHunt | src/house.cpp HouseClass::Expert_AI +0x3f7 |
| 0x004FE0A3 | src/Ext/House/Hooks.AINavalProduction.cpp:150 | HouseClass_AI_RaiseMoney_NavalProductionFix | H14 naval production | b | the AI naval factory is chosen consistently | src/house.cpp HouseClass::AI_Raise_Money +0x393 |
| 0x004FE713 | src/Ext/House/Hooks.AIPower.cpp:14 | HouseClass_AI_BaseConstructionUpdate_AIPower | H1 unit/AI power | a | AI power management and surplus | src/house.cpp HouseClass::AI_Building +0x333 |
| 0x004FF9C9 | src/Ext/House/Hooks.cpp:543 | HouseClass_ExcludeFromMultipleFactoryBonus | H8 factory plants | a | ExcludeFromMultipleFactoryBonus | src/house.cpp HouseClass::Active_Remove +0x49 |
| 0x004FFA99 | src/Ext/House/Hooks.cpp:542 | HouseClass_ExcludeFromMultipleFactoryBonus | H8 factory plants | a | ExcludeFromMultipleFactoryBonus | src/house.cpp HouseClass::Active_Add +0x49 |
| 0x00500910 | src/Ext/House/Hooks.cpp:561 | HouseClass_GetFactoryCount | H8 factory plants | a | ExcludeFromMultipleFactoryBonus | src/house.cpp HouseClass::FUN_00500910 +0x0 |
| 0x0050114D | src/Ext/House/Body.cpp:1277 | HouseClass_InitFromINI | H0 extension state | a | HouseExt side table and INI | src/house.cpp HouseClass::Read_INI +0x60d |
| 0x005025F0 | src/Ext/House/Hooks.cpp:16 | HouseClass_RegisterGain | H1 unit/AI power | a | unit power drain and AI power accounting | src/house.cpp HouseClass::Tracking_Active_Remove +0x0 |
| 0x00502A80 | src/Ext/House/Hooks.cpp:17 | HouseClass_RegisterGain | H1 unit/AI power | a | unit power drain and AI power accounting | src/house.cpp HouseClass::Tracking_Active_Add +0x0 |
| 0x005047D0 | src/Ext/House/Hooks.ForceEnemy.cpp:3 | HouseClass_UpdateAngerNodes_SetForceEnemy | H15 force enemy | b | a forced enemy is cleared and re-evaluated correctly | src/house.cpp HouseClass::Add_Anger +0x40 |
| 0x00508D45 | src/Ext/House/Hooks.AIPower.cpp:7 | HouseClass_UpdatePower_BeforeDrainClamp | H1 unit/AI power | a | AI power management and surplus | src/house.cpp HouseClass::Recalc_Power_Drain +0x115 |
| 0x00508D8D | src/Ext/House/Hooks.cpp:29 | HouseClass_UpdatePower_AfterBuildings | H1 unit/AI power | a | unit power drain and AI power accounting | src/house.cpp HouseClass::Recalc_Power_Drain +0x15d |
| 0x00508E17 | src/Ext/House/Hooks.cpp:675 | HouseClass_UpdateRadar_FreeRadar | H9 AI behaviour | a | FreeRadar/ForceRadar | src/house.cpp HouseClass::Recalc_Radar_Availability +0x27 |
| 0x0050ACAF | src/Ext/House/Hooks.AIPower.cpp:64 | HouseClass_AITakeover_AIPower | H1 unit/AI power | a | AI power management and surplus | src/house.cpp HouseClass::AI_Takeover +0x6ef |
| 0x0050AEBD | src/Ext/House/Hooks.AIPower.cpp:63 | HouseClass_AITakeover_AIPower | H1 unit/AI power | a | AI power management and surplus | src/house.cpp HouseClass::AI_Takeover +0x8fd |
| 0x0050B669 | src/Ext/House/Hooks.cpp:492 | HouseClass_ShouldDisableCameo_GreyCameo | H6 cameo/build limits | a | grey a cameo at the build limit | src/house.cpp HouseClass::FUN_0050B370 +0x2f9 |
| 0x0050BF60 | src/Ext/House/Hooks.cpp:726 | HouseClass_CalculateCostMultipliers | H8 factory plants | a | FactoryPlant.MaxCount | src/house.cpp HouseClass::CalculateCostMultipliers +0x0 |
| 0x00536FA0 | src/Ext/House/Hooks.cpp:775 | ToggleRepariModeCommandClass_Execute_PlayerAutoRepair | H11 player auto-repair | a | a persistent auto-repair toggle | src/init.cpp ToggleRepairCommandClass::Execute +0x0 |
| 0x0065E6DB | src/Ext/House/Hooks.cpp:411 | HouseClass_SendParadrop_PickEdgeCell | H5 reinforcement planes | a | pick a legal edge cell and place the plane there | src/reinf.cpp ?Create_Paradrop_Planes@@YIHPAVHouseClass@@HHW4MissionType@@PAVAbstractClass@@2HH@Z +0x7b |
| 0x0065E73A | src/Ext/House/Hooks.cpp:429 | HouseClass_SendParadrop_PlaceAircraft | H5 reinforcement planes | a | pick a legal edge cell and place the plane there | src/reinf.cpp ?Create_Paradrop_Planes@@YIHPAVHouseClass@@HHW4MissionType@@PAVAbstractClass@@2HH@Z +0xda |
| 0x0065E881 | src/Ext/House/Hooks.cpp:381 | HouseClass_SendAirstrike_PickEdgeCell | H5 reinforcement planes | a | pick a legal edge cell and place the plane there | src/reinf.cpp ?Create_Airstrike_Planes@@YIHPAVHouseClass@@HHW4MissionType@@PAVAbstractClass@@2HHPAVAirstrikeClass@@@Z +0x31 |
| 0x0065E997 | src/Ext/House/Hooks.cpp:399 | HouseClass_SendAirstrike_PlaceAircraft | H5 reinforcement planes | a | pick a legal edge cell and place the plane there | src/reinf.cpp ?Create_Airstrike_Planes@@YIHPAVHouseClass@@HHW4MissionType@@PAVAbstractClass@@2HHPAVAirstrikeClass@@@Z +0x147 |
| 0x0065EB2D | src/Ext/House/Hooks.cpp:351 | HouseClass_SendSpyPlane_PickEdgeCell | H5 reinforcement planes | a | pick a legal edge cell and place the plane there | src/reinf.cpp ?Create_Spy_Planes@@YIHPAVHouseClass@@HHW4MissionType@@PAVAbstractClass@@2@Z +0x7d |
| 0x0065EB8D | src/Ext/House/Hooks.cpp:369 | HouseClass_SendSpyPlane_PlaceAircraft | H5 reinforcement planes | a | pick a legal edge cell and place the plane there | src/reinf.cpp ?Create_Spy_Planes@@YIHPAVHouseClass@@HHW4MissionType@@PAVAbstractClass@@2@Z +0xdd |
| 0x00687B18 | src/Ext/House/Hooks.cpp:123 | ScenarioClass_ReadINI_StartTracking | H4 limbo tracking | a | per-house counts of limboed technos, auto-death on owner change | src/scenario.cpp ?Read_Scenario_INI@@YI_NAAVCCINIClass@@_N@Z +0xff8 |
| 0x006A5395 | src/Ext/House/Hooks.cpp:761 | SidebarClass_InitIO_InitRepairButton | H11 player auto-repair | a | a persistent auto-repair toggle | src/sidebar.cpp SidebarClass::Init_IO +0x85 |
| 0x006A78F6 | src/Ext/House/Hooks.cpp:784 | SidebarClass_Update_ToggleRepair | H11 player auto-repair | a | a persistent auto-repair toggle | src/sidebar.cpp SidebarClass::AI +0x176 |
| 0x006A7AE1 | src/Ext/House/Hooks.cpp:793 | SidebarClass_Update_RepairButton | H11 player auto-repair | a | a persistent auto-repair toggle | src/sidebar.cpp SidebarClass::AI +0x361 |
| 0x006F6BC9 | src/Ext/House/Hooks.cpp:160 | TechnoClass_Limbo_AddTracking | H4 limbo tracking | a | per-house counts of limboed technos, auto-death on owner change | src/techno.cpp TechnoClass::Limbo +0x109 |
| 0x006F6D85 | src/Ext/House/Hooks.cpp:175 | TechnoClass_Unlimbo_RemoveTracking | H4 limbo tracking | a | per-house counts of limboed technos, auto-death on owner change | src/techno.cpp TechnoClass::Unlimbo +0xe5 |
| 0x007015C9 | src/Ext/House/Hooks.cpp:198 | TechnoClass_Captured_UpdateTracking | H4 limbo tracking | a | per-house counts of limboed technos, auto-death on owner change | src/techno.cpp TechnoClass::Captured +0x129 |
| 0x0071F003 | src/Ext/House/Hooks.AINavalProduction.cpp:189 | TEventClass_Execute_NavalProductionFix | H14 naval production | b | the AI naval factory is chosen consistently | src/tevent.cpp ??RTEventClass@@QAE_NW4TEventType@@PBVHouseClass@@PBVObjectClass@@AAV?$CDTimerClass@VFrameTimerClass@@@@AA_NPAVTechnoClass@@@Z +0x6c3 |
| 0x0073E474 | src/Ext/House/Hooks.cpp:49 | UnitClass_Unload_Storage | H2 economy | a | Refinery.UseStorage and Storage.TiberiumIndex | src/unit.cpp UnitClass::Do_MISSION_UNLOAD +0xe44 |
| 0x007E3FB4 | src/Ext/House/Hooks.cpp:158 | (function_jump) | H4 limbo tracking | a | wraps TechnoClass::UnInit to update the tracking | (no manifest row) |


### Foot

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x004D4203 | src/Ext/Foot/Hooks.DisallowMoving.cpp:215 | FootClass_Mission_Move_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/foot.cpp FootClass::Do_MISSION_MOVE +0x3 |
| 0x004D5716 | src/Ext/Foot/Hooks.DisallowMoving.cpp:278 | FootClass_ApproachTarget_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/foot.cpp FootClass::Approach_Target +0x86 |
| 0x004D5716 | src/Ext/Foot/Hooks.DisallowMoving.cpp:288 | FootClass_ApproachTarget_DisallowMoving_ResetTarget | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/foot.cpp FootClass::Approach_Target +0x86 |
| 0x004D6AAB | src/Ext/Foot/Hooks.DisallowMoving.cpp:253 | FootClass_Mission_AreaGuard_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/foot.cpp FootClass::Do_MISSION_GUARD_AREA +0xb |
| 0x004D7EB5 | src/Ext/Foot/Hooks.DisallowMoving.cpp:244 | FootClass_ActiveClickWith_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/foot.cpp FootClass::Active_Click_With +0x165 |
| 0x004D9563 | src/Ext/Foot/Hooks.DisallowMoving.cpp:228 | FootClass_AssignDestination_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/foot.cpp FootClass::Assign_Destination +0xb3 |
| 0x0051AA84 | src/Ext/Foot/Hooks.DisallowMoving.cpp:44 | InfantryClass_AssignDestination_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/infantry.cpp InfantryClass::Assign_Destination +0x44 |
| 0x0051CB8C | src/Ext/Foot/Hooks.DisallowMoving.cpp:104 | InfantryClass_GetFireError_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/infantry.cpp InfantryClass::Can_Fire +0x2dc |
| 0x0051D0DD | src/Ext/Foot/Hooks.DisallowMoving.cpp:54 | InfantryClass_Scatter_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/infantry.cpp InfantryClass::Scatter +0xd |
| 0x0051EB94 | src/Ext/Foot/Hooks.DisallowMoving.cpp:61 | InfantryClass_WhatAction_ObjectClass_DisallowMoving_1 | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/infantry.cpp InfantryClass::What_Action +0x7e4 |
| 0x0051EBDF | src/Ext/Foot/Hooks.DisallowMoving.cpp:68 | InfantryClass_WhatAction_ObjectClass_DisallowMoving_2 | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/infantry.cpp InfantryClass::What_Action +0x82f |
| 0x0051F543 | src/Ext/Foot/Hooks.DisallowMoving.cpp:91 | InfantryClass_Mission_Hunt_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/infantry.cpp InfantryClass::Do_MISSION_HUNT +0x3 |
| 0x0051F8A8 | src/Ext/Foot/Hooks.DisallowMoving.cpp:75 | InfantryClass_WhatAction_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/infantry.cpp InfantryClass::What_Action +0xa8 |
| 0x005216F2 | src/Ext/Foot/Hooks.DisallowMoving.cpp:34 | InfantryClass_IsReadyToRandomAnimate_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/infantry.cpp InfantryClass::Is_Ready_To_Random_Animate +0x22 |
| 0x006F7CE2 | src/Ext/Foot/Hooks.DisallowMoving.cpp:302 | TechnoClass_CanAutoTargetObject_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/techno.cpp TechnoClass::CanAutoTargetObject +0x42 |
| 0x006FCDD2 | src/Ext/Foot/Hooks.DisallowMoving.cpp:339 | TechnoClass_AssignTarget_DisallowMoving_ResetTarget | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/techno.cpp TechnoClass::Assign_Target +0x22 |
| 0x007088E3 | src/Ext/Foot/Hooks.DisallowMoving.cpp:320 | TechnoClass_ShouldRetaliate_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/techno.cpp TechnoClass::Is_Allowed_To_Retaliate +0x123 |
| 0x00736B60 | src/Ext/Foot/Hooks.DisallowMoving.cpp:175 | UnitClass_RotationAI_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/unit.cpp UnitClass::Rotation_AI +0x1d0 |
| 0x0073EFC4 | src/Ext/Foot/Hooks.DisallowMoving.cpp:187 | UnitClass_Mission_Hunt_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/unit.cpp UnitClass::Do_MISSION_HUNT +0x4 |
| 0x0074038F | src/Ext/Foot/Hooks.DisallowMoving.cpp:133 | UnitClass_WhatAction_ObjectClass_DisallowMoving_1 | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/unit.cpp UnitClass::What_Action +0x63f |
| 0x007403B7 | src/Ext/Foot/Hooks.DisallowMoving.cpp:140 | UnitClass_WhatAction_ObjectClass_DisallowMoving_2 | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/unit.cpp UnitClass::What_Action +0x667 |
| 0x00740709 | src/Ext/Foot/Hooks.DisallowMoving.cpp:147 | UnitClass_WhatAction_DisallowMoving_1 | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/unit.cpp UnitClass::What_Action +0x259 |
| 0x00740744 | src/Ext/Foot/Hooks.DisallowMoving.cpp:154 | UnitClass_WhatAction_DisallowMoving_2 | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/unit.cpp UnitClass::What_Action +0x294 |
| 0x0074132B | src/Ext/Foot/Hooks.DisallowMoving.cpp:200 | UnitClass_GetFireError_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/unit.cpp UnitClass::Can_Fire +0x35b |
| 0x00741AA7 | src/Ext/Foot/Hooks.DisallowMoving.cpp:119 | UnitClass_AssignDestination_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/unit.cpp UnitClass::Assign_Destination +0x137 |
| 0x00743B4B | src/Ext/Foot/Hooks.DisallowMoving.cpp:126 | UnitClass_Scatter_DisallowMoving | F1 DisallowMoving | a | permanently/temporarily stationary units: every movement, target, scatter and fire-error entry is gated | src/unit.cpp UnitClass::Scatter +0xfb |


### Jumpjet

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x0054AD41 | src/Ext/Unit/Hooks.Jumpjet.cpp:477 | JumpjetLocomotionClass_Link_To_Object_LocomotorWarhead | J7 locomotor warhead | a | a LocomotorWarhead can override the jumpjet parameters | src/jumpjet.cpp JumpjetLocomotionClass::Link_To_Object +0x11 |
| 0x0054AE44 | src/Ext/Unit/Hooks.Jumpjet.cpp:212 | JumpjetLocomotionClass_LinkToObject_FixFacing | J2 locomotor behaviour | b | crash speed, EMP wobble, turret facing, tilt-crash, piggyback restore, initial facing | src/jumpjet.cpp JumpjetLocomotionClass::Link_To_Object +0x114 |
| 0x0054BBD0 | src/Ext/Unit/Hooks.Jumpjet.cpp:397 | JumpjetLocomotionClass_Ascending_JumpjetStraightAscend | J5 straight ascend | a | JumpjetStraightAscend | src/jumpjet.cpp JumpjetLocomotionClass::Process_Ascent +0x1a0 |
| 0x0054CB0E | src/Ext/Unit/Hooks.Jumpjet.cpp:153 | JumpjetLocomotionClass_State5_CrashSpin | J3 crash spin | a | JumpjetRotateOnCrash and CrashROT | src/jumpjet.cpp JumpjetLocomotionClass::Process_Crashing +0x7e |
| 0x0054D208 | src/Ext/Unit/Hooks.Jumpjet.cpp:115 | JumpjetLocomotionClass_MovementAI_EMPWobble | J2 locomotor behaviour | b | crash speed, EMP wobble, turret facing, tilt-crash, piggyback restore, initial facing | src/jumpjet.cpp JumpjetLocomotionClass::Movement_AI +0x118 |
| 0x0054D326 | src/Ext/Unit/Hooks.Jumpjet.cpp:109 | JumpjetLocomotionClass_MovementAI_CrashSpeedFix | J2 locomotor behaviour | b | crash speed, EMP wobble, turret facing, tilt-crash, piggyback restore, initial facing | src/jumpjet.cpp JumpjetLocomotionClass::Movement_AI +0x236 |
| 0x0054D4C0 | src/Ext/Unit/Hooks.Jumpjet.cpp:382 | JumpjetLocomotionClass_sub_54D0F0_NoStuck | J4 climb prediction | a | JumpjetClimbPredictHeight and JumpjetClimbWithoutCutOut | src/jumpjet.cpp JumpjetLocomotionClass::Movement_AI +0x3d0 |
| 0x0054D600 | src/Ext/Unit/Hooks.Jumpjet.cpp:413 | JumpjetLocomotionClass_MovementAI_JumpjetStraightAscend | J5 straight ascend | a | JumpjetStraightAscend | src/jumpjet.cpp JumpjetLocomotionClass::Movement_AI +0x510 |
| 0x0054D820 | src/Ext/Unit/Hooks.Jumpjet.cpp:450 | JumpjetLocomotionClass_GetFloorZ_SetContext | J6 climb ignore building | a | JumpjetClimbIgnoreBuilding | src/jumpjet.cpp JumpjetLocomotionClass::Desired_Flight_Level +0x0 |
| 0x0054D827 | src/Ext/Unit/Hooks.Jumpjet.cpp:369 | JumpjetLocomotionClass_sub_54D820_PredictHeight | J4 climb prediction | a | JumpjetClimbPredictHeight and JumpjetClimbWithoutCutOut | src/jumpjet.cpp JumpjetLocomotionClass::Desired_Flight_Level +0x7 |
| 0x0054D859 | src/Ext/Unit/Hooks.Jumpjet.cpp:467 | JumpjetLocomotionClass_GetFloorZ_IgnoreBuilding | J6 climb ignore building | a | JumpjetClimbIgnoreBuilding | src/jumpjet.cpp JumpjetLocomotionClass::Desired_Flight_Level +0x39 |
| 0x0054D8EA | src/Ext/Unit/Hooks.Jumpjet.cpp:466 | JumpjetLocomotionClass_GetFloorZ_IgnoreBuilding | J6 climb ignore building | a | JumpjetClimbIgnoreBuilding | src/jumpjet.cpp JumpjetLocomotionClass::Desired_Flight_Level +0xca |
| 0x0054DAC4 | src/Ext/Unit/Hooks.Jumpjet.cpp:193 | JumpjetLocomotionClass_EndPiggyback_Blyat | J2 locomotor behaviour | b | crash speed, EMP wobble, turret facing, tilt-crash, piggyback restore, initial facing | src/jumpjet.cpp JumpjetLocomotionClass::End_Piggyback +0x74 |
| 0x0070B649 | src/Ext/Unit/Hooks.Jumpjet.cpp:172 | TechnoClass_RigidBodyDynamics_NoTiltCrashBlyat | J2 locomotor behaviour | b | crash speed, EMP wobble, turret facing, tilt-crash, piggyback restore, initial facing | src/techno.cpp TechnoClass::Try_To_Cloak +0xd9 |
| 0x00736990 | src/Ext/Unit/Hooks.Jumpjet.cpp:126 | UnitClass_UpdateRotation_TurretFacing_EMP | J2 locomotor behaviour | b | crash speed, EMP wobble, turret facing, tilt-crash, piggyback restore, initial facing | src/unit.cpp UnitClass::Rotation_AI +0x0 |
| 0x00736BA3 | src/Ext/Unit/Hooks.Jumpjet.cpp:138 | UnitClass_UpdateRotation_TurretFacing_Jumpjet | J2 locomotor behaviour | b | crash speed, EMP wobble, turret facing, tilt-crash, piggyback restore, initial facing | src/unit.cpp UnitClass::Rotation_AI +0x213 |
| 0x00736E6E | src/Ext/Unit/Hooks.Jumpjet.cpp:50 | UnitClass_UpdateFiring_OmniFireTurnToTarget | J1 firing facing | b | jumpjet facing/turret desync and OmniFire turn-to-target | src/unit.cpp UnitClass::Firing_AI +0x7e |
| 0x00736F78 | src/Ext/Unit/Hooks.Jumpjet.cpp:13 | UnitClass_UpdateFiring_FireErrorIsFACING | J1 firing facing | b | jumpjet facing/turret desync and OmniFire turn-to-target | src/unit.cpp UnitClass::Firing_AI +0x188 |
| 0x007ECDB4 | src/Ext/Unit/Hooks.Jumpjet.cpp:107 | (function_jump) | J2 locomotor behaviour | b | DoTurn syncs both facings | (no manifest row) |
| 0x007ECDB8 | src/Ext/Unit/Hooks.Jumpjet.cpp:235 | (function_jump) | J2 locomotor behaviour | b | Unlimbo syncs the facing | (no manifest row) |
| 0x007ECDF4 | src/Ext/Unit/Hooks.Jumpjet.cpp:191 | (function_jump) | J2 locomotor behaviour | b | Can_Fire refuses while crashing | (no manifest row) |


### Teleport

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x007193F6 | src/Ext/TechnoType/Hooks.Teleport.cpp:13 | TeleportLocomotionClass_ILocomotion_Process_WarpoutAnim | T1 warp customisation | a | per-type WarpIn/WarpOut/Chronoshift anims, warp weapons, chrono delays and sphere pre-delay | src/teleport.cpp TeleportLocomotionClass::Process +0x106 |
| 0x00719742 | src/Ext/TechnoType/Hooks.Teleport.cpp:74 | TeleportLocomotionClass_ILocomotion_Process_WarpInAnim | T1 warp customisation | a | per-type WarpIn/WarpOut/Chronoshift anims, warp weapons, chrono delays and sphere pre-delay | src/teleport.cpp TeleportLocomotionClass::Process +0x452 |
| 0x007197E4 | src/Ext/TechnoType/Hooks.Teleport.cpp:154 | TeleportLocomotionClass_Process_ChronospherePreDelay | T1 warp customisation | a | per-type WarpIn/WarpOut/Chronoshift anims, warp weapons, chrono delays and sphere pre-delay | src/teleport.cpp TeleportLocomotionClass::Process +0x4f4 |
| 0x00719827 | src/Ext/TechnoType/Hooks.Teleport.cpp:100 | TeleportLocomotionClass_ILocomotion_Process_ChronoshiftWarpOutAnim | T1 warp customisation | a | per-type WarpIn/WarpOut/Chronoshift anims, warp weapons, chrono delays and sphere pre-delay | src/teleport.cpp TeleportLocomotionClass::Process +0x537 |
| 0x00719973 | src/Ext/TechnoType/Hooks.Teleport.cpp:142 | TeleportLocomotionClass_ILocomotion_Process_ChronoDelay | T1 warp customisation | a | per-type WarpIn/WarpOut/Chronoshift anims, warp weapons, chrono delays and sphere pre-delay | src/teleport.cpp TeleportLocomotionClass::Process +0x683 |
| 0x00719B1E | src/Ext/TechnoType/Hooks.Teleport.cpp:121 | TeleportLocomotionClass_ILocomotion_Process_ChronoshiftWarpInAnim | T1 warp customisation | a | per-type WarpIn/WarpOut/Chronoshift anims, warp weapons, chrono delays and sphere pre-delay | src/teleport.cpp TeleportLocomotionClass::Process +0x82e |
| 0x00719BD9 | src/Ext/TechnoType/Hooks.Teleport.cpp:165 | TeleportLocomotionClass_Process_ChronosphereDelay2 | T1 warp customisation | a | per-type WarpIn/WarpOut/Chronoshift anims, warp weapons, chrono delays and sphere pre-delay | src/teleport.cpp TeleportLocomotionClass::Process +0x8e9 |


### Team

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x0065DF67 | src/Ext/Team/Hooks.cpp:7 | TeamTypeClass_CreateMembers_LoadOntoTransport | TM1 load-onto-transport fix | b | TAction 7/80/107 loads the payload and gunner correctly (Ares only) | src/reinf.cpp ?_Create_Group@@YIPAVFootClass@@PBVTeamTypeClass@@@Z +0x237 |
| 0x006E8B46 | src/Ext/Team/Body.cpp:56 | TeamClass_CTOR | TM0 extension state | a | TeamExt side table | src/team.cpp ??0TeamClass@@QAE@PBVTeamTypeClass@@PAVHouseClass@@PAX@Z +0xb6 |
| 0x006E8EC6 | src/Ext/Team/Body.cpp:66 | TeamClass_DTOR | TM0 extension state | a | TeamExt side table | src/team.cpp ??1TeamClass@@UAE@XZ +0xe6 |
| 0x006EA6BE | src/Ext/Team/Hooks.cpp:62 | TeamClass_CanAddMember_Consideration | TM2 ConsideredAs | a | TeamMember.ConsideredAs matches a different type in a task force | src/team.cpp TeamClass::Can_Add +0xae |
| 0x006EA870 | src/Ext/Team/Hooks.cpp:154 | TeamClass_LiberateMember_Start | TM3 recruitable on liberate | a | SetRecruitableOnLiberate | src/team.cpp TeamClass::Remove +0x0 |
| 0x006EA8E7 | src/Ext/Team/Hooks.cpp:87 | TeamClass_LiberateMember_Consideration | TM2 ConsideredAs | a | TeamMember.ConsideredAs matches a different type in a task force | src/team.cpp TeamClass::Remove +0x77 |
| 0x006EAD73 | src/Ext/Team/Hooks.cpp:113 | TeamClass_RecruitMember_Consideration | TM2 ConsideredAs | a | TeamMember.ConsideredAs matches a different type in a task force | src/team.cpp TeamClass::Recruit +0x2e3 |
| 0x006EF57F | src/Ext/Team/Hooks.cpp:127 | TeamClass_GetTaskForceMissingMemberTypes_Consideration | TM2 ConsideredAs | a | TeamMember.ConsideredAs matches a different type in a task force | src/team.cpp TeamClass::Team_Members +0xaf |


### TeamType

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x0065DBD0 | src/Ext/TeamType/Hooks.cpp:3 | TeamTypeClass_CreateInstance_Plane | TT1 paradrop aircraft | a | ParaDropAircraft overrides the transport type | src/reinf.cpp ?Do_Reinforcements@@YI_NPBVTeamTypeClass@@H@Z +0x2f0 |
| 0x006F08E6 | src/Ext/TeamType/Body.cpp:49 | TeamTypeClass_CTOR | TT0 extension state | a | TeamTypeExt side table and INI | src/teamtype.cpp ??0TeamTypeClass@@QAE@PBD@Z +0x206 |
| 0x006F1528 | src/Ext/TeamType/Body.cpp:68 | TeamTypeClass_LoadFromINI | TT0 extension state | a | TeamTypeExt side table and INI | src/teamtype.cpp TeamTypeClass::Read_INI +0x498 |
| 0x006F1535 | src/Ext/TeamType/Body.cpp:67 | TeamTypeClass_LoadFromINI | TT0 extension state | a | TeamTypeExt side table and INI | src/teamtype.cpp TeamTypeClass::Read_INI +0x4a5 |
| 0x006F20D0 | src/Ext/TeamType/Body.cpp:58 | TeamTypeClass_DTOR | TT0 extension state | a | TeamTypeExt side table and INI | src/teamtype.cpp ??_GTeamTypeClass@@UAEPAXI@Z +0x0 |


### Trigger

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x00725FC7 | src/Ext/Trigger/Hooks.cpp:81 | TriggerClass_CTOR_PlayerAtX | TR1 Player @ X | a | a trigger can belong to a multiplayer player slot ("<Player @ A>") instead of a HouseType | src/trigger.cpp ??0TriggerClass@@QAE@PAVTriggerTypeClass@@@Z +0x27 |
| 0x0072652D | src/Ext/Trigger/Hooks.cpp:56 | TriggerClass_Logic_PlayerAtX | TR1 Player @ X | a | a trigger can belong to a multiplayer player slot ("<Player @ A>") instead of a HouseType | src/trigger.cpp TriggerClass::Should_Spring +0x6d |
| 0x007265F7 | src/Ext/Trigger/Hooks.cpp:55 | TriggerClass_Logic_PlayerAtX | TR1 Player @ X | a | a trigger can belong to a multiplayer player slot ("<Player @ A>") instead of a HouseType | src/trigger.cpp TriggerClass::Spring +0x37 |
| 0x00726727 | src/Ext/Trigger/Hooks.cpp:101 | TriggerClass_Destroy_PlayerAtX | TR1 Player @ X | a | a trigger can belong to a multiplayer player slot ("<Player @ A>") instead of a HouseType | src/trigger.cpp TriggerClass::Mark_To_Delete +0x7 |
| 0x00727024 | src/Ext/Trigger/Hooks.cpp:17 | TriggerTypeClass_HasGlobalSetOrClearedEvent | TR2 variable comparison events | a | the new local/global variable comparison events count as set/cleared events | src/trigtype.cpp TriggerTypeClass::Is_Linked_To_Global +0x14 |
| 0x00727064 | src/Ext/Trigger/Hooks.cpp:5 | TriggerTypeClass_HasLocalSetOrClearedEvent | TR2 variable comparison events | a | the new local/global variable comparison events count as set/cleared events | src/trigtype.cpp TriggerTypeClass::Is_Linked_To_Local +0x14 |
| 0x00727292 | src/Ext/Trigger/Hooks.cpp:32 | TriggerTypeClass_ReadINI_PlayerAtX | TR1 Player @ X | a | a trigger can belong to a multiplayer player slot ("<Player @ A>") instead of a HouseType | src/trigtype.cpp TriggerTypeClass::Read_INI +0x52 |


### TEvent

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x0071E940 | src/Ext/TEvent/Hooks.cpp:5 | TEventClass_Execute | TE1 new logic events | a | local/global variable comparison events | src/tevent.cpp ??RTEventClass@@QAE_NW4TEventType@@PBVHouseClass@@PBVObjectClass@@AAV?$CDTimerClass@VFrameTimerClass@@@@AA_NPAVTechnoClass@@@Z +0x0 |
| 0x0071ECE1 | src/Ext/TEvent/Hooks.cpp:85 | TriggerClass_SpyAsInfantryOrHouse | TE2 spy event fixes | b | spy events combine country and infantry type | src/tevent.cpp ??RTEventClass@@QAE_NW4TEventType@@PBVHouseClass@@PBVObjectClass@@AAV?$CDTimerClass@VFrameTimerClass@@@@AA_NPAVTechnoClass@@@Z +0x3a1 |
| 0x0071ED5E | src/Ext/TEvent/Hooks.cpp:84 | TriggerClass_SpyAsInfantryOrHouse | TE2 spy event fixes | b | spy events combine country and infantry type | src/tevent.cpp ??RTEventClass@@QAE_NW4TEventType@@PBVHouseClass@@PBVObjectClass@@AAV?$CDTimerClass@VFrameTimerClass@@@@AA_NPAVTechnoClass@@@Z +0x41e |
| 0x0071F3FE | src/Ext/TEvent/Hooks.cpp:40 | TEventClass_BuildINIEntry | TE1 new logic events | a | local/global variable comparison events | src/tevent.cpp TEventClass::Build_INI_Entry +0x6e |
| 0x0071F9C0 | src/Ext/TEvent/Hooks.cpp:67 | TEventClass_GetStateB_SpyEvent | TE2 spy event fixes | b | spy events do not use StateB as a boolean flag | src/tevent.cpp TEventClass::Is_To_Flag_As_Tripped +0x0 |
| 0x00726577 | src/Ext/TEvent/Hooks.cpp:54 | TEventClass_Persistable | TE1 new logic events | a | local/global variable comparison events | src/trigger.cpp TriggerClass::Should_Spring +0xb7 |
| 0x007271F9 | src/Ext/TEvent/Hooks.cpp:24 | TEventClass_GetFlags | TE1 new logic events | a | local/global variable comparison events | src/trigtype.cpp TriggerTypeClass::Attaches_To +0x19 |


### Script

| address | Phobos | hook | cluster | class | what Phobos does | our reconstruction |
|---|---|---|---|---|---|---|
| 0x006E9443 | src/Ext/Script/Hooks.cpp:4 | TeamClass_AI | SC1 ForceJump | a | a timed force-jump in AI scripts | src/team.cpp TeamClass::AI +0x303 |
| 0x006E95B3 | src/Ext/Script/Hooks.cpp:56 | TeamClass_AI_MoveToCell | SC2 NewINIFormat | b | honour NewINIFormat when decoding move-cell coordinates | src/team.cpp TeamClass::AI +0x473 |
| 0x006EB5B0 | src/Ext/Script/Hooks.cpp:200 | TeamClass_AttackFocus_CaptureAndInfiltrate | SC3 attack focus | b | engineer/infiltrator does not refresh its animation every frame | src/team.cpp TeamClass::Coordinate_Attack +0x120 |
| 0x006EB7FC | src/Ext/Script/Hooks.cpp:221 | TeamClass_AttackFocus_CaptureAndInfiltrate2 | SC3 attack focus | b | engineer/infiltrator does not refresh its animation every frame | src/team.cpp TeamClass::Coordinate_Attack +0x36c |
| 0x006EFEFB | src/Ext/Script/Hooks.cpp:76 | TMission_ChronoShiftToBuilding_SuperWeapons | SC4 chrono AI missions | b | the AI chrono missions pick the real ChronoSphere/Warp super | src/team.cpp TeamClass::TMission_CHRONO_BUILDING +0x9b |
| 0x006F0008 | src/Ext/Script/Hooks.cpp:93 | TMission_ChronoShiftToBuilding_SWIndex | SC4 chrono AI missions | b | the AI chrono missions pick the real ChronoSphere/Warp super | src/team.cpp TeamClass::TMission_CHRONO_BUILDING +0x1a8 |
| 0x006F005F | src/Ext/Script/Hooks.cpp:92 | TMission_ChronoShiftToBuilding_SWIndex | SC4 chrono AI missions | b | the AI chrono missions pick the real ChronoSphere/Warp super | src/team.cpp TeamClass::TMission_CHRONO_BUILDING +0x1ff |
| 0x006F01B0 | src/Ext/Script/Hooks.cpp:113 | TMission_ChronoShiftToTarget_SuperWeapons | SC4 chrono AI missions | b | the AI chrono missions pick the real ChronoSphere/Warp super | src/team.cpp TeamClass::TMission_CHRONO_ATTACK +0x80 |
| 0x006F02AD | src/Ext/Script/Hooks.cpp:129 | TMission_ChronoShiftToTarget_SWIndex | SC4 chrono AI missions | b | the AI chrono missions pick the real ChronoSphere/Warp super | src/team.cpp TeamClass::TMission_CHRONO_ATTACK +0x17d |
| 0x006F0304 | src/Ext/Script/Hooks.cpp:128 | TMission_ChronoShiftToTarget_SWIndex | SC4 chrono AI missions | b | the AI chrono missions pick the real ChronoSphere/Warp super | src/team.cpp TeamClass::TMission_CHRONO_ATTACK +0x1d4 |
| 0x00723CA0 | src/Ext/Script/Hooks.cpp:150 | ScriptActionNode_Read | SC5 script argument parsing | a | building names and "low/hight/far" in script action arguments | src/tmission.cpp TeamMissionClass::Fill_In +0x0 |

## Top 3 features to port

Scored on mod value (how many mods use it and how visible it is) times
tractability (how much engine coupling the first useful slice needs), both 1-5.
The ties are broken by breadth of hooks and gameplay impact.

| rank | feature | subsystem | hooks | value | tractability | score |
|---|---|---|---:|---:|---:|---:|
| 1 | AnimType drawing extensions | Anim | 18 | 4 | 5 | 20 |
| 2 | Weapon-driven EBolt visuals | EBolt | 21 | 4 | 4 | 16 |
| 3 | Multi-type radiation fields | RadSite | 19 | 4 | 4 | 16 |
| 4 | DisallowMoving | Foot | 26 | 3 | 4 | 12 |
| 4 | Player auto-repair + beacon order | House | 10 | 3 | 4 | 12 |
| 4 | Teleport warp customisation | Teleport | 7 | 3 | 4 | 12 |
| 4 | Player @ X triggers + variable events | Trigger/TEvent | 9 | 3 | 4 | 12 |
| 8 | Laser position tracking | LaserDraw | 15 | 3 | 3 | 9 |
| 8 | Jumpjet locomotor overrides | Jumpjet | 9 | 3 | 3 | 9 |
| 10 | NewSWType framework | SWType | 18 | 5 | 1 | 5 |

All three sketches assume the extension foundation (`yr/glue/yr_ext.hpp` for the
typed INI vocabulary, `yr_ext_map.hpp` for pointer-keyed state and
`yr_ext_registry.hpp` for named type lists) and the load pass after
`Rule->Initialize` described in `PHOBOS-PORT-PLAN.md` section 5.

### 1. AnimType drawing extensions (Anim, 18 hooks)

- **INI keys** (AnimType, `src/Ext/AnimType/Body.cpp:82-130`):
  `XDrawOffset`, `XDrawOffset.ApplyBracketWidth`, `XDrawOffset.InvertBracketShift`,
  `XDrawOffset.BracketAdjust`, `XDrawOffset.BracketAdjust.Buildings`,
  `YDrawOffset.*` (the same five), `Tiled.Interval`, `Tiled.AlignToCenter`,
  `CustomPalette`, `ExtraShadow`, `VisibleTo`, `VisibleTo.ConsiderInvokerAsOwner`,
  `RestrictVisibilityIfCloaked`, `Translucency`, `Translucency.Cloaked`,
  `HideIfNoOre.Threshold`, `TheaterPalette`.
- **Side-table state**: `AnimTypeExt` in an `Enumerable<AnimTypeExt>` indexed by
  the engine's AnimType array index (type data); `AnimExt` in an `ExtMap` only
  for the invoker and attached particle system (object state).
- **Fixup anchors** (`vendor/ra2-decomp/src/anim.cpp`): `AnimClass::Draw_It` at
  offsets `+0x38`, `+0x482` (draw offset), `+0xbb5` (shadow), `+0x61f`, `+0x642`
  (AltPalette), `+0x6c5`, `+0x9b4`, `+0x9c0`, `+0xa50` (tiled), `+0x3c1`
  (visibility), `+0x4e3` (translucency); `AnimClass::AI` at `+0xd5`, `+0x207`;
  `AnimClass::Middle` at `+0x1e1`; `AnimClass::Start` at `+0x11`;
  `AnimClass::Attach_To` at `+0xed`; `AnimClass::In_Which_Layer` at `+0x0`;
  `src/cell.cpp` `CellClass::Recalc_Attributes` at `+0x7c4`. These are direct
  source edits, not hooks.
- **Host fixture**: `yr_animdraw.hpp` with `tiled_interval(bounds_height, type_interval)`,
  `tiled_center_offset(align_to_center, height)`, and a keyframe lookup
  `translucency_at(frame, end, keyframes)`; `tests/yr_animdraw_test.cpp` checks
  the interval override, the centre/edge offset and the keyframe interpolation
  (including `<none>` and frame >= end).
- **Integrated** = the keys load into the registry and `Draw_It` consumes them at
  every anchor above; **validated** = an anim with a draw offset and
  `Tiled.AlignToCenter` renders correctly in a skirmish on device.

### 2. Weapon-driven EBolt visuals (EBolt, 21 hooks)

- **INI keys** (WeaponType, `src/Ext/WeaponType/Body.cpp:92-102,131-132`):
  `Bolt.Color1..3`, `Bolt.Disable1..3`, `Bolt.ParticleSystem`, `Bolt.Arcs`,
  `Bolt.Duration`, `Bolt.FollowFLH`, `EBoltZAdjust`,
  `EBoltZAdjust.ClampInitialDepthForBuilding`.
- **Side-table state**: `EBoltExt { Color[3], Disable[3], Arcs, BurstIndex }`
  keyed by `EBolt*`; the owning `TechnoClass` keeps a vector of its live bolts so
  `Bolt.FollowFLH` can re-read the muzzle each frame.
- **Fixup anchors**: `src/ebolt.cpp` `EBolt::Draw_Bolt` (`0x4C1F33`, `0x4C20BC`,
  `0x4C24C3`, `0x4C25D0`, `0x4C26D5`), `FUN_004C2830` (`0x4C285D`, `0x4C299F`),
  `EBolt::SetOwner` (`0x4C2BD0`), `EBolt::~EBolt` (`0x4C2951`);
  `src/techno.cpp` `CreateEBolt` (`0x6FD494`, `0x6FD4E4`, `0x6FD4ED`, `0x6FD55F`)
  and `FireEBolt` (`0x6FD5D6`).
- **Host fixture**: `yr_ebolt.hpp` resolving the three colours from
  (disable, override, default palette index), the arc count and the lifetime
  `1 << (clamp(duration, 1, 31) - 1)`; `tests/yr_ebolt_test.cpp`.
- **Integrated** = the bolt draws the weapon's colours and arc count and follows
  its owner; **validated** = an electric weapon with custom colours in a
  skirmish on device.

### 3. Multi-type radiation fields (RadSite, 19 hooks)

- **INI keys** (`[RadTypes]`, `src/New/Type/RadTypeClass.cpp:25-40`):
  `RadDurationMultiple`, `RadApplicationDelay`, `RadApplicationDelay.Building`,
  `RadBuildingDamageMaxCount`, `RadLevelMax`, `RadLevelDelay`, `RadLightDelay`,
  `RadLevelFactor`, `RadLightFactor`, `RadTintFactor`, `RadColor`,
  `RadSiteWarhead`, `RadSiteWarhead.Detonate`, `RadSiteWarhead.Detonate.Full`,
  `RadHasOwner`, `RadHasInvoker`; WeaponType `RadType`; global
  `UseGlobalRadApplicationDelay`.
- **Side-table state**: `RadSiteExt { Type, RadHouse, RadInvoker, Weapon, LightDirty }`
  keyed by `RadSite*`; `CellExt { RadSites, RadLevels }` keyed by `CellClass*`;
  the per-house and per-techno flags the damage path needs.
- **Fixup anchors**: `src/ramfile.cpp` `RadSiteClass::AI` (`0x65B843`,
  `0x65B8B9`), `Deactivate` (`0x65BB67`, `0x65BC6E`), `Radiate` (`0x65BAC1`),
  `DecreaseRadiation` (`0x65BE01`), `~RadSiteClass` (`0x65B2F4`);
  `src/foot.cpp` `FootClass::AI` (`0x4DA554`, `0x4DA59F`); `src/building.cpp`
  `BuildingClass::AI` (`0x43FB23`); `src/bullet.cpp` `BulletClass::Detonate`
  (`0x469150`) and `ApplyRadiationToCell` (`0x46ADE0`); `src/infantry.cpp`
  `Update_Deployed_Attack` (`0x5213B4`, `0x521478`).
- **Host fixture**: `tests/yr_radsite_test.cpp` (delivered) covers the falloff,
  the three update phases with a single truncation, per-type caps, the damage
  grouping/ordering and the zero-limit and out-of-range edges.
- **Integrated** = the RadSite AI updates the per-cell table and foot/building
  damage reads it through the RadType warhead; **validated** = a custom RadType
  warhead in a skirmish on device, A/B against the stock radiation.

## Delivered implementation

Of the three, #3 is the one whose core is a pure model that can be delivered in
files this agent owns without touching a shared seam or manifest, so that is
what is implemented here:

- `yr/glue/yr_radsite.hpp` - the multi-type radiation field model: lepton reach,
  falloff, the Radiate/Deactivate/Decrease step formulas (one truncation, as in
  Phobos), per-type level application, and the damage distribution (grouping,
  level ordering, per-type cap).
- `tests/yr_radsite_test.cpp` - 36 host checks.

Run (Windows, UCrt64 g++):

```
g++ -std=c++17 -Wall -Wextra -o yr_radsite_test.exe tests/yr_radsite_test.cpp
./yr_radsite_test.exe
```

Output:

```
radsite: all checks passed
TEST_EXIT=0
```

No warnings with `-Wall -Wextra`. This is a host-tested model only: it is not
wired into the engine, so it is `implemented`/host-`tested` in the tracker's
sense, not `integrated` and not `validated`.

## Integration requirements

1. **Engine wiring** - each sketch needs `yr/fixups.json` rows at the anchors
   above (a shared manifest this agent does not own), or the equivalent edits in
   `yr/glue/*.cpp` where the seam already owns the function.
2. **Type registries** - the new `[RadTypes]`, EBolt and AnimType keys must be
   read at the post-`Rule->Initialize` load pass and stored by engine type
   index, not on the saved classes (`tools/original_layouts.py` rejects extra
   members).
3. **Lifecycle and saves** - the side tables need CTOR/DTOR/limbo hooks and a
   save chunk; `PHOBOS-HOOK-STATUS.md`'s feature matrix already records that
   extension state is not saved today.
4. **CI registration** - `.github/workflows/android.yml` lists the host tests
   by name; `yr_radsite_test` must be added there (a manifest edit outside this
   task).
5. **Device validation** - none of this can be `validated` without a run on the
   Android device with the benchmark harness.

## Blockers and limits of this triage

- The classification is per hook, not per feature: a hook can be a bug fix
  inside a feature that is otherwise new (e.g. the AltPalette colour fix inside
  the Anim drawing extensions).
- Several (a) hooks are only supporting code for a feature (extension
  allocation, save/load, pointer invalidation); they are marked (a) but they
  deliver no player-visible behaviour on their own.
- The Ares-side patches are (d) for this port, but in a build that still used
  Ares they would be active; the port does not.
- Only the hooks' own code was read. A Phobos feature that spans modules outside
  this agent's scope (e.g. `Ext/Techno` helpers used by `Ext/Anim`) is described
  by what its call site does, not audited end to end.
