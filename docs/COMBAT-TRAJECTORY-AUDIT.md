# Combat trajectory audit (Agent 3)

Scope: projectile trajectories, weapons, warheads, targeting and combat systems for
the RA2/YR Android port.

Pin: Phobos `6878a4949cc54e19cf998b7b7656091779485d0f`, read-only in
`E:\RA2DEC\.reference\Phobos`. Our tree: worktree `combat-trajectory` at `48acdc1`.

Status in one sentence: the host-tested flight model is now implemented and tested;
**no trajectory is integrated into the engine yet** (no bullet is moved by it), and
this document requests that integration from the lead rather than claiming it.

---

## 1. What Phobos's Trajectory system actually does at the pin

### 1.1 Class model

| Piece | Where | Meaning |
| --- | --- | --- |
| `TrajectoryFlag` | `src/Ext/Bullet/Trajectories/PhobosTrajectory.h:5-11` | `Straight=0`, `Bombard=1`, `Parabola=4`, `Invalid=-1` |
| `TrajectoryCheckReturnType` | `PhobosTrajectory.h:13-19` | what a trajectory tells the engine's own checks: `ExecuteGameCheck`, `SkipGameCheck`, `SatisfyGameCheck`, `Detonate` |
| `PhobosTrajectoryType` | `PhobosTrajectory.h:21-39` | the per-**BulletType** parsed data; `Trajectory_Speed` (default 100, `:38`) and the per-kind fields |
| `PhobosTrajectory` | `PhobosTrajectory.h:41-56` | the per-**bullet instance** state: `OnUnlimbo`, `OnAI`, `OnAIPreDetonate`, `OnAIVelocity`, `OnAITargetCoordCheck`, `OnAITechnoCheck`, `ShouldSkipBridgeCheck`, `ShouldSkipRangedCheck` |
| `TrajectoryTypePointer` / `TrajectoryPointer` | `PhobosTrajectory.h:130-160` | INI-loaded type and the live instance, serialized by Phobos |
| INI loading | `PhobosTrajectory.cpp:52-68` | `Trajectory=` selects the kind; `Trajectory.Speed` is clamped to `>= 0.001`; then the kind's own `Read` |
| Unlimbo creation | `PhobosTrajectory.cpp:592-608` | the bullet's type creates its instance and calls `OnUnlimbo` |

### 1.2 The engine hooks (what integration touches)

All in `PhobosTrajectory.cpp`:

| Hook | Lines | Effect |
| --- | --- | --- |
| `BulletClass_AI_Trajectories` | `436-452` | `OnAI` runs before the engine's own flight; a `true` result jumps to detonation unless a next anim is pending |
| `BulletClass_AI_RangedCheck_Trajectories` | `454-468` | the trajectory may skip the vanilla ranged check (`ShouldSkipRangedCheck`, default true) |
| `BulletClass_AI_SkipBridgeCheck2` | `481-488` | `ShouldSkipBridgeCheck` skips the bridge crossing test |
| `BulletClass_AI_PreDetonation_Trajectories` | `490-500` | `OnAIPreDetonate` just before the engine detonates |
| `BulletClass_AI_Position_Trajectories` | `502-534` | `OnAIVelocity` may edit the speed/position used this frame; laser trails follow |
| `BulletClass_AI_TargetCoordCheck_Trajectories` | `536-563` | `OnAITargetCoordCheck` may skip, satisfy or force detonation |
| `BulletClass_AI_TechnoCheck_Trajectories` | `565-590` | the same for the per-techno collision check |
| `BulletClass_Unlimbo_Trajectories` | `592-608` | create the instance and initialize velocity/position |

### 1.3 Per-kind semantics

#### Straight (`StraightTrajectory.{h,cpp}`)

- Type fields and defaults: `StraightTrajectory.h:9-38` (`DetonationDistance=102`,
  `TargetSnapDistance=128`, `PassThrough=false`, `PassDetonate=false`,
  `LeadTimeCalculate=false`, `OffsetCoord={0,0,0}`, `RotateCoord=0`,
  `MirrorCoord=true`, `AxisOfRotation={0,0,1}`, `ProximityRadius=179`,
  `ThroughVehicles/ThroughBuilding=true`, `SubjectToGround=false`,
  `ConfineAtHeight=0`, `EdgeAttenuation=CountAttenuation=1.0`).
- INI tags: `StraightTrajectory.cpp:66-102`, all prefixed
  `Trajectory.Straight.` plus the shared `Trajectory` and `Trajectory.Speed`.
- Launch: `:140-180` -- velocity along source->(lead/offset/scattered) target at
  `Trajectory_Speed`, `RemainingDistance` = distance + speed; burst index and
  firepower multiplier recorded; mirror flips `OffsetCoord.Y`.
- Per frame: `:182-207` -- remaining distance counts down; detonate early when
  close (`:529`), below ground (`:533`) or off-map (`:537`); slow down before
  obstacles (`:543-614`); proximity and pass-detonation (`:743-980`).
- No gravity: `OnAIVelocity` adds the engine's gravity back (`:243-246`), so the
  path stays a straight line.
- Offset/rotation: `:343-349` (offset rotated into the firing frame),
  `:388-422` (burst dispersion around `AxisOfRotation`, mirrored on odd bursts).
- Target snap and ground-level detonation: `:209-241`.

#### Parabola (`ParabolaTrajectory.{h,cpp}`)

- Type fields and defaults: `ParabolaTrajectory.h:18-37` (`DetonationDistance=102`,
  `TargetSnapDistance=128`, `OpenFireMode=Speed`, `ThrowHeight=600`,
  `LaunchAngle=30`, `LeadTimeCalculate=false`, `DetonationAngle=-90`,
  `DetonationHeight=-1`, `BounceTimes=0`, `BounceOnWater=false`,
  `BounceDetonate=false`, `BounceAttenuation=0.8`, `BounceCoefficient=0.8`).
- INI tags: `ParabolaTrajectory.cpp:50-88`, `Trajectory.Parabola.*`.
- Six open-fire modes (`ParabolaTrajectory.h:5-13`): `Speed`, `Height`, `Angle`,
  `SpeedAndHeight`, `HeightAndAngle`, `SpeedAndAngle`.
- Launch solutions, no lead: `:559-699`; with lead: `:348-557`. `ThrowHeight` is the
  maximum height above the source (when the target is lower/level) or above the
  target (when it is higher), `:581-587` and `:627-632`. The final `+ gravity/2`
  (`:698`) offsets the first frame's gravity.
- Per frame: `:160-175` -- engine ballistic integration (`bullet.cpp:314-334`)
  plus `velocity.Z -= gravity` in `:1081`; detonation on `DetonationAngle`
  (`:1056-1074`), `DetonationHeight` (`:1053`), target distance (`:1076`), ground
  (`:1096-1135`); bounce reflection with the ground normal (`:886-1043`).
- `TargetSnapDistance` and floor correction just before detonation: `:177-201`.

#### Bombard (`BombardTrajectory.{h,cpp}`)

- Type fields and defaults: `BombardTrajectory.h:7-30` (`Height=0`,
  `FallPercent=1.0`, `FallPercentShift=0`, `FallScatter_Min/Max=0`,
  `FallScatter_Linear=false`, `FallSpeed=0` -> `Trajectory_Speed`,
  `DetonationDistance=102`, `DetonationHeight=-1`, `EarlyDetonation=false`,
  `TargetSnapDistance=128`, `FreeFallOnTarget=true`, `LeadTimeCalculate=false`,
  `NoLaunch=false`, `SubjectToGround=false`).
- INI tags: `BombardTrajectory.cpp:53-80`, `Trajectory.Bombard.*`.
- Launch: `:115-144` -- `Height += TargetCoords.Z` (`:118`), random
  `FallPercentShift` (`:120`), the shell is teleported to the middle point
  (`:240`), a turning-point anim is created (`:243`).
- Middle point: `:247-281` -- `Source + (Target-Source)*FallPercent`, `Z=Height`,
  plus an optional scatter perpendicular/parallel to the path.
- Flight: `:146-161`, `:519-592` -- two legs: climb to the middle at
  `Trajectory_Speed`, then fall to the target at `FallSpeed` (or free-fall under
  gravity with `FreeFallOnTarget`). `RemainingDistance` slows the last frame
  (`:510-514`).
- Early detonation: `:475-500` -- `DetonationDistance`, `DetonationHeight` with
  `EarlyDetonation` on the climb, ground when `SubjectToGround` or free-falling.

### 1.4 Target leading

All three kinds record the target's position at `Unlimbo` (`LastTargetCoord`) and,
one frame later, its real position (`BulletPrepareCheck`, e.g.
`StraightTrajectory.cpp:492-512`). They solve the meeting point of a projectile at a
fixed speed with a target moving in a straight line:

- Straight/Bombard (constant speed): `StraightTrajectory.cpp:266-327`,
  `BombardTrajectory.cpp:327-409`. The trigonometric form is the quadratic
  `|(target - source) + targetVelocity*t| = speed*t`; the original truncates to an
  integer and adds `+1` or `+2` depending on whether the target is closing.
- Parabola: the same idea per open-fire mode, with a Newton search for the
  height/angle modes (`ParabolaTrajectory.cpp:348-557`, `:792-884`).

### 1.5 Invulnerability

At the pin, **the Trajectory classes themselves have no invulnerability flag**. A
trajectory only decides where/when the bullet detonates; the damage still goes
through the engine's `Take_Damage` path, which is where the Iron Curtain / Force
Shield checks live. The related extension knobs are on the warhead, not the
trajectory:

- `PenetratesIronCurtain`, `PenetratesForceShield` (`WarheadType/Body.h:57-58`)
- shield penetration/break/attach (`WarheadType/Body.h:93-137`)
- `CanAffectInvulnerable` (`WarheadType/Body.h:601-602`)

Our damage seam deliberately runs **after** the engine's invulnerability checks
(`yr/fixups.json:207-210`), so an Iron Curtain still blocks unless one of those
warhead penetrations is ported (it is not; see the table in section 3).
`AffectsInvokerOnly` / `AffectsUnderground` etc. are also not supplied.

### 1.6 Offset, mirror and burst rotation

Shared by all three: `OffsetCoord` is rotated into the firing direction and added
to the target (`StraightTrajectory.cpp:343-349`,
`ParabolaTrajectory.cpp:243-252`, `BombardTrajectory.cpp:305-313`);
`MirrorCoord` flips its Y on odd burst indices (`StraightTrajectory.cpp:171-172`,
`ParabolaTrajectory.cpp:149-150`, `BombardTrajectory.cpp:135-136`); `RotateCoord`
spreads the burst around `AxisOfRotation` (`StraightTrajectory.cpp:388-422`,
`ParabolaTrajectory.cpp:284-323`, `BombardTrajectory.cpp:411-451`).

---

## 2. Our model compared with that

Our model is `yr/glue/yr_trajectory.hpp:14-48`: a `Trajectory` with
`Kind::{Straight,Parabola,Bombard}` and a `height`, and `trajectory_at(t, x0,y0,x1,y1)`
returning a lerped XY with an arc Z. It is a **presentation curve**, not Phobos's
flight simulation.

| Property | Phobos at the pin | Ours (`yr_trajectory.hpp`) | Verdict |
| --- | --- | --- | --- |
| State | per-bullet instance: position, velocity, counters, last target | stateless `f(t)` | wrong model |
| Time parameter | frames; speed is leptons/frame | dimensionless `t` clamped to `[0,1]` | not comparable |
| Gravity | engine gravity, cancelled for Straight, applied for Parabola/Bombard free fall | none | missing |
| Straight | straight line at `Trajectory.Speed` with remaining-distance fuse | lerp, `z=0` | shape only |
| Parabola | ballistic arc from six launch modes; peak set by `ThrowHeight`/speed/angle and gravity | `height*4t(1-t)`, peak always at `t=0.5` | wrong peak and no physics |
| Bombard | two straight legs: climb to `Source+(Target-Source)*FallPercent` at `Height`, then fall at `FallSpeed`; turning-point anim | `height*sin(pi*t^1.5)`, peak ~0.63 | wrong shape entirely |
| Target leading | quadratic meet point, per kind | none | missing |
| Arrival | `DetonationDistance`, remaining distance, ground, angle, height | none | missing |
| Clamping | ground floor, bridge height, ceiling by weapon, velocity slowed near target | only `t` to `[0,1]` | mostly missing |
| Early detonation | `DetonationDistance/Height/Angle`, `EarlyDetonation`, pass/proximity | none | missing |
| Offset/mirror/burst rotation | `OffsetCoord`, `MirrorCoord`, `RotateCoord`, `AxisOfRotation`, `UseDisperseBurst` | none | missing |
| Pass-through / obstacles | `ThroughVehicles`, `ThroughBuilding`, `SubjectToGround`, `SubjectToWalls`, cliffs, bridges | none | missing |
| Proximity / pass detonation | warheads, radii, damage, casualty bookkeeping | none | missing |
| Bounce | Parabola normal reflection, attenuation, optional detonation | none | missing |
| Warhead hooks | edge/count attenuation, proximity/pass warheads | none | missing |
| INI vocabulary | `Trajectory`, `Trajectory.Speed`, `Trajectory.<Kind>.*` | none | missing |

Other differences worth naming:

- Our `z` is an arc offset, not an absolute world Z. Phobos adds the arc to the
  target/source Z (`BombardTrajectory.cpp:118`, `ParabolaTrajectory.cpp:581-587`).
- Our Bombard is continuous and symmetric-ish; Phobos's is discontinuous at the
  turning point (the shell is teleported to the middle point at launch,
  `BombardTrajectory.cpp:240`).
- Our Parabola ignores the target's height; Phobos's peak is `ThrowHeight` above
  the target when the target is higher.
- Our function cannot express a missed/short shot, an early fuse, a bounce, or a
  projectile that passes through a cell.
- We have no per-bullet state at all, so there is nothing to serialize.

What the old model is still useful for: a cheap client-side preview/arc for UI
(where a shell will roughly go) -- but it must not be described as the flight
model.

---

## 3. Host-tested core implemented in this worktree

Files (all pure C++, no game headers):

- `yr/glue/yr_trajectory_core.hpp` -- the flight core.
- `tests/yr_trajectory_test.cpp` -- the numeric tests (the old shape tests are
  kept, the new ones added).

What the core models, and the exact tests that pin it:

| Core | Phobos source it follows | Test |
| --- | --- | --- |
| `Vec3` math (dot, cross, magnitude, `with_speed`) | engine `CoordStruct` / `BulletVelocity` idioms | `test_vec3` |
| `solve_intercept` (target leading), `intercept_frames` | `StraightTrajectory.cpp:266-327` | `test_intercept`: stationary (t=2 exact), same-line (t=2.5, aim x=125 exact), perpendicular (t=sqrt(10000/2400), self-consistency `|aim-source|=speed*t`), no-solution cases |
| `solve_launch` for all six `FireMode`s, `solve_fixed_angle_speed`, `peak_height` | `ParabolaTrajectory.cpp:559-699`, `:726-759` | `test_launch`: exact speed-mode velocity `(50,0,15)`, height mode `vz=sqrt(2000)+5`, meet time `2*sqrt(20)`, angle mode `v=sqrt(1000)`, all other modes, invalid shots |
| `advance` (per-frame position/velocity, gravity, ground/ceiling clamp, arrival) | `bullet.cpp:314-334`; `ParabolaTrajectory.cpp:1081`, `:1096-1135` | `test_advance`: exact positions/velocities for three frames, distance checks, detonation distance, ground clamp + ground-subject detonation, ceiling clamp |
| `bombard_middle`, `bombard_fall_velocity` | `BombardTrajectory.cpp:247-281`, `:519-592` | `test_bombard`: exact middle points, normalized fall velocity |
| `detonation_angle_reached`, `detonation_height_reached` | `ParabolaTrajectory.cpp:1045-1077` | `test_early_detonation`: angle 0/45/-90, height on/off |
| Warhead hooks: `WarheadProfile`, `edge_damage_multiplier`, `count_attenuate` | `StraightTrajectory.cpp:699-741`, `:982-1024`; `yr_warhead.hpp` | `test_warhead_hooks`: exact multipliers at 0/256/628/1000/1001 leptons, count attenuation, Versus flags |

Run locally (Windows, MSYS2 g++ 14.2.0):

```
g++ -std=c++17 -Wall -Wextra -o yr_trajectory_test.exe tests/yr_trajectory_test.cpp
yr_trajectory_test.exe
trajectory: all checks passed
```

The ASan/UBSan variant from `.github/workflows/android.yml:134-142` could not
link locally (`-lasan`/`-lubsan` are not installed in this MSYS2), so that check
remains CI's.

**Not modelled (engine-side, needs the integration):** map cells, bridge and
cliff heights, walls, obstacles, techno proximity, houses/alliances, random
scatter, anims, laser trails, the engine's own fuse and collision path. The core
deliberately takes their results as plain inputs (ground Z, limits) so it stays
host-testable.

---

## 4. Weapon/warhead extension surface

Status meanings: **engine** = the reconstructed engine already does it;
**host** = our extension layer supplies it; **partial** = a reduced form;
**missing** = not supplied anywhere; **redundant** = Phobos does it but the engine
or the chosen authority already covers it.

| Feature | Phobos evidence | Our evidence | Status |
| --- | --- | --- | --- |
| Warhead Versus for native armor | `WarheadType` uses the engine's `Modifier[]` | `vendor/ra2-rebuild/src/combat.cpp:135` (`damage * warhead->Modifier[armor]`), routed through the seam by `yr/fixups.json:237-240` | engine |
| Custom armor types (`[ArmorTypes]`) | Phobos `ArmorType` registry | `yr/glue/yr_ext_registry.hpp:45-66`; `yr/fixups.json:225-228` (`Armor_From_Name`, `vendor/ra2-rebuild/src/weapon.cpp:312-322`) | host |
| `Versus.<armor>` values for custom armor | Phobos Versus parsing | `yr/glue/yr_warhead.hpp:56-68`; `port/src/yr_ext_host.cpp:305-309`, `:321-326` | host |
| `ForceFire` / `Retaliate` / `PassiveAcquire` | Ares `Versus.<armour>.*` flags | `yr/glue/yr_warhead.hpp:38-51` derives them from the value; consumed at `yr/fixups.json:261-276` | host (derived; explicit Ares flags missing) |
| Warhead ally/enemy/owner gating (`AffectsEnemies`, `AffectsOwner`, `EffectsRequireVerses`) | `WarheadType/Body.h:285-288` | engine's own alliance checks in the damage path; `yr/fixups.json:207-210` runs after them | partial / redundant for the base case |
| AttachEffect firepower/armor on damage | `WarheadType/Body.h:163`, `:629` | `port/src/yr_ext_host.cpp:381-415`; `yr/fixups.json:207-210` | host (firepower + armor only) |
| Shield absorption | `WarheadType/Body.h:93-137`, `:628` | `yr/glue/yr_shield.hpp`; `port/src/yr_ext_host.cpp:396-406` | host (basic absorb/respawn) |
| `PenetratesIronCurtain`, `PenetratesForceShield` | `WarheadType/Body.h:57-58` | engine invulnerability still wins before the seam (`yr/fixups.json:207-210`) | missing |
| Warhead shield control (`Shield_Penetrate/Break/AttachTypes/...`) | `WarheadType/Body.h:93-137` | only a type-level shield, no per-warhead control | missing |
| `Reveal`, `CreateGap`, `TransactMoney` | `WarheadType/Body.h:28-34` | -- | missing |
| `SplashList`, `AnimList` creation controls | `WarheadType/Body.h:35-45` | -- | missing |
| Crit system | `WarheadType/Body.h:64-80` | -- | missing |
| `ReturnWarhead` | `WarheadType/Body.h:82-89` | -- | missing |
| Mind-control anim/threat | `WarheadType/Body.h:90-91` | -- | missing |
| `DetonateOnAllMapObjects` | `WarheadType/Body.h:154-161` | -- | missing |
| Warhead-attached AE / conversions | `WarheadType/Body.h:162-163` | AE types exist (`yr_attacheffect.hpp`) but no warhead attachment | partial |
| Damage owner/ally/enemy multipliers | `WarheadType/Body.h:193-198` | -- | missing |
| Health/veterancy/ground/air target thresholds | `WarheadType/Body.h:226-232` | -- | missing |
| `KillWeapon`, `UnlimboDetonate`, `ChangeOwner`, `Ammo` | `WarheadType/Body.h:215-220`, `:242-245`, `:253-255`, `:274` | -- | missing |
| Weapon `ProjectileRange`, `RadType` | `WeaponType/Body.h:28-30` | engine has `Range` and `RadLevel` (`vendor/ra2-rebuild/src/bullet.cpp:1253-1256`) | missing (extension semantics) |
| Bolt/laser visuals (`Bolt_*`, `Laser_*`, `Beam_*`) | `WeaponType/Body.h:31-36`, `:98-102` | -- | missing |
| Strafing | `WeaponType/Body.h:38-43` | -- | missing |
| `CanTarget` filters | `WeaponType/Body.h:44-50` | engine has its own target checks | missing (extension filters) |
| Burst delays / `Burst_FireWithinSequence` | `WeaponType/Body.h:51-53` | engine burst exists, no per-shot delays | missing |
| `AreaFire_Target`, `FeedbackWeapon` | `WeaponType/Body.h:54-55` | -- | missing |
| `ExtraWarheads*`, `AmbientDamage_*` | `WeaponType/Body.h:68-75` | -- | missing |
| Weapon AttachEffect conditions | `WeaponType/Body.h:77-92` | AE model exists, no weapon conditions | missing |
| `KeepRange`, `DelayedFire`, `AttackFriendlies` | `WeaponType/Body.h:93-96`, `:103-113`, `:118-120` | -- | missing |
| Trajectory system (`Trajectory`, `Trajectory.Speed`, `Trajectory.<Kind>.*`) | `PhobosTrajectory.h:5-11`, `:38`, `:41-56`; each kind's `Read` | `yr/glue/yr_trajectory.hpp` (shape only), `yr/glue/yr_trajectory_core.hpp` (flight core, host-tested) | missing in the engine |

Summary: the base armor/versus path is covered (engine + our host seam), and the
damage-side AE/shield path is covered in a reduced form. Everything specific to
Phobos's **trajectory** system, and most of the weapon/warhead extension fields,
is genuinely missing.

---

## 5. Engine integration request (for the lead)

Nothing below is done. These are the exact anchors and the design constraints.

### 5.1 Anchors in the reconstructed engine

`vendor/ra2-rebuild/src/bullet.cpp`:

| Anchor | Line | Request |
| --- | --- | --- |
| `BulletClass::Unlimbo` | `989-1041` | after `Velocity`/`TargetCoords` are set (`992-997`), create the trajectory instance and call `OnUnlimbo` (may rewrite `Velocity`, teleport a Bombard shell to its middle point). Keep the fuse arming (`1032-1033`). |
| `BulletClass::AI` entry | `432-439` | call the trajectory's per-frame entry once per update, before the engine's movement branches. |
| Movement branch | `480-672` | when a bullet has a trajectory, the trajectory owns position/velocity: replace the ROT/ballistic movement with `advance()` from `yr_trajectory_core.hpp`. The engine's `Ballistic_Move` (`314-334`, called at `622`) is exactly what the core mirrors. |
| Bridge crossing | `562-574` | let `ShouldSkipBridgeCheck` skip it. |
| Target-coord / techno checks | `625-671` | let `OnAITargetCoordCheck`/`OnAITechnoCheck` return skip/satisfy/detonate. |
| Velocity commit | `699` (`Set_Coord(coord)`) | call `OnAIVelocity` before the position is committed (laser trails read the future coord in Phobos). |
| Fuse / detonation | `735-787` | call `OnAIPreDetonate` before `Bullet_Explodes(forced)`; the trajectory may force detonation earlier (its own `Detonate` return). |
| `BulletClass::Bullet_Explodes` | `1155` | snap-to-target / ground-level correction / proximity warheads before the engine's warhead is applied. |
| `BulletClass::Detonate` | `1245` | the warhead hook: extra/proximity/pass warheads, and the trajectory's damage attenuation. |
| `BulletClass::Load` | `1490-1507` | side-table lifecycle (below). |
| `BulletClass::Save` | `1516-1519` | no change to the engine layout; side table saved separately if at all. |

`vendor/ra2-rebuild/src/techno.cpp`:

| Anchor | Line | Request |
| --- | --- | --- |
| `TechnoClass::AI` | the existing tick seam (`yr/fixups.json:201-204`) | if the trajectory needs the target's velocity, read `TarCom`'s current coordinate here (or in the bullet) rather than storing it in the engine class. |
| `TechnoClass::Take_Damage` damage seam | `yr/fixups.json:207-210` | the place where a warhead's Iron Curtain / Force Shield penetration would have to be decided, *before* the engine's invulnerability checks, if that feature is ported. Do not silently move the existing AE/shield seam. |

`vendor/ra2-rebuild/src/combat.cpp`:

| Anchor | Line | Request |
| --- | --- | --- |
| `damage *= warhead->Modifier[armor]` | `135`, already replaced by the seam (`yr/fixups.json:237-240`) | no change for trajectories; the warhead-versus hook (`WarheadProfile`) reads the same authority. |

`vendor/ra2-rebuild/src/weapon.cpp`: the armor-name lookup (`312-322`) is already
seamed (`yr/fixups.json:225-228`); no new anchor for trajectories.

### 5.2 Per-bullet side-table lifecycle

Mirror the existing techno side tables (`port/src/yr_ext_host.cpp:118-167`,
`:333-424`), keyed by the bullet pointer:

```
std::map<void *, BulletTrajectoryState> bullet_trajectories;
```

- **create** -- in `BulletClass::Unlimbo` (or `Set_Bullet_Data`, `bullet.cpp:175`):
  read the BulletType's parsed trajectory type (cached per type, like
  `yr_ext_cache_type`, `yr_ext_host.cpp:287-303`), construct the instance, call
  `OnUnlimbo`, store it.
- **update** -- once per `BulletClass::AI`, then read/clear it at the anchors
  above. Erase on detonation, deletion, or when the bullet becomes inactive.
- **destroy** -- in the bullet's destructor / `Delete_Me` path: erase the entry so
  a reused address never inherits stale state (the same reason as
  `yr_ext_techno_destroy`, `yr_ext_host.cpp:418-424`).
- **load** -- `BulletClass::Load` (`bullet.cpp:1490-1507`) does
  `new (this) BulletClass(NoInitClass())` at `1494`, i.e. the object is
  reconstructed in place. The side table entry must be **erased before** that
  reconstruction and re-created after, keyed by the new identity. The engine
  stream does not carry our state.
- **save/load persistence** -- two acceptable options:
  1. *No persistence* (recommended first): re-create the trajectory on load from
     the saved `Class`, `TargetCoords`, `Location`, `Velocity`, `Fuse`; guidance
     state (last target coord, remaining distance, bounce count) restarts. This
     is deterministic and needs no format change.
  2. *Sidecar persistence* if exact continuation is required: serialize the map
     after the engine stream, keyed by a stable bullet save id, with a magic and
     version; never add fields to `BulletClass`.
- **reset** -- clear the table in the same teardown as `ext_reset`
  (`yr_ext_host.cpp:214-228`).

### 5.3 Staying out of saved engine layouts

- No new members in `BulletClass`, `BulletTypeClass`, `WeaponTypeClass` or
  `WarheadTypeClass`; no change to their sizes or field order.
- All state lives in host-side maps keyed by pointer, as the techno AE/shield
  tables do; the engine classes only carry a pointer-sized key if a cached type
  pointer is unavoidable.
- No change to `BulletClass::Save` (`bullet.cpp:1516-1519`). If persistence is
  added, it is a separate versioned chunk, gated by a magic value and skipped when
  absent.
- The per-type INI data is cached outside the engine type objects
  (`yr_ext_cache_warhead`, `yr_ext_host.cpp:305-309`, is the pattern), so a rules
  reload does not mutate engine type layouts.

### 5.4 Open points for the lead

1. Which of the three kinds to integrate first (Straight is the smallest useful:
   constant velocity + distance fuse; Parabola needs engine gravity and bounce;
   Bombard needs the two-phase state machine and anim creation).
2. Whether trajectory state must survive save/load exactly (option 1 vs 2 above).
3. Where the per-bullet table lives: the existing `port/src/yr_ext_host.cpp`
   host maps, or a new `yr_trajectory_host.cpp` unit. It must be reachable from
   `bullet.cpp`, which currently has no extension seam at all.
4. `yr/fixups.json` is shared and owned by the lead: the bullet.cpp anchors
   above need rows there, and I have not added any.

---

## 6. What this worktree proves

- Host-tested model code: yes -- `yr_trajectory_core.hpp` with exact numeric tests
  in `tests/yr_trajectory_test.cpp`, compiled and run locally (section 3).
- Engine-integrated behaviour: **none**. No bullet is moved along a trajectory,
  no fixup was added, no shared manifest or seam file was touched.
