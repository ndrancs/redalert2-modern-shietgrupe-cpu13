# Batch 2 plan: Anim extensions, LaserTrail, shield/AttachEffect visuals

Status: researched (read-only) on 2026-12-18 against Phobos
`6878a4949cc54e19cf998b7b7656091779485d0f`; **nothing implemented yet**.
This file is the spec for the next implementation session so the research is
not repeated.

Progress since: LaserTrail first cut (CI-green `2f1f19e`), AttachEffect
`Animation=` (CI-green `38ae74b`), shield `HitAnim`/`BreakAnim` one-shot
anims (`851c06d`, awaiting CI). Still open here: the shield pip bar, the
rest of the Anim/AnimType extensions, and the AttachEffect idle/damaged
anim variants.

## 1. Phobos sources and the INI surface

### Anim / AnimType (`src/Ext/Anim`, `src/Ext/AnimType`)
- `Anim/Body.cpp`, `Anim/Body.h`, `Anim/Hooks.cpp`,
  `Anim/Hooks.AnimCreateUnit.cpp`, `AnimType/Body.cpp`, `AnimType/Body.h`.
- AnimType keys: `CustomPalette`, `XDrawOffset` (+
  `.ApplyBracketWidth/.InvertBracketShift/.BracketAdjust[.Buildings]`),
  `YDrawOffset` (+ same suffixes), `HideIfNoOre.Threshold`,
  `Layer.UseObjectLayer`, `AttachedAnimPosition`, `Weapon`, `Damage.Delay`,
  `Damage.DealtByInvoker`, `Damage.ApplyOncePerLoop`,
  `Damage.ApplyFirepowerMult`, `ExplodeOnWater`, `Warhead.Detonate`,
  `WakeAnim`, `SplashAnims[.PickRandom]`, `AttachedSystem`,
  `AltPalette.ApplyLighting`, `AltPalette.UseInvokerFallback`,
  `MakeInfantryOwner`, `ExtraShadow`, `DetachedReport`,
  `VisibleTo[.ConsiderInvokerAsOwner]`, `RestrictVisibilityIfCloaked`,
  `DetachOnCloak`, `Translucency[.Cloaked]`,
  `ConstrainFireAnimsToCellSpots`, `FireAnimDisallowedLandTypes`,
  `AttachFireAnimsToParent`, `SmallFire*/LargeFire*`,
  `Crater.DestroyTiberium`, `TheaterPalette`, `Tiled.Interval`,
  `Tiled.AlignToCenter`, `CreateUnit`.

### LaserTrail (`src/New/Entity/LaserTrailClass.*`, `src/New/Type/LaserTrailTypeClass.*`)
- Type keys: `DrawType`, `IsHouseColor`, `Color`, `Thickness`,
  `IsAlternateColor`, `Bolt.Color[n]`, `Bolt.Disable[n]`, `Bolt.Arcs`,
  `Bolt.ZAdjust`, `Beam.Color`, `Beam.Amplitude`, `FadeDuration`,
  `SegmentLength`, `IgnoreVertical`, `IsIntense`,
  `CloakVisible[.DetectedOnly]`, `DropPodOnly`, `IsHideable`.
- Attach keys: TechnoType ArtINI `LaserTrail.Types`
  (`Ext/TechnoType/Body.cpp:97`), `LaserTrail%d.Type`,
  `LaserTrail%d.FLH`, `LaserTrail%d.IsOnTurret` (`:1320-1338`).

### Shield visuals (`src/New/Entity/ShieldClass.cpp`, `src/New/Type/ShieldTypeClass.cpp`)
- `DrawShieldBar_Building` (:1127), `DrawShieldBar_Other` (:1171),
  `DrawShieldBar_Pip` (:1213), `DrawShieldBar_PipAmount` (:1235),
  `WeaponNullifyAnim` (:359), `BreakShield` (:836), `CreateAnim` (:1041),
  `UpdateIdleAnim` (:1076).
- Shield type keys: `Strength`, `InitialStrength`, `ConditionYellow/Red`,
  `Armor`, `InheritArmorFromTechno`, `InheritArmor.Allowed/Disallowed`,
  `ApplyArmorMult`, `Powered`, `Respawn[.Anim/.Weapon/.Rate/.RestartInCombat*]`,
  `SelfHealing*`, `AbsorbOverDamage`, `BracketDelta`,
  `ReceivedDamage.*`, `IdleAnim[.OfflineAction/.TemporalAction]`,
  `IdleAnimDamaged`, `BreakAnim`, `HitAnim`,
  `HitFlash[.FixedSize/.Red/.Green/.Blue/.Black]`, `Pips`, `Pips.Building`,
  `Pips.Background`, `Pips.HideIfNoStrength`.
- Warhead keys: `Shield.BreakAnim`, `Shield.HitAnim`, `Shield.SkipHitAnim`,
  `Shield.HitFlash`, `Shield.BreakWeapon`
  (`Ext/WarheadType/Body.cpp:275-290`).

### AttachEffect animations (`src/New/Type/AttachEffectTypeClass.cpp`)
- `Animation`, `CumulativeAnimations`, `CumulativeAnimations.RestartOnChange`,
  `CumulativeAnimations.CountIncrement`; the entity side in
  `AttachEffectClass.cpp` (anim create/change/remove, :461-1174) and
  `Ext/Techno/Body.Update.cpp` (:975, :1085, :1141).

## 2. What our port has

- AttachEffect model and registry (`yr/glue/yr_attacheffect.hpp`,
  `yr_ext_registry.hpp`), warhead attach/remove, save persistence.
- Shield model (`yr/glue/yr_shield.hpp`), `[ShieldTypes]`, damage
  interception in `TechnoClass::Take_Damage`, warhead Break/Penetrate,
  persistence.
- Nothing for: LaserTrail (entirely absent), shield pips/hit/break/idle
  anims, AttachEffect `Animation`/`CumulativeAnimations`, and every
  `src/Ext/Anim`/`AnimType` extension.

## 3. Engine anchors (`vendor/ra2-decomp/src`)

- Anim: `anim.cpp` `AnimClass::AI` (0x00423AC0), `Draw_It` (0x00422CA0),
  `Attach_To` (0x00424B50), `In_Which_Layer` (0x00424CB0), `Start`
  (0x00424CE0), `Middle` (0x00424F00), `Limbo` (0x00425530), `Bounce_AI`
  (0x00423930); type reads in `animtype.cpp` (ctor area 0x00427530; the
  decomp has no `LoadFromINI`).
- LaserTrail: `techno.cpp` `TechnoClass::AI` (existing seam 0x006F9E50),
  `CreateLaser`; `foot.cpp` `FootClass::Unlimbo` (0x004D7170); `laser.cpp`
  `LaserDrawClass::AI`/`Draw_All`/`Draw_It`.
- Shield pips: `techno.cpp` `TechnoClass::Draw_Pips` (0x00709A90), called
  from `Draw_Health_Bar` (0x006F60C0). Hit/break anims: `Take_Damage`
  (0x00701900) and `ObjectClass::Take_Damage` (0x005F5390).
- AttachEffect anims: `TechnoClass::AI` (0x006F9E50), the Anim anchors
  above, `ObjectClass::AnimPointerExpired`.

## 4. Ares rows on those anchors (must not collide)

From `E:\Temp\ra2yr-ares-2bbe99d\fixups.json`:
- `src/anim.cpp` (~722-5891): include; `CustomPalette` in Draw; AlphaImage
  update; `TrailerSeperation`; MakeInfantry; draw details; bounce damage;
  `Damage.Delay`/`Weapon`; `SpawnsParticle`; Flamer/Scorch; Tiberium
  chain-reaction - touching `AnimClass::{Draw_It, AI, Start, Middle,
  Bounce_AI}`.
- `src/laser.cpp` (5506, 5746): include; in-house-colour draw details in
  `LaserDrawClass::Draw_It`.
- `src/techno.cpp` (4817): `Draw_Pips` skipped for a killed driver in
  `Draw_Health_Bar`; (991, 1003): AttachEffect anim-pointer invalidation
  and `TechnoClass_GetROF_AttachEffect`.
- `src/animtype.cpp` (704, 710): include; anim palette dropped with the
  type.

Every new fixup must be pinned in `yr/ext_overlap.json` if it owns one of
these rows, and `check_fixup_overlap` must pass against the pinned tree.

## 5. Shield pips - anchor notes (read-only check, 2026-12-18)

- The shield bar is drawn from `TechnoClass::Draw_Health_Bar` (not
  `Draw_Pips`): Phobos hooks 0x6F65D1 (buildings, the engine's `length` in EBX)
  and 0x6F683C (units; `length` is 8 for infantry, 17 otherwise). Ares has rows
  in both `Draw_Health_Bar` (row 4817) and `Draw_Pips`, so the seam location
  must be checked against the pinned rows before choosing it.
- Phobos's `DrawShieldBar_*` draw `PIPS.SHP` with `DSurface::Temp->DrawSHP`,
  choosing the frame per condition threshold (`Pips` is a Vector3D of frames,
  with building/empty frames and rules-global fallbacks), and place the bar at
  the building select-bracket top or beside the unit health bar.
- Our engine already exposes `LogicalSurface`, `NormalDrawer`, the type's
  `PipShapes`/`Pip2Shapes`, `Draw_Shape`, `House->RemapColorRGB` and
  `DSurface::Build_Hicolor_Pixel`; `DSurface::Temp` exists too.
- Host side already stores the shield's current points, type and max; it needs
  the pip fields (`Pips`, `Pips.Building`, `Pips.Building.Empty`,
  `Pips.Background`, `Pips.HideIfNoStrength`, `BracketDelta`,
  `ConditionYellow/Red`) and one query returning total/filled/frame/empty
  frame/delta.

