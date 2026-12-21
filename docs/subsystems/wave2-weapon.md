# Wave 2 - Weapon / Warhead / Bullet extension model

Subsystem owner: parallel agent `wave2-weapon` (worktree
`E:\RA2DEC-wt\wave2-weapon`). This batch extends the model documented in
`docs/subsystems/weapon.md`; it does not replace it.

Sources audited before writing code:

- Upstream Phobos, pin `6878a49`:
  `src/Ext/WeaponType/{Body.cpp,Body.h}`,
  `src/Ext/WarheadType/{Body.cpp,Body.h,Detonate.cpp}`,
  `src/Ext/BulletType/{Body.cpp,Body.h}`,
  `src/Ext/Techno/{Body.cpp,Hooks.Firing.cpp,WeaponHelpers.cpp}`,
  `src/Ext/Bullet/Trajectories/*`.
- Engine: `vendor/ra2-decomp/src/{techno.cpp,weapon.cpp,warhead.cpp,bullet.cpp,bullettype.cpp,ebolt.cpp}`,
  `vendor/ra2-decomp/include/*.h`.
- Ares reference (read only, BSD-4-Clause, never merged):
  `E:\Temp\ra2yr-ares-2bbe99d` (`fixups.json`).
- Our layers already in the tree: `yr/glue/yr_{weapon,warhead,bullet,ebolt,trajectory*}.hpp`,
  `port/src/yr_ext_host.cpp`, `phobos/feature-status.json`.

Status vocabulary is the same as `weapon.md` / `phobos/feature-status.json`.
Everything in this batch is **host_tested**: the data model and its pure
decisions exist and are covered by host tests, but no engine seam consumes
them yet. Nothing here is `integrated` or `gameplay_validated`.

## 1. Capability matrix for this batch

| Area | Keys / feature | Status | Where |
|---|---|---|---|
| Weapon | `DelayedFire.*` (11 keys) + the firing-hook decision | **host_tested** | `yr_weapon.hpp` `DelayedFireData`, `delayed_fire()`, `delayed_fire_duration()`, `delayed_fire_anim()` |
| Weapon | `AttachEffect.RequiredTypes/DisallowedTypes/RequiredGroups/DisallowedGroups/RequiredMinCounts/RequiredMaxCounts/Required.Any/Required.Houses/DisallowedMinCounts/DisallowedMaxCounts/Disallowed.Any/Disallowed.Houses/CheckOnFirer/IgnoreFromSameSource/SameSourceOnly` | **host_tested** | `yr_weapon.hpp` `AttachEffectGateData`, `AttachedEffectView`, `has_attached_effects()`, `weapon_attach_effect_gate()` |
| Weapon | `RadType` (model copy), `KickOutPassengers`, `Anim.Update`, `AttackFriendlies`, `AttackCursorOnFriendlies`, `AttackNoThreatBuildings`, `CylinderRangefinding`, `Abductor.ChangeOwner.ResetDriverKilled`, `Abductor.ChangeOwner.IgnoreDriverKilled` | **host_tested** | `yr_weapon.hpp` `WeaponExtData` + `load_weapon_ext` |
| Warhead | `AffectsBelowPercent`, `AffectsAbovePercent`, `AffectsVeterancy`, `AffectsNeutral`, `AffectsInvokerOnly`, `AffectsInvokerOnly.Reverse`, `AffectsInvokerOnly.IgnoreInvokerState`, `AirstrikeTargets`, `EffectsRequireVerses`, `AffectsOwner` presence | **host_tested** | `yr_warhead.hpp` `WarheadExtData`, `WarheadTargetInfo`, `can_affect_target()`, `can_target_house()` |
| BulletType | `Airburst.TargetAsSource.SkipHeight`, `Splits.TargetingDistance`, `Splits.TargetingDistance.Cylindrical`, `AirburstWeapon.{ApplyFirepowerMult,SourceScatterMin,SourceScatterMax,UseFiringEffects,HeadToTarget,RadialFireSegments}` | **host_tested** | `yr_bullet.hpp` `BulletExtData`, `airburst_source_scatter()` |

The trajectory family (`Straight`, `Parabola` with all six `OpenFireModes`,
`Bombard`) was already implemented in `yr_trajectory_core.hpp` /
`yr_trajectory_engine.hpp` and is unchanged by this batch. Upstream has no
trajectory class we lack (`Straight`, `Parabola`, `Bombard`, plus the
`Sample` template); Meteor/Vertical/obstacle behaviour are modes inside those
classes and remain the open work listed in `weapon.md` §4.2.

## 2. What each new piece does

### 2.1 `DelayedFire` (`yr_weapon.hpp`)

Upstream anchor: `WeaponTypeExt::DelayedFire_*` read in
`Ext/WeaponType/Body.cpp:199-209`, consumed in
`Ext/Techno/Hooks.Firing.cpp:704-742` and `Ext/Techno/Body.cpp:712`.

- `delayed_fire_duration()` draws the inclusive range exactly like the engine's
  `GetRangedRandomOrSingleValue` (single value when min == max; inverted ranges
  are ordered rather than left undefined).
- `delayed_fire()` returns the three outcomes of the hook: `proceed`,
  `skip` (timer running) and `start_and_skip` (timer not started yet). It honours
  `SkipInTransport`, the `PauseFiringSequence` RTTI path (the caller passes
  `pause_applies`) and `OnlyOnInitialBurst`.
- `delayed_fire_anim()` selects `OpenToppedAnimation` for a transported firer.

### 2.2 The weapon AttachEffect gate (`yr_weapon.hpp`)

Upstream anchor: `WeaponTypeExt::HasRequiredAttachedEffects`
(`Ext/WeaponType/Body.cpp:11-45`) and
`TechnoExt::ExtData::HasAttachedEffects` (`Ext/Techno/Body.cpp:471-548`).

`AttachedEffectView` is the per-instance snapshot the host would build from the
AttachEffect side table: type name, groups, active flag, cumulative count,
anim state, whether it came from the same invoker/source, and the
`house_flags` relation of its invoker house to the firer's house.
`has_attached_effects()` reproduces the upstream matching rules: `require_all`
vs any-one, `ignoreSameSource` / `sameSourceOnly` only when both an invoker and
a source exist, the optional house filter, and min/max counts for cumulative
types (the last listed value repeats). `weapon_attach_effect_gate()` runs the
four upstream checks in order (disallowed types, disallowed groups, required
types, required groups) and returns true when no list is set or no techno
exists.

### 2.3 Warhead target gating (`yr_warhead.hpp`)

Upstream anchor: `WarheadTypeExt::CanAffectTarget`, `IsHealthInThreshold`,
`IsVeterancyInThreshold`, `IsInvokerAllowed` and `CanTargetHouse`
(`Ext/WarheadType/Body.cpp:9-91`).

- `can_affect_target()` applies the `[AffectsAbovePercent, AffectsBelowPercent]`
  window, the `AffectsVeterancy` mask, `AffectsInvokerOnly` (+ `Reverse`, and
  `IgnoreInvokerState` falling back to the rules global), and the air/ground
  check only when `EffectsRequireVerses`. The versus-armor test is deliberately
  left to the caller that owns the armor table.
- `can_target_house()` mirrors the neutral/owner/ally/enemy order. `AffectsOwner`
  now records whether the key was present, so an absent key falls back to the
  engine's `AffectsAllies` exactly as Phobos's `Nullable::Get` does.

### 2.4 BulletType extras (`yr_bullet.hpp`)

Upstream anchor: `BulletTypeExt::LoadFromINIFile` and the airburst code in
`Ext/Bullet/Hooks.DetonateLogics.cpp`. The new fields are the ones the
`Splits`/`AirburstWeapon` detonation path reads; `airburst_source_scatter()`
draws `AirburstWeapon.SourceScatterMin..Max` with the same inclusive rule as
the existing cluster scatter.

## 3. Dependencies

- `yr_weapon.hpp` -> `yr_ext.hpp` (INI vocabulary only).
- `yr_warhead.hpp` -> `yr_ext.hpp`, `yr_ext_registry.hpp` (armor registry) and
  `yr_weapon.hpp` (the shared `AffectedTarget`/`AffectedHouse`/`AffectedVeterancy`
  mask vocabulary and their parsers; defined once there).
- `yr_bullet.hpp` -> `yr_ext.hpp`.
- No game header is included by any of these headers, so all three compile
  standalone in a host test.

## 4. Seams (proposed, not applied - hard-limit files are untouched)

No seam is needed for this batch to compile and test. The following are the
exact next patches, for the agent that owns the shared seam.

### 4.1 BulletType model cache

`port/src/yr_ext_host.cpp`, after `weapon_ebolt_ext()` (line 272):

```cpp
// Each bullet type's extension data (Splits/Airburst/AirburstWeapon, ...).
std::map<void const *, yr_ext::BulletExtData> &bullet_ext()
{
    static std::map<void const *, yr_ext::BulletExtData> all;
    return all;
}
```

In `yr_ext_cache_bullet_type` (line 1303):

```cpp
// old
    yr_ext::TrajectoryType type = yr_ext::read_trajectory_type(*rules_source(), type_name);
    if (type.enabled) bullet_trajectory_types()[type_key] = type;
// new
    yr_ext::load_bullet_ext(*rules_source(), type_name, bullet_ext()[type_key]);
    yr_ext::TrajectoryType type = yr_ext::read_trajectory_type(*rules_source(), type_name);
    if (type.enabled) bullet_trajectory_types()[type_key] = type;
```

and `bullet_ext().clear();` next to `weapon_ebolt_ext().clear();` in both reset
paths (lines 411 and 453). This is a post-load cache, so it edits no engine line
and needs no Ares overlap row.

### 4.2 AttachEffect weapon gate in `TechnoClass::Can_Fire`

Host bridge (declare in `port/include/ra2port/yr_ext_host.h`, define in
`yr_ext_host.cpp`):

```c
bool yr_ext_weapon_attach_effect_gate(void const *target, void const *firer,
                                     void const *weapon_type);
```

`yr/fixups.json`, `src/techno.cpp`. Engine anchor:
`TechnoClass::Can_Fire` (`vendor/ra2-decomp/src/techno.cpp:2923`).
**Ares overlap: `src/techno.cpp` row index 671** (Antares
`TechnoClass_CanFire_OpenToppedGunnerTemporal`, `0x6FC339`), which edits the
same line. The merged replacement must keep Ares's condition:

```text
old:
	if (!weapon || (weapon->IsIonSensitive && House->IonSensitivesShouldBeOffline())) {
new:
	if (!weapon || (weapon->IsIonSensitive && House->IonSensitivesShouldBeOffline())
		|| !yr_ext_weapon_attach_effect_gate(target, this, weapon)
		|| (ares::enabled && Transporter != NULL && weapon->WarheadPtr != NULL && weapon->WarheadPtr->Temporal && Transporter->Techno_Type_Class()->Gunner
			&& Transporter->Techno_Type_Class()->OpenTopped && TemporalImUsing == NULL)) {
```

with the `ares::` line guarded by `#ifdef RA2_HAVE_ARES` exactly as the port's
existing merged rows do. `yr/ext_overlap.json` would then list index 671 under
the new owner.

### 4.3 DelayedFire in the firing sequence

Anchor: `TechnoClass::Fire_At` / the burst loop (`techno.cpp:2274` caller and
the `Can_Fire` path). This belongs to the Techno subsystem (`Hooks.Firing.cpp`);
the bridge would be:

```c
int yr_ext_weapon_delayed_fire(void const *weapon_type, int in_transport,
                               int pause_applies, int burst, int burst_index,
                               int timer_started, int timer_in_progress,
                               int *duration_out, char const **anim_out);
```

No Ares row is known to touch the burst loop, so this row needs an overlap
check before it is added.

### 4.4 Warhead target gate

Blocked on `MapClass::DamageArea`, which is only declared
(`vendor/ra2-decomp/include/map.h:67`) - the same blocker as `weapon.md` §10.1.
The bridge is:

```c
int yr_ext_warhead_can_affect_target(void const *warhead_type,
                                    double health_fraction, int veterancy,
                                    int is_invoker, int invoker_exists,
                                    int in_air, int rules_ignore_invoker_state);
```

## 5. Test evidence

All commands were run locally in the worktree with the MSYS2 g++ 14.2.0
(host tests only; the NDK build is CI's):

```text
g++ -std=c++17 -Wall -Wextra -o %TEMP%/yr_weapon_test.exe tests/yr_weapon_test.cpp
  -> weapon ext: all checks passed
g++ -std=c++17 -Wall -Wextra -o %TEMP%/yr_warhead_test.exe tests/yr_warhead_test.cpp
  -> warhead: all checks passed
g++ -std=c++17 -Wall -Wextra -o %TEMP%/yr_bullet_test.exe tests/yr_bullet_test.cpp
  -> bullet ext: all checks passed
g++ -std=c++17 -Wall -Wextra -o %TEMP%/yr_ebolt_test.exe tests/yr_ebolt_test.cpp
  -> ebolt ext: all checks passed
g++ -std=c++17 -Wall -Wextra -o %TEMP%/yr_trajectory_test.exe tests/yr_trajectory_test.cpp
  -> trajectory: all checks passed
```

No compiler warnings. The new cases are `test_delayed_fire`,
`test_attach_effect_gate` (`tests/yr_weapon_test.cpp`), `test_target_gate`
(`tests/yr_warhead_test.cpp`) and `test_airburst_extras`
(`tests/yr_bullet_test.cpp`). The ebolt and trajectory tests were re-run
because their headers include the changed ones.

## 6. Limitations

- Nothing here is wired into the engine: these are pure models and decisions
  with host-test coverage only.
- The AttachEffect gate needs the AE instance snapshot (invoker/source/house)
  from the host side table; only the matching logic is implemented here.
- `can_affect_target` does not test versus-armor (the caller owns the armor
  table) and `can_target_house` takes the engine's `AffectsAllies` as an input.
- `AffectsBelowPercent`/`AffectsAbovePercent` are not clamped, matching Phobos
  (it only logs a warning when above > below).
- The bullet extras are parsed but no detonation seam reads them.
- No gameplay validation is possible before P5.
