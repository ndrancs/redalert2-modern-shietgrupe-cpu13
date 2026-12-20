# Weapon / Warhead / Bullet / EBolt subsystem

Subsystem owner: parallel agent "phobos-weapon" (worktree `phobos-weapon`).
Sources audited:

- Upstream: `.reference/Phobos` at pin `6878a49` (`src/Ext/WeaponType`,
  `src/Ext/WarheadType`, `src/Ext/BulletType`, `src/Ext/Bullet`,
  `src/Ext/EBolt`, `src/Misc/Hooks.LaserDraw.cpp`).
- Engine: `vendor/ra2-decomp` (reconstructed YR source).
- Ares reference (never merge, BSD-4-Clause): `E:\Temp\ra2yr-ares-2bbe99d`.
- Our layers: `yr/glue`, `port/include/ra2port`, `port/src`, `phobos/*.json`.

Status vocabulary (same as `phobos/feature-status.json`):

- **integrated** - wired into the engine through a seam/fixup and compiled in CI.
- **implemented** - behaviour exists in the port, possibly at a different seam
  than upstream's hook address.
- **host_tested** - the data model and its pure decisions are implemented and
  covered by a host test, but no engine seam consumes them yet.
- **gameplay_validated** - only a P5 physical-device run may claim this; none
  of this subsystem is there.
- **unsupported** - with the reason (x86-only hook, needs an unreconstructed
  engine function, duplicate of inherited Ares/engine behaviour, ...).

## 1. Upstream inventory

| Area | Files | Bytes | Hook sites (hooks.json) |
|---|---|---:|---:|
| `Ext/WeaponType` | Body.cpp/h, Hooks.cpp, Hooks.Bomb.cpp, Hooks.DiskLaserRadius.cpp | ~38k | 13 |
| `Ext/WarheadType` | Body.cpp/h, Detonate.cpp, Hooks.cpp | ~119k | 41 |
| `Ext/BulletType` | Body.cpp/h | ~16k | 3 |
| `Ext/Bullet` | Body, Hooks, Hooks.DetonateLogics, Hooks.Obstacles, Trajectories/* | ~200k | 64 |
| `Ext/EBolt` | Body.cpp/h, Hooks.cpp | ~9k | 21 |
| `Misc/Hooks.LaserDraw.cpp` | - | 12k | 15 |
| **total** | | | **155 of 2,099** |

The engine anchors these hook onto:

| Anchor | Location |
|---|---|
| `WeaponTypeClass::Read_INI` | `vendor/ra2-decomp/src/weapon.cpp:150` |
| `WeaponTypeClass::Init_Max_Speed` (gravity) | `src/weapon.cpp:237` |
| `WeaponTypeClass::Allowed_Threats` | `src/weapon.cpp:263` |
| `WeaponTypeClass::Get_Speed` | `src/weapon.cpp:386` |
| `WarheadTypeClass::Read_INI` | `src/warhead.cpp:157` |
| `BulletTypeClass::Read_INI` | `src/bullettype.cpp:135` |
| `BulletClass::Detonate` | `src/bullet.cpp:910` (calls `MapClass::DamageArea` at 1034) |
| `MapClass::DamageArea` | declared `include/map.h:67` - **no reconstructed body** |
| `EBolt::EBolt` / `~EBolt` | `src/ebolt.cpp:64` / `278` |
| `EBolt::Draw_Bolt` / `Draw` / `Fire` / `SetOwner` | `src/ebolt.cpp:108` / `205` / `249` / `269` |
| `LaserDrawClass::Draw_All` / `Draw_It` | `src/laser.cpp:130` / `138` |
| `DiskLaserClass::Fire` / `AI` / `DrawCoords` | `src/disklaser.cpp:78` / `115` / `58` |
| `TechnoClass::Fire_At` / DiskLaser creation | `src/techno.cpp:3520` / `3646` |

## 2. WeaponType capability matrix

Upstream fields are in `src/Ext/WeaponType/Body.h`; keys are read in
`Body.cpp:79-238`.

### 2.1 Laser / beam / bolt drawing

| Keys | Status | Where / why |
|---|---|---|
| `LaserThickness`, `IsSingleColor` | **integrated** | `yr_weapon.hpp` model; `YR_Ext_Laser_Created` owns Ares row 280 (`yr/ext_overlap.json`) |
| `Beam.Color`, `Beam.Duration`, `Beam.Amplitude`, `Beam.IsHouseColor` | **host_tested** | parsed into `BeamData`; the beam colour-falloff rewrite (`Hooks.LaserDraw.cpp` `LaserDrawClass_DrawInHouseColor_BetterDrawing`) is not ported |
| `LaserZAdjust`, `LaserPositionUpdate`, `LaserPositionUpdate.StopOnFirerConvert` | **host_tested** | parsed; needs a `TechnoClass::LaserZap` seam (`0x6FD210/0x6FD3FD/0x6FD446`) |
| `EBoltZAdjust`, `EBoltZAdjust.ClampInitialDepthForBuilding` | **host_tested** | parsed; needs the `TechnoClass::FireEBolt` z-adjust seam (`0x6FD4E4/0x6FD4ED`) |
| `DiskLaser.Radius` | **integrated** | updates the engine's 16-point `DrawCoords` table from the active weapon at the start of `DiskLaserClass::AI`; default remains 240 |
| `VisualScatter` | **host_tested** | parsed flag; needs the bullet draw seam |

### 2.2 Bolt (EBolt) keys - see also section 5

| Keys | Status | Where / why |
|---|---|---|
| `Bolt.Color1-3`, `Bolt.Disable1-3`, `Bolt.Arcs` | **integrated** | `yr_ebolt.hpp`; `YR_Ext_EBolt_Draw` owns Ares row 199, `YR_Ext_EBolt_Created` rows 195/200 |
| `Bolt.Duration` | **integrated** | the existing shared EBolt create seam applies `ebolt_lifetime()` to `EBolt::Lifetime`; host CI verification pending |
| `Bolt.FollowFLH` | **host_tested** | parsed; needs the `EBolt::SetOwner`/FLH seam (`src/ebolt.cpp:269`) |
| `Bolt.ParticleSystem` | **host_tested** | name parsed; needs the `EBolt::Fire` particle seam (`src/ebolt.cpp:249`) |

### 2.3 Firing sequence

| Keys | Status | Where / why |
|---|---|---|
| `Burst.Delays` | **integrated** | `burst_delay()`; `TechnoClass_RearmDelay_BurstDelays` seam |
| `Burst.FireWithinSequence`, `Burst.NoDelay`, `FireOnce.ResetSequence`, `TurretRecoil.Suppress` | **host_tested** | parsed flags; firing code is in `Ext/Techno/Hooks.Firing.cpp`, outside this subsystem's seam set |
| `ChargeTurret.Delays` | **host_tested** | parsed + `charge_turret_delay()`; needs the charge-turret firing seam |
| `ROF.RandomDelay` | **host_tested** | weapon override and CombatDamage default replace the engine's random component at `TechnoClass::Rearm_Delay`; host and Ares+Phobos CI passed |
| `OmniFire.TurnToTarget` | **integrated** | feature matrix; turretless/non-spinning/non-moving units only |

### 2.4 Target filters and range

| Keys | Status | Where / why |
|---|---|---|
| `CanTarget`, `CanTargetHouses`, `CanTarget.MinHealth`, `CanTarget.MaxHealth`, `CanTargetVeterancy`, `CanTarget.IronCurtained`, `AutoTarget.IronCurtained`, `CanTarget.DriverKilled` | **host_tested** | `CanTargetFilter` + `can_target()`; needs the `TechnoClass::SelectWeapon` seam |
| `KeepRange`, `KeepRange.AllowAI`, `KeepRange.AllowPlayer`, `KeepRange.EarlyStopFrame` | **host_tested** | `keep_range_distance()`; needs `TechnoClass::InRange` (`0x6F7248`) |
| `ExtraRange.TargetMoving`, `ExtraRange.FirerMoving`, `ExtraRange.Prefiring`, `ExtraRange.Prefiring.IncludeBurst` | **host_tested** | read from `[General]`, `extra_range()`; same `InRange` seam |
| `AttackFriendlies`, `AttackCursorOnFriendlies`, `AttackNoThreatBuildings`, `CylinderRangefinding`, `AreaFire.Target` | **host_tested** | parsed; needs selection/cursor seams |
| `ProjectileRange`, `ProjectileRange.ApplyModifiers` | **host_tested** | parsed; needs the projectile-range seam |

### 2.5 Strafing, Ivan bombs, feedback, ambience, delayed fire

| Keys | Status | Where / why |
|---|---|---|
| `Strafing`, `Strafing.Shots`, `Strafing.SimulateBurst`, `Strafing.UseAmmoPerShot`, `Strafing.TargetCell`, `Strafing.EndDelay` | **host_tested** | `StrafeData`; needs `AircraftClass` strafe seams |
| `IvanBomb.Visibility` | **host_tested** | house mask parsed; needs `BombListClass::AI` (`0x438D44`) + `BombClass` side table |
| `FeedbackWeapon` | **host_tested** | name parsed; needs the feedback-weapon firing seam |
| `AmbientDamage.Warhead`, `AmbientDamage.IgnoreTarget` | **host_tested** | parsed; needs the ambient-damage seam |
| `DelayedFire.*` (11 keys) | **unsupported** | every hook is in firing code owned by the Techno subsystem; the model does not parse them yet |
| `Abductor.ChangeOwner.*`, `Anim.Update`, `KickOutPassengers` | **unsupported** | firing/anim seams outside this subsystem |

### 2.6 AttachEffect gating on the weapon

| Keys | Status | Where / why |
|---|---|---|
| `AttachEffect.RequiredTypes`, `DisallowedTypes`, `RequiredGroups`, `DisallowedGroups`, `RequiredMinCounts`, `RequiredMaxCounts`, `Required.Any`, `Required.Houses`, `DisallowedMinCounts`, `DisallowedMaxCounts`, `Disallowed.Any`, `Disallowed.Houses`, `CheckOnFirer`, `IgnoreFromSameSource`, `SameSourceOnly` | **unsupported** | needs the AttachEffect query API (`TechnoExt::HasAttachedEffects`) and the `SelectWeapon` seam; the basic `AttachEffect.AttachTypes/RemoveTypes/RemoveGroups` on warheads is already wired |

### 2.7 WeaponType hooks (13)

| Address | Symbol | Status |
|---|---|---|
| `0x771EE9` | `WeaponTypeClass_CTOR` | **implemented** (host side table, no engine layout change) |
| `0x77311D` | `WeaponTypeClass_SDDTOR` | **implemented** (side table erase) |
| `0x7729B0`, `0x7729C7` | `WeaponTypeClass_LoadFromINI` | **implemented** (post-load cache pass; no Read_INI row edited) |
| `0x772A0A` | `WeaponTypeClass_SetSpeed_ApplyGravity` | **integrated** (BulletType `Gravity`, floater half) |
| `0x773087` | `WeaponTypeClass_GetSpeed_ApplyGravity` | **integrated** (same bridge) |
| `0x772AA2` | `WeaponTypeClass_AllowedThreats_AAOnly` | **integrated** (`AAOnly` returns `THREAT_AIR`) |
| `0x469363` | `BulletClass_DetonateAt_PlantIvanBombs` | **unsupported** |
| `0x4393F2` | `BombClass_SDDTOR` | **unsupported** |
| `0x438D44` | `BombListClass_AI_Visibility` | **unsupported** |
| `0x4A757B` | `DiskLaser_Circle` | **integrated** (updates `DiskLaserClass::DrawCoords` from the active weapon in `DiskLaserClass::AI`) |

## 3. WarheadType capability matrix

227 INI keys (`src/Ext/WarheadType/Body.cpp:...`), 41 hook sites.

### 3.1 Versus and targeting (inherited + ours)

| Keys | Status | Where / why |
|---|---|---|
| `Versus.<armor>` for every armor name (engine + custom) | **integrated** | `yr_warhead.hpp`; one accessor owns Ares rows 32, 33, 37, 38; flags own 34, 35, 36 (`yr/ext_overlap.json`) |
| `AffectsEnemies`, `AffectsOwner` | **host_tested** | applied in the damage seam (`yr_ext_engine.cpp`) |
| `AffectsAir`, `AffectsGround`, `CellSpread.Cylinder` | **host_tested** | parsed; `affects_height()`; needs the `MapClass::DamageArea` seam |
| `AffectsBelowPercent`, `AffectsAbovePercent`, `AffectsVeterancy`, `AffectsNeutral`, `AffectsInvokerOnly`, `AffectsInvokerOnly.Reverse`, `AffectsInvokerOnly.IgnoreInvokerState`, `AirstrikeTargets` | **unsupported** | needs the damage-area targeting seam |

### 3.2 Critical hits

| Keys | Status | Where / why |
|---|---|---|
| `Crit.Chance`, `Crit.ExtraDamage`, `Crit.Affects` | **host_tested** | deterministic lazy roll in the damage seam, RTTI filtering |
| `Crit.AffectsAbovePercent`, `Crit.AffectsBelowPercent` | **host_tested** | `crit_health_allowed()`; engine check is at the crit seam |
| `Crit.Warhead`, `Crit.Warhead.FullDetonation`, `Crit.ApplyChancePerTarget`, `Crit.ExtraDamage.ApplyFirepowerMult`, `Crit.AffectsTarget`, `Crit.AffectsHouse`, `Crit.AnimList`, `Crit.AnimList.PickRandom`, `Crit.AnimList.CreateAll`, `Crit.ActiveChanceAnims`, `Crit.AnimOnAffectedTargets`, `Crit.SuppressWhenIntercepted` | **unsupported** | the crit is currently a damage bonus; the extra-warhead/anim half needs `WarheadTypeClass::Detonate` (`warhead.cpp` has only `Read_INI`) |

### 3.3 Shields

| Keys | Status | Where / why |
|---|---|---|
| `Shield.Penetrate`, `Shield.Break` | **host_tested** | shield seam (`yr_shield.hpp`) |
| `Shield.BreakAnim`, `Shield.HitAnim`, `Shield.SkipHitAnim`, `Shield.HitFlash`, `Shield.BreakWeapon` | **partially** | HitAnim/BreakAnim wired per `feature-status.json`; SkipHitAnim/HitFlash/BreakWeapon not |
| `Shield.AbsorbPercent`, `PassPercent`, `ReceivedDamage.{Minimum,Maximum,MinMultiplier,MaxMultiplier}` | **partially** | Absorb/Pass wired; ReceivedDamage not |
| `Shield.Respawn.*` (8), `Shield.SelfHealing.*` (6), `Shield.AttachTypes`, `RemoveTypes`, `ReplaceOnly`, `RemoveAll`, `ReplaceNonRespawning`, `InheritStateOnReplace`, `MinimumReplaceDelay`, `AffectTypes`, `Penetrate.Types`, `Break.Types`, `Respawn.Types`, `SelfHealing.Types` | **unsupported** | needs the full multi-shield entity; only one shield per techno exists today |

### 3.4 Detonation, damage and animations

| Keys | Status | Where / why |
|---|---|---|
| `Nonprovocative` | **host_tested** | applied in the damage seam |
| `TransactMoney`, `TransactMoney.Display`, `.Display.Houses`, `.Display.AtFirer`, `.Display.Offset` | **partially** | the money transfer is wired; the display is not |
| `SplashList`, `SplashList.PickRandom`, `.CreateAll`, `.CreationInterval`, `.ScatterMin`, `.ScatterMax`; `AnimList.PickRandom`, `.CreateAll`, `.CreationInterval`, `.ScatterMin`, `.ScatterMax`; `CreateAnimsOnZeroDamage` | **host_tested** | parsed; `splash_anim_index()`; needs the `WarheadTypeClass::AnimList` seam (`0x48A551/0x48A5B3/0x48A5BD`) |
| `AllowDamageOnSelf`, `MergeBuildingDamage`, `Conventional.IgnoreUnits`, `ApplyModifiersOnNegativeDamage`, `PenetratesIronCurtain`, `PenetratesForceShield`, `Rocker.AmplitudeMultiplier`, `Rocker.AmplitudeOverride`, `Temporal.ApplyVersus`, `Temporal.ApplyMultiplier` | **host_tested** | parsed; each needs its DamageArea/ReceiveDamage hook |
| `RemoveDisguise`, `RemoveMindControl`, `RemoveMindControl.Silent`, `RemoveParasite`, `RemoveParasite.Allow`, `RemoveParasite.Disallow`, `DecloakDamagedTargets` | **host_tested** | parsed; needs the damage seam extensions |
| `ReturnWarhead`, `ReturnWarhead.Damage`, `.Chance`, `.ApplyChancePerTarget`, `.FullDetonation`, `.AffectsTarget`, `.AffectsHouse` | **host_tested** | parsed; needs Detonate's return pass |
| `DamageOwnerMultiplier`, `DamageAlliesMultiplier`, `DamageEnemiesMultiplier` (+ `.Berzerk`), `DamageSourceHealthMultiplier`, `DamageTargetHealthMultiplier` | **host_tested** | parsed; `house_damage_multiplier()`; needs the damage seam |
| `DetonateOnAllMapObjects`, `DetonateOnAllMapObjects.Full`, `.RequireVerses`, `.AffectsTarget`, `.AffectsHouse`, `.AffectTypes`, `.IgnoreTypes` | **unsupported** | needs the full map-object walk at Detonate |
| `LaunchSW`, `LaunchSW.RealLaunch`, `.IgnoreInhibitors`, `.IgnoreDesignators`, `.DisplayMoney`, `.DisplayMoney.Houses`, `.DisplayMoney.Offset` | **unsupported** | superweapon launch from a warhead |
| `MindControl.Anim`, `MindControl.ThreatDelay`, `Parasite.ParticleSystem`, `.DisableParticleSystem`, `.CullingTarget`, `.GrappleAnim`, `Jumpjet*` (9), `CombatLight*` (4), `CLIsBlack`, `Particle.AlphaImageIsLightFlash` | **unsupported** | other subsystems' engine paths |
| `BuildingSell`, `.IgnoreUnsellable`, `BuildingUndeploy`, `.Leave`, `CombatAlert.Suppress`, `CanKill`, `KillWeapon*` (9), `ElectricAssaultLevel`, `UnlimboDetonate*` (4), `ChangeOwner*` (3), `ReverseEngineer`, `AffectsUnderground`, `PlayAnimUnderground`, `PlayAnimAboveSurface`, `AnimZAdjust`, `ApplyPerTargetEffectsOnDetonate`, `PenetratesTransport.*` (6), `Taunt`, `Psychedelic.StackingMode`, `PreventCrewEscape`, `PreventPassengerEscape`, `PreventOccupantEscape`, `Ammo`, `IvanBomb.Detonate*` (6), `InflictLocomotor`, `RemoveInflictedLocomotor`, `EffectsRequireVerses`, `Malicious`, `Flash.Duration`, `Damage.Deployed`, `PreventScatter`, `SpawnsCrate.Type`, `SpawnsCrate.Weight`, `DebrisAnims`, `Debris.Conventional`, `DebrisTypes.Limit`, `DebrisMinimums`, `NotHuman.DeathSequence`, `SuppressRevengeWeapons*`, `SuppressReflectDamage*`, `ShakeIsLocal` | **unsupported** | each needs an engine seam in a subsystem not yet reconstructed; listed for completeness |

### 3.5 WarheadType hooks (41)

| Address group | Symbols | Status |
|---|---|---|
| `0x75D1A9`, `0x75E5C8`, `0x75DEA0` | CTOR / SDDTOR / LoadFromINI | **implemented** (side table + post-load cache) |
| `0x46920B` | `BulletClass_Detonate` | **partially** (ExtraWarheads at Detonate's end; the full `WarheadTypeExt::Detonate` is not ported) |
| `0x4696CE` | `Detonate_ImbueLocomotor` | **unsupported** |
| `0x489286` | `MapClass_DamageArea` | **unsupported** (`MapClass::DamageArea` body is not reconstructed) |
| `0x489430`, `0x4894C1`, `0x48979C`, `0x4897C3`, `0x48985A`, `0x4898BF` | Cylinder 1-6 | **unsupported** (CellSpread.Cylinder parsed) |
| `0x489416`, `0x489710` | CheckHeight 1-2 | **unsupported** (AffectsAir/Ground parsed) |
| `0x48A551` | `WarheadTypeClass_AnimList_SplashList` | **unsupported** (SplashList model ready) |
| `0x48A5BD`, `0x48A5B3`, `0x48A4F3` | SelectDamageAnimation PickRandom / CritAnim / NegativeZeroDamage | **unsupported** |
| `0x4896EC`, `0x44224F` | DamageSelf | **unsupported** (AllowDamageOnSelf parsed) |
| `0x6FDDCA`, `0x70BC6F` | Fire_Suicide / KillFlipped | **unsupported** |
| `0x4891AF`, `0x48922D` | NegativeDamageModifiers 1-2 | **unsupported** (ApplyModifiersOnNegativeDamage parsed) |
| `0x701A54`, `0x489968` | PenetratesIronCurtain | **unsupported** (key parsed) |
| `0x489B49` | MapClass_DamageArea_Rocker | **unsupported** (Rocker keys parsed) |
| `0x4899DA`, `0x489A1B` | MergeBuildingDamage | **unsupported** (key parsed) |
| `0x708B0B`, `0x5F57CF`, `0x7027E6`, `0x4D7493`, `0x7384BD`, `0x442290`, `0x442956` | Nonprovocative sites | **implemented at a different seam** (damage seam, not these addresses) |
| `0x4D73DE` | RemoveParasite | **unsupported** (keys parsed) |
| `0x6FE562`, `0x6FF7FF` | Fire_SetContext / UnlimboDetonate | **unsupported** |
| `0x48DC90` | UnselectAll_ClearLimboLaunchers | **unsupported** |
| `0x701D6B` | ReceiveDamage_Psychedelic | **unsupported** |

## 4. BulletType / Bullet capability matrix

### 4.1 BulletType (3 hooks)

| Keys | Status | Where / why |
|---|---|---|
| `Armor`, `AAOnly`, `Gravity`, `Vertical.AircraftFix`, `VerticalInitialFacing`, `Interceptable`, `Interceptable.DeleteOnIntercept`, `Interceptable.WeaponOverride` | **host_tested** | `yr_bullet.hpp` (`adjusted_gravity`); `AAOnly` and `Gravity` are wired into `WeaponTypeClass::SetSpeed/GetSpeed` and `Allowed_Threats` |
| `SubjectToLand`, `SubjectToLand.Detonate`, `SubjectToWater`, `SubjectToWater.Detonate`, `SubjectToGround` | **host_tested** | `subject_to_terrain()`; needs the bullet detonation seam |
| `ClusterScatter.Min/Max` | **integrated** | `YR_Ext_Bullet_Cluster_Scatter` supplies the configured inclusive scatter distance in `BulletClass::Bullet_Explodes` (hook `0x46902C`) |
| `Splits`, `AirburstSpread`, `RetargetAccuracy`, `RetargetSelf`, `RetargetSelf.Probability`, `AroundTarget`, `Airburst.UseCluster`, `Airburst.RandomClusters`, `Airburst.TargetAsSource`, `Splits.TargetingDistance`, `Splits.TargetingDistance.Cylindrical`, `Splits.AllowRepeatTargets`, `Splits.TargetCellRange`, `Splits.UseWeaponTargeting`, `AirburstWeapon.*` (7) | **host_tested** | `retarget_self()`; needs the splitting/airburst detonation seam |
| `Shrapnel.AffectsGround`, `.AffectsBuildings`, `.UseWeaponTargeting`, `.IgnoreHitBuildings`, `.ObeyWarheadTriggerConditions` | **host_tested** | parsed; needs the shrapnel seam |
| `ReturnWeapon`, `ReturnWeapon.ApplyFirepowerMult` | **host_tested** | parsed; needs the return-weapon seam |
| `Parachuted`, `Parachuted.FallRate`, `Parachuted.MaxFallRate`, `BombParachute` | **host_tested** | parsed; needs the falling-bomb seam |
| `MissileSafetyAltitude` | **integrated** | `YR_Ext_Bullet_Safety_Altitude` gates the safety-altitude check in `BulletClass::AI` |
| `ZAdjust`, `MissileKeepTargetCoord`, `BallisticScatter.Min/Max`, `Arcing.AllowElevationInaccuracy`, `Arcing.ConsiderBuildingFoundation` | **host_tested** | parsed; needs the bullet flight seam |
| `LaserTrail.Types` | **integrated** | LaserTrail column (see the LaserTrail feature) |

Hooks: `0x46BDD9` CTOR, `0x46C41C` LoadFromINI, `0x46C8B6` SDDTOR - **implemented**
as a side table/post-load cache (same pattern as weapon/warhead).

### 4.2 Bullet / Trajectories (64 hooks)

| Feature group | Status | Evidence / reason |
|---|---|---|
| Trajectory family: `Straight`, `Parabola` (6 OpenFireModes, `DetonationAngle`, `DetonationHeight`), `Bombard` (`Height`, `FallPercent`, `FallSpeed`) | **host_tested** | `yr_trajectory*.hpp`, `tests/yr_trajectory_test.cpp`; wired through `YR_Ext_Bullet_Unlimbo/AI/Load_*` |
| `Trajectory.Speed`, `Trajectory.Pivot`, target leading, `Trajectory.Arcing*`, `Trajectory.Rotate`, `Trajectory.SubjectToGround`, `Trajectory.FireOnce` | **partially** | see `yr_trajectory.hpp`; Meteor/Vertical/obstacle bounces remain |
| Obstacle handling (`Hooks.Obstacles.cpp`: `0x4688A9`, `0x468C86`, `0x6F7261`, `0x6F737F`, `0x6F7647`) | **unsupported** | the anchor paths are not reconstructed |
| Detonate-logic extras (`Hooks.DetonateLogics.cpp`: 16 sites) | **partially** | ExtraWarheads uses the Detonate tail; the rest is unsupported |
| Other Bullet hooks (32 sites incl. `0x415F25`, `0x44D074`, `0x44D264`, `0x44D2AE`, `0x44D46E`, `0x466556`, `0x4666F7`, `0x466897`, `0x4668BD`, `0x466B51`, `0x466B83`, `0x466EA5`, `0x4671B9`, `0x467AB2`, `0x467B8E`, `0x467CCA`, `0x4683F2`, `0x46867F` patch, `0x468684` jump, `0x4687F8`, `0x468D08` jump, `0x468D3F`, `0x468E61`, `0x468E9F`, `0x46902C`, `0x46A3D6`, `0x46A4FB`, `0x5F5A62`, `0x6F7481`, `0x6FDAA6`, `0x6FECB2`, `0x6FF008`) | **partly** | the seven ApplyGravity sites (`0x44D074/264/2AE`, `0x4671B9`, `0x6F7481`, `0x6FDAA6`, `0x6FECB2`) are integrated through `YR_Ext_Bullet_Gravity`; the rest each needs a bullet-lifecycle seam |

## 5. EBolt capability matrix (21 hooks)

| Keys / feature | Status | Where / why |
|---|---|---|
| `Bolt.Color1-3` | **integrated** | `ebolt_color()`; draw seam owns Ares row 199 |
| `Bolt.Disable1-3` | **integrated** | `ebolt_drawn()`; same seam |
| `Bolt.Arcs` | **integrated** | clamped 0..8 (the engine's 8-segment stack); same seam |
| `Bolt.Duration` | **host_tested** | `ebolt_lifetime()`; Ares row 195 is owned by `YR_Ext_EBolt_Created`, which would write `Lifetime` |
| `Bolt.FollowFLH` | **host_tested** | parsed; needs owner-slot tracking (`EBolt::SetOwner`, `ebolt.cpp:269`) |
| `Bolt.ParticleSystem` | **host_tested** | parsed; needs `EBolt::Fire` (`ebolt.cpp:249`) |
| per-bolt `BurstIndex` (FLH of the right burst shot) | **unsupported** | `EBolt_DrawAll_BurstIndex` (`0x4C285D`) |
| z-adjust for buildings | **unsupported** | `0x6FD4E4`, `0x6FD4ED` |
| tracking fixes (owner vector) | **unsupported** | `0x6FD5D6`, `0x4C299F`, `0x4C2A02`, function jump `0x4C2BD0` |

Hooks: `0x4C1E42` CTOR and `0x4C2951` DTOR are **implemented** as the side
table; `0x4C2AFF`/`0x4C2B0F` jumps and `0x4C24BE`/`0x4C25CB`/`0x4C26CF`
Ares-disabling jumps are **unsupported** (our seam draws all strands itself).

## 6. LaserDraw (15 hooks)

| Address | Symbol | Status |
|---|---|---|
| `0x550D1F`, `0x550F47` | DrawInHouseColor context / better drawing | **unsupported** (beam falloff rewrite) |
| `0x6FD3FD` | `TechnoClass_LaserZap_ZAdjust` | **unsupported** (`LaserZAdjust` parsed) |
| `0x54FE60`, `0x54FFB0`, `0x550016`, `0x5500EF`, `0x550173`, `0x5501D7` | LaserDraw tracking CTOR/DTOR/Update | **unsupported** (LaserPositionUpdate) |
| `0x6FD210`, `0x6FD446` | LaserZap tracking context | **unsupported** |
| `0x4A7696` | DiskLaser tracking | **unsupported** |
| `0x4BD096` | patch | **unsupported** |
| `0x46A8AC`, `0x46AD81` | function jumps | **unsupported** |

## 7. Dependencies and shared seams

- **Warhead damage pipeline** depends on `ObjectClass`/`TechnoClass`
  `ReceiveDamage` and `MapClass::DamageArea`. `MapClass::DamageArea` is only
  declared (`include/map.h:67`); no body is reconstructed, so every
  `MapClass_DamageArea*` hook is blocked until it is.
- **Warhead → AttachEffect** depends on `yr_attacheffect.hpp` and the AE
  side tables in `yr_ext_host.cpp`.
- **Shield warheads** depend on `yr_shield.hpp` and the shield entity.
- **Weapon firing keys** depend on `Ext/Techno/Hooks.Firing.cpp` (burst,
  charge turret, ROF, fire-once) - owned by the Techno subsystem.
- **Target filters/range** depend on `TechnoClass::SelectWeapon` /
  `TechnoClass::InRange` - shared with the Techno subsystem.
- **EBolt** depends on `EBolt::SetOwner/Fire/Draw` in `src/ebolt.cpp`.
- **Ares overlaps** owned by our seams: `src/techno.cpp` rows 280 (laser),
  195/199/200 (EBolt), 32-38 (warhead versus/flags), 1140 (radiation).

## 8. This batch's changes (no shared seam touched)

- `yr/glue/yr_weapon.hpp`: added `BeamData`, `StrafeData`, `CanTargetFilter`,
  `TargetInfo`, `KeepRangeData`, `ExtraRangeData`, `RofRandomDelay` and the pure
  helpers `can_target`, `keep_range_distance`, `extra_range`, `rof_delay`,
  `charge_turret_delay`; parsing of 40+ additional WeaponType keys;
  **fixed** `ExtraWarheads.RandomWeights` parsing to upstream order
  (`RandomWeights0..N` then the unsuffixed key overriding row 0).
- `yr/glue/yr_ebolt.hpp`: `Bolt.Duration` + `ebolt_lifetime()`,
  `Bolt.FollowFLH`, `Bolt.ParticleSystem`.
- `yr/glue/yr_warhead.hpp`: extended `WarheadExtData` with SplashList/AnimList
  controls, height/cylinder filters, removals, Rocker/Temporal, Crit.Warhead,
  ReturnWarhead and per-relation damage multipliers; helpers
  `crit_health_allowed`, `house_damage_multiplier`, `affects_height`,
  `splash_anim_index`.
- `yr/glue/yr_bullet.hpp` (new): BulletType model + `adjusted_gravity`,
  `cluster_scatter`, `retarget_self`, `subject_to_terrain`.
- Tests: `tests/yr_weapon_test.cpp`, `yr_warhead_test.cpp`, `yr_ebolt_test.cpp`
  extended; `tests/yr_bullet_test.cpp` new (all four pass under local
  `g++ -std=c++17 -Wall -Wextra`; ASan/UBSan run in CI, the local MSYS g++
  has no sanitizer runtimes).
- `.github/workflows/android.yml`: the bullet test added to the host and
  sanitizer loops.

## 9. Proposed changes to hard-limit files (not applied)

1. `phobos/feature-status.json`: the three "Weapon ..." features and the EBolt
   feature stay `integrated`; add a row "Weapon/Warhead/Bullet extension model
   (parsing + pure decisions)" at `host_tested` citing `yr_weapon.hpp`,
   `yr_warhead.hpp`, `yr_ebolt.hpp`, `yr_bullet.hpp` and the four tests.
2. `port/src/yr_ext_host.cpp`: call `yr_ext::load_bullet_ext(...)` next to the
   existing `load_ebolt_ext` in `yr_ext_cache_bullet_type`, and expose
   `yr_ext_weapon_can_target` / `yr_ext_weapon_keep_range` /
   `yr_ext_bullet_adjusted_gravity` accessors mirroring the existing
   `yr_ext_weapon_*` ones.
3. `yr/glue/yr_ext_engine.cpp` + `yr_ext_seam.cpp`: consume the new accessors at
   the `InRange` (`0x6F7248`) and `SelectWeapon` seams. No new Ares row is
   needed for the model itself; the existing rows 280/195/199/200 stay owned by
   the laser/EBolt seams.

## 10. Next steps / top blockers

1. **`MapClass::DamageArea` has no reconstructed body** - it blocks most
   WarheadType Hooks (cylinder, height, splash, rocker, merge-building,
   penetrate-Iron-Curtain). Highest-value engine work in this subsystem.
2. **`WarheadTypeClass::Detonate` is not reconstructed** (`warhead.cpp` has
   only `Read_INI`, `Compute_CRC`, save/load, `Detach`, `From_Name`) - blocks
   Crit.Warhead, ReturnWarhead, DetonateOnAllMapObjects, the full
   `WarheadTypeExt::Detonate`.
3. **Firing-sequence seams** live in the Techno subsystem (`Hooks.Firing.cpp`):
   Burst flags, ChargeTurret.Delays, ROF.RandomDelay, FireOnce.
4. **EBolt owner/FLH tracking**: `EBolt::SetOwner` exists; the burst-index and
   FLH keys need a small side table.
5. **Beam falloff rewrite** in `LaserDrawClass::Draw_It` (`laser.cpp:138`) for
   Beam.Color/Amplitude/Duration/IsHouseColor and LaserPositionUpdate.
6. No gameplay validation is possible before P5.
