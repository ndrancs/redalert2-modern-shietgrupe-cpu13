# Subsystem: Techno / TechnoType, AttachEffect, Shields and lifecycle

Subsystem owner: parallel agent `wave2-techno` (worktree
`E:\RA2DEC-wt\wave2-techno`). Read-only sources:

- Upstream: `.reference/Phobos` at pin `6878a4949cc54e19cf998b7b7656091779485d0f`
  (`src/Ext/Techno`, `src/Ext/TechnoType`, `src/New/Entity/AttachEffectClass.*`,
  `src/New/Entity/ShieldClass.*`, `src/New/Type/AttachEffectTypeClass.*`,
  `src/New/Type/ShieldTypeClass.*`, `src/Phobos.Save.cpp`).
- Engine: `vendor/ra2-decomp` (reconstructed YR source and headers).
- Ares reference (BSD-4-Clause, read only, never merged):
  `E:\Temp\ra2yr-ares-2bbe99d`.
- Our layers: `yr/glue`, `port/include/ra2port`, `port/src`, `phobos/*.json`.

Status vocabulary (same ladder as `phobos/feature-status.json`):
`remaining` < `mapped` < `implemented` < `integrated` < `host_tested` <
`gameplay_validated`, or `unsupported` with a reason and an owner-visible
impact. Compilation alone is never past `integrated`; only a P5 physical
device run may claim `gameplay_validated`. Nothing in this subsystem is there.

## 1. Upstream inventory

| Area | Files | What it owns |
|---|---|---|
| `Ext/Techno` | `Body.*`, `Hooks.*.cpp` (AI, damage, firing, armor, cloak, ...) | per-object AE/shield tick, damage interception, discard counters, pips, save/load |
| `Ext/TechnoType` | `Body.*`, `Hooks*.cpp` | `ShieldType`, `AttachEffect.*` attach info, `InitialStrength`, `ImmuneToCrit`, `SelfHealGainType`, many non-lifecycle keys |
| `New/Entity/AttachEffectClass.*` | ~1,450 lines | attach/detach/transfer, duration, delay, discard conditions, anims, cumulative counts |
| `New/Entity/ShieldClass.*` | ~1,260 lines | absorb/break/respawn/self-heal, pips, idle/hit/break anims |
| `New/Type/AttachEffectTypeClass.*` | ~330 lines | the AE type's INI surface |
| `New/Type/ShieldTypeClass.*` | ~150 lines | the shield type's INI surface |

The hook inventory is `phobos/hooks.json` (2,099 sites). AE/shield hooks are
mostly unnamed `DEFINE_HOOK` blocks inside `Ext/Techno/Hooks.*.cpp`, so the
name-based counts are misleading; the modules above are the scope.

## 2. Capability matrix

### 2.1 AttachEffect type (`[AttachEffectTypes]`)

`H` = `yr/glue/yr_attacheffect.hpp`, `R` = `yr/glue/yr_ext_registry.hpp`,
`T` = `tests/yr_attacheffect_test.cpp`.

| Phobos key | Status | Evidence / notes |
|---|---|---|
| `Duration`, `Animation`, `CumulativeAnimations`, `FirepowerMultiplier`, `ArmorMultiplier`, `SpeedMultiplier`, `ROFMultiplier`, `DisableWeapons` | **integrated** (pre-existing) | H, R; consumed by `yr_ext_techno_ai` / the damage seam |
| `Cumulative`, `Cumulative.MaxCount` | **host_tested** (this batch) | H `cumulative`, `cumulative_max_count`, `attach`; T `test_cumulative` |
| `CumulativeAnimations.CountIncrement`, `.RestartOnChange` | **host_tested** (this batch) | H `cumulative_animation`, `cumulative_animations_count_increment`; T `test_cumulative` |
| `Animation.ResetOnReapply` | **implemented** (parsed) | H, R; needs the anim re-create seam |
| `Powered` | **host_tested** (this batch) | H `set_online`; T `test_powered_online` |
| `DiscardOn`, `DiscardOn.Ammo.MinimumAmount/MaximumAmount`, `DiscardOn.Health.Below/AbovePercent`, `DiscardOn.Firing.Count`, `DiscardOn.ReceivedDamage.Count`, `DiscardOn.Missions/AIMissions/LandTypes/Sequences` | **host_tested** (this batch) | H `DiscardContext`, `should_discard`, `parse_discard_conditions`, `AttachEffectList::discard`; T `test_discard_conditions`, `test_discard_counters` |
| `DiscardOn.Entry/Move/Stationary/Drain/InRange/OutOfRange/Selling/Undeploying/Harvesting/InvokerDie/OwnerChange` | **host_tested** (model) | same; the engine snapshot is the proposed seam below |
| `AffectTypes`, `IgnoreTypes` | **host_tested** (this batch) | H `effect_applies_to`; T `test_applies_to` |
| `WeaponRange.Multiplier/ExtraRange`, `Crit.Multiplier/ExtraChance` | **host_tested** | H accessors; range values are applied in `In_Weapon_Range` and `Weapon_Range`; covered by `yr_ext_host_test` |
| `PenetratesIronCurtain`, `PenetratesForceShield` | **host_tested** (this batch) | H `penetrates_invulnerability`; T `test_lifecycle_flags`; needs the IronCurtain damage check |
| `Unkillable`, `Cloakable`, `ForceDecloak` | **host_tested** (this batch) | H accessors; T `test_lifecycle_flags`; need their own seams |
| `ExpireWeapon`, `ExpireWeapon.TriggerOn`, `.CumulativeOnlyOnce`, `.UseInvokerAsOwner` | **host_tested** (trigger only) | H `expire_weapon_fires`, `parse_expire_weapon_conditions`; T `test_lifecycle_flags`; firing needs the weapon seams |
| `AllowTransfer`, `AllowTransfer.Convert` | **implemented** (parsed) | R; needs the transfer/convert seam |
| `Groups`, `Group`-based attach/remove | **integrated** (pre-existing) | H group replacement, `remove_group` |
| `Animation.HideIfAttachedWith`, `Animation.DrawOffsetN.RequiredTypes`, `Tint`, `ArmorMultiplier_*`, `ReflectDamage*`, `RevengeWeapon*`, `ExpireWeapon` weapon, `LaserTrail.Type` | **unsupported** | each needs a draw/damage/weapon seam or the multi-anim entity |

### 2.2 AttachEffect entity / lifecycle

| Behaviour | Status | Evidence / notes |
|---|---|---|
| attach with duration override, stack cap, group replacement | **integrated** (pre-existing) | H `attach`; used by warhead attach and TechnoType attach |
| refresh at the cap (shortest remaining entry) | **host_tested** (this batch) | H `attach` cumulative path; T `test_cumulative` |
| expire by duration | **integrated** (pre-existing) | H `update` |
| discard by condition snapshot | **host_tested** (model) | H `discard`; T `test_discard_conditions` |
| delayed / initial / recreation delays, cumulative source identity, refresh-all | **unsupported** | `AEAttachParams` is not modelled; needs the attach-info seam |
| transfer on convert / owner change | **unsupported** | `AllowTransfer` parsed only |
| animation create/remove, cumulative anim switch | **integrated** (pre-existing) | `effect_animations`; consumed by `sync_anim_effects` |
| idle/damaged anim, temporal/tunnel/offline anim flags | **unsupported** | needs the Anim ext and draw seams |
| save/load | **integrated** (pre-existing) | `yr_ext_save.hpp` saves the type name, duration and counters; new flags are not saved |

### 2.3 Shield type (`[ShieldTypes]`)

`S` = `yr/glue/yr_shield.hpp`, `T` = `tests/yr_shield_test.cpp`.

| Phobos key | Status | Evidence / notes |
|---|---|---|
| `Strength`, `Armor`, `AbsorbPercent`, `PassPercent`, `AbsorbOverDamage`, `ImmuneToCrit`, `HitAnim`, `BreakAnim`, `BracketDelta`, `Pips*`, `ConditionYellow/Red` | **integrated** (pre-existing) | S, R; damage seam and pip rows 406/407 |
| `InitialStrength` | **host_tested** (this batch) | S `set`; T `test_initial_strength`; a TechnoType `InitialStrength` is separately integrated |
| `Powered` | **host_tested** (this batch) | S `update_online`, `active`, `absorb`, `update`; T `test_powered` |
| `ConditionYellow/Red` + pip condition | **host_tested** (this batch, model) | S `condition`, `pip_frame`; T `test_conditions`, `test_bar`; the host's `yr_ext_shield_pips` already does the same maths |
| `ReceivedDamage.Minimum/Maximum` | **host_tested** (this batch) | S `absorb` clamp; T `test_received_damage_clamp` |
| `SelfHealing` (percent or absolute), `SelfHealing.Rate` | **host_tested** (this batch) | S `percentage_amount`, `update`; T `test_percentage_heal_and_respawn` |
| `Respawn` amount, `Respawn.Rate` | **host_tested** (this batch, model) | S `respawn_amount`, `update`; R parses `Respawn.Rate` as minutes x900; T `test_percentage_heal_and_respawn` |
| `SelfHealing.RestartInCombat*`, `Respawn.RestartInCombat*`, `Respawn.Anim/Weapon`, `SelfHealing.EnabledBy` | **unsupported** | the timers are not modelled; need the AI seam |
| `IdleAnim`, `IdleAnimDamaged`, `HitFlash*`, `BreakWeapon`, `Pips.Background`, `Tint` | **unsupported** | draw/anim seams |
| `InheritArmorFromTechno`, `InheritArmor.Allowed/Disallowed`, `ApplyArmorMult` | **unsupported** | the caller resolves verses today |
| `ImmuneToBerserk` | **implemented** (parsed) | S, R; needs the berserk seam |
| `AllowTransfer`, `AllowTransfer.Convert` | **host_tested** (this batch) | S `shield_transfer_allowed`; T `test_transfer` |
| `Pips.HideIfNoStrength` | **integrated** (pre-existing) | S `pips_hidden`; host pip row |

### 2.4 TechnoType lifecycle keys

| Phobos key | Status | Evidence / notes |
|---|---|---|
| `ShieldType` | **integrated** | `yr_ext_cache_type` -> `type_shields`, shield side table |
| `AttachEffect.AttachTypes` | **integrated** | `type_effects`; the effect list side table |
| `InitialStrength` | **integrated** | `type_initial_strength` at `TechnoClass` init |
| `ImmuneToCrit` | **integrated** | `type_crit_immune` at the damage seam |
| `SelfHealGainType` | **remaining** | needs `TechnoClass::AI` self-heal step + `Draw_Pips`; Ares has rows on the same functions (`docs/ares-upgrade-delta.json`) |
| `AttachEffect.DurationOverrides` | **integrated** | per-entry durations now align with `AttachEffect.AttachTypes` on warheads; `AttachEffect.Duration` remains the fallback |
| `AttachEffect.Delays/InitialDelays/RecreationDelays` | **remaining** | the attach info is not modelled |
| `AttachEffect.Cumulative*`, `ReplaceLongerDuration` | **remaining** | needs source identity on the attached instance |
| `Bounty` | **remaining** | not in Phobos's TechnoTypeExt; it is an Ares feature (`FlyingStrings` only mentions it). Do not duplicate Ares. |

## 3. What this batch implemented (no shared seam touched)

- `yr/glue/yr_attacheffect.hpp`
  - `DiscardCondition` / `ExpireWeaponCondition` enums with upstream values,
    `parse_discard_conditions`, `parse_expire_weapon_conditions`.
  - `AttachEffectType`: `Cumulative*`, `Animation.ResetOnReapply`, `Powered`,
    `DiscardOn*`, `AffectTypes`/`IgnoreTypes`, `WeaponRange.*`, `Crit.*`,
    `Penetrates*`, `Unkillable`, `Cloakable`, `ForceDecloak`,
    `ExpireWeapon.TriggerOn`.
  - `AttachedEffect`: `online`, `firing_count`, `received_damage_count`.
  - `DiscardContext` + `should_discard` (Phobos `ShouldBeDiscardedNow` without
    the engine calls), `cumulative_animation`, `effect_applies_to`,
    `penetrates_invulnerability`, `expire_weapon_fires`.
  - `AttachEffectList`: `count(type)`, `set_online`, `discard`, cumulative
    refresh, online-aware multipliers, `weapon_range_*`, `crit_*`,
    `unkillable`, `cloakable`, `force_decloak`.
- `yr/glue/yr_shield.hpp`
  - `ShieldCondition`, `ShieldType` `InitialStrength`, `Powered`,
    `ImmuneToBerserk`, `ReceivedDamage.*`, `AllowTransfer*`, `Respawn` amount,
    double `SelfHealing`.
  - `Shield`: `online`, `update_online`, `percentage_amount`, hp clamp,
    percentage heal/respawn, `health_ratio[_for_drawing]`, `condition`,
    `pip_frame`, `pip_amount`, `pips_hidden`.
  - `ShieldBar` + `shield_bar` (the model half of `DrawShieldBar_*`) and
    `shield_transfer_allowed`.
- `yr/glue/yr_ext_registry.hpp`: parses the new AE and shield keys
  (`DiscardOn*`, `Cumulative*`, `Powered`, `AffectTypes`, `InitialStrength`,
  `ReceivedDamage.*`, `AllowTransfer*`, `Respawn.Rate`, ...).
- Tests: `tests/yr_attacheffect_test.cpp` and `tests/yr_shield_test.cpp`
  extended.

No saved engine class gained a member: everything stays in the existing side
tables and the type registry (`yr_ext::Shield`, `yr_ext::AttachEffectList`).

## 4. Existing engine seams this subsystem already owns

| Seam | Fixup row | Ares rows | What it does |
|---|---|---|---|
| `YR_Ext_Techno_AI_Tick` | `yr/fixups.json` index 33 (`TechnoClass::AI` head) | `src/techno.cpp` 160, 210, 472, 513 (`yr/ext_overlap.json`) | ticks AE/shield once per update, runs Ares's convert/attach order when Ares is on |
| damage seam | `yr/fixups.json` index 34 (`TechnoClass::Take_Damage`) | none owned | attacker firepower, crit, shield break/penetrate/absorb, target armor, warhead AE attach/remove |
| shield pips (building) | `yr/fixups.json` index 406 (`Draw_Health_Bar`) | none on the edited lines | `YR_Ext_Shield_Pips` |
| shield pips (unit/infantry) | `yr/fixups.json` index 407 (`Draw_Pips` row inside `Draw_Health_Bar`) | none on the edited lines | `YR_Ext_Shield_Pips` |

Do **not** add a new fixup row at `TechnoClass::AI`: the head-of-function seam
already owns the Ares rows there. Extend `YR_Ext_Techno_AI_Tick` instead.

## 5. Proposed seams (not applied - hard-limit files)

### 5.1 DiscardOn evaluation at the existing AI seam

No new fixup row, no new Ares overlap. Extend the existing bridge.

`port/include/ra2port/yr_ext_host.h`, after the `yr_ext_techno_ai` line:

```c
/* DiscardOn=: evaluates the attached effects against a snapshot of the techno
 * state and drops the ones whose condition matched. Returns how many went.
 * moving/harvesting/... are the engine booleans; land_type/mission/sequence may
 * be null; health_ratio is Health / Strength (0..1). */
int yr_ext_techno_discard(void *techno, int moving, int harvesting, int selling, int undeploying,
                          int draining, int has_target, int distance, int weapon_range,
                          int ammo, double health_ratio, char const *land_type, char const *mission,
                          int controlled_by_human, int is_infantry, char const *sequence,
                          int invoker_died, int owner_changed);
```

`port/src/yr_ext_host.cpp`, next to `yr_ext_techno_ai`:

```cpp
int yr_ext_techno_discard(void *techno, int moving, int harvesting, int selling, int undeploying,
                          int draining, int has_target, int distance, int weapon_range,
                          int ammo, double health_ratio, char const *land_type, char const *mission,
                          int controlled_by_human, int is_infantry, char const *sequence,
                          int invoker_died, int owner_changed)
{
    if (!ext_enabled() || !techno) return 0;
    yr_ext::AttachEffectList *list = techno_effects().find(techno);
    if (!list) return 0;
    yr_ext::DiscardContext context;
    context.moving = moving != 0;
    context.harvesting = harvesting != 0;
    context.selling = selling != 0;
    context.undeploying = undeploying != 0;
    context.draining = draining != 0;
    context.has_target = has_target != 0;
    context.distance = distance;
    context.weapon_range = weapon_range;
    context.ammo = ammo;
    context.health_ratio = health_ratio;
    context.land_type = land_type ? land_type : "";
    context.mission = mission ? mission : "";
    context.controlled_by_human = controlled_by_human != 0;
    context.is_infantry = is_infantry != 0;
    context.sequence = sequence ? sequence : "";
    context.invoker_died = invoker_died != 0;
    context.owner_changed = owner_changed != 0;
    int removed = list->discard(context);
    if (list->count() == 0) techno_effects().erase(techno);
    return removed;
}
```

`yr/glue/yr_ext_engine.cpp`, inside `YR_Ext_Techno_AI`, after
`yr_ext_techno_ai(...)`:

```cpp
	// DiscardOn=: the engine state the model needs, read here.
	{
		CellClass *cell = techno->Get_Cell_Ptr();
		FootClass *foot = techno->Is_Foot() ? static_cast<FootClass *>(techno) : nullptr;
		bool moving = foot && foot->Locomotor && foot->Locomotor->Is_Really_Moving_Now();
		bool harvesting = false;
		if (foot && foot->What_Am_I() == RTTI_UNIT)
			harvesting = static_cast<UnitClass *>(foot)->Is_Harvesting;
		yr_ext_techno_discard(techno, moving, harvesting, 0, 0, 0,
		                      0 /* has_target: no range accessor yet */, 0, 0,
		                      techno->Ammo, /* health ratio */ 1.0,
		                      cell ? LandTypeName(cell->LandType) : "",
		                      MissionName(techno->Current_Mission),
		                      techno->Owner ? techno->Owner->Is_Controlled_By_Human() : 1,
		                      techno->What_Am_I() == RTTI_INFANTRY,
		                      techno->What_Am_I() == RTTI_INFANTRY
		                          ? SequenceName(static_cast<InfantryClass *>(techno)->SequenceAnim) : "",
		                      0, 0);
	}
```

`Get_Cell_Ptr`, `Is_Foot`, `Ammo`, `Owner` and `Current_Mission` were checked in
`vendor/ra2-decomp/include`; `LandTypeName`, `MissionName` and `SequenceName`
are small local helpers to add. The health percentage and the weapon range are
**not** in the pinned decomp subset (`ObjectClass` has no `Health` accessor and
`TechnoClass` has no `Select_Weapon`/`Get_Weapon` declaration there), so fill
`health_ratio` from the real header once available and leave `has_target` false
until then. `invoker_died` / `owner_changed` come from the detach/owner-change
seams (not wired yet), so pass 0.

Firing/ReceivedDamage counters: raise them at the two existing seams
(`YR_Ext_Techno_Damage_Warhead` for received damage, the firing seam in
`Ext/Techno/Hooks.Firing.cpp` for firing) with

```c
void yr_ext_attacheffect_counters(void *techno, int fired, int damaged);
```

which walks the list and increments `firing_count` / `received_damage_count`.
The firing seam is not ported yet, so only the received-damage half can be done
now.

### 5.2 Shield bar uses the model

`port/src/yr_ext_host.cpp`, replace the body of `yr_ext_shield_pips` after the
type lookup with:

```cpp
    yr_ext::ShieldBar bar = yr_ext::shield_bar(*shield, length, is_building != 0, rule_yellow, rule_red);
    if (bar.hidden) return 0;
    if (filled) *filled = bar.total;
    if (frame) *frame = bar.frame;
    if (empty_frame) *empty_frame = bar.empty_frame >= 0 ? bar.empty_frame : 0;
    if (delta) *delta = bar.bracket_delta;
    return 1;
```

It is the same maths as the current manual block (verified by
`tests/yr_shield_test.cpp` `test_bar`), so the visible behaviour does not
change; it removes a second copy of the condition/frame logic.

### 5.3 Powered shields/effects

`YR_Ext_Techno_AI` already runs every frame: call
`yr_ext_techno_online(techno, techno->Owner && techno->Owner->Has_Power())`
(a new bridge that calls `list->set_online` / `shield->update_online`). No new
fixup row. The `Powered` keys then stop multiplying/healing while the owner is
low on power, as upstream.

## 6. Dependencies

- `yr_ext_host.cpp` side tables (`techno_effects`, `techno_shields`,
  `type_effects`, `type_shields`, `type_crit_immune`, `type_initial_strength`)
  and the type registry.
- The damage seam (`yr_ext_engine.cpp` / `yr_ext_seam.cpp`) for crit, absorb,
  break, attach/remove.
- The `TechnoClass::AI` seam for the per-frame tick and discard evaluation.
- `Draw_Health_Bar` / `Draw_Pips` for the shield bar.
- The Anim subsystem for AE/shield idle/hit/break animations.
- The weapon firing hooks (`Ext/Techno/Hooks.Firing.cpp`) for firing-based
  discard and expire weapons.

## 7. Limitations

- All new AE/shield behaviour is model-level (`host_tested` at best): the engine
  snapshot and the counter bridges are proposed, not wired.
- The new type fields are not saved. Save/load keeps the type name, remaining
  duration and the shield's current/cooldown, so a reload resets `online` and
  the counters (Phobos saves them).
- `Respawn`/`SelfHealing` timers are frame counts, not Phobos's
  `CDTimerClass` with combat restart; `RestartInCombat*` is not modelled.
- `ReceivedDamage` clamps the post-armor hp in the model; Phobos clamps the
  warhead-adjusted shield damage before its break check. The difference only
  shows with a warhead versus table.
- Multi-shield (`Shield.AttachTypes` and the warhead's per-shield modifiers) is
  not modelled: one shield per techno.
- `SelfHealGainType` and the TechnoType attach delays are not ported.
- No gameplay validation is possible before P5.
