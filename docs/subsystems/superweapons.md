# Subsystem: Superweapons (Phobos `SWType`)

Status of this document: the audit and the pure model are in this worktree
(`yr/glue/yr_swtype.hpp`, `tests/yr_swtype_test.cpp`). The engine wiring is not:
every shared seam this subsystem needs is on the batch's hard-limit list
(`port/src/yr_ext_host.cpp`, `port/include/ra2port/yr_ext_host.h`,
`yr/glue/yr_ext_engine.cpp`, `yr/glue/yr_ext_seam.cpp`, `yr/fixups.json`).

## Sources

- Upstream Phobos, pin `6878a49` (GPL-3.0-or-later):
  `src/Ext/SWType/Body.{h,cpp}`, `SWHelpers.cpp`, `FireSuperWeapon.cpp`,
  `Hooks.cpp`, `NewSWType/NewSWType.{h,cpp}`.
- Engine: `vendor/ra2-decomp` `include/super.h`, `include/suprtype.h`,
  `src/super.cpp`, `src/suprtype.cpp`, `src/house.cpp`, `src/sidebar.cpp`,
  `src/tactical.cpp`, `src/ion.cpp`.
- Ares reference (BSD-4-Clause, read-only, never merged):
  `E:\Temp\ra2yr-ares-2bbe99d` (`src/ares_super.cpp`, `src/ares_swtypes.cpp`,
  `fixups.json`).
- Existing port material: `yr/glue/super_native.inc` (a non-exact native draft
  of `SuperClass::Launch`), `yr/glue/yr_harness.cpp` (super lookups and the
  launch-site checks used by the headless harness), `yr/glue/yr_stepserver.cpp`
  (superweapon name lookup), `yr/glue/sidebar_native.inc`.

## What the engine and Ares already give us

- `SuperClass` already owns `IsPresent`, `IsReady`, `IsSuspended`, the
  recharge timer, `Grant`, `Lose`, `SetReadiness`, `Reset`, `Launch`,
  `Anim_Stage`, `AI`, `SetCharge` (`vendor/ra2-decomp/include/super.h`,
  `src/super.cpp:194-620`). `SuperWeaponTypeClass` already owns
  `AuxBuilding`, `RechargeTime`, `Type`, `ShowTimer`, `IsManualControl`,
  `Range`, `PreDependent` (`include/suprtype.h:45-71`).
- `src/super.cpp` in this tree is a complete reconstruction, so the hooks
  Phobos patches are engine source here: `Grant` (`:209`), `AI` (`:326`),
  `Anim_Stage` (`:407`), `SetCharge` (`:487`), `Launch` (`:594`).
- Ares already implements the same key family (its `SWTypeExt`):
  `Money.Amount`, `SW.*` availability, `LimboDelivery`/`LimboKill`,
  `SW.Next`, `SW.Link`, `UseWeeds`, `EMPulse.*`, `Detonate.*`, sidebar
  overrides. It is BSD-4-Clause: the behaviour can be read, the code cannot be
  copied into our GPL tree. Phobos's own GPL reimplementation is the code we
  reuse.

The port has **no** SWType extension yet: no `SWTypeExt` table, no INI read,
no launch-site or designator logic outside the harness, and no `UseWeeds`,
`ShowTimer.Priority`, `SW.Next`, `SW.Link` or `NewSWType` dispatch.

## Pure model in this worktree

`yr/glue/yr_swtype.hpp` (pure C++17, no game headers, `#include "yr_ext.hpp"`):

- `SWTypeExtData` + `load_swtype_ext`: every `SWTypeExt` INI key with the
  constructor defaults from `Body.h:128-216`; `resolve_swtype_house_lists`
  turns the four house lists into the engine's 32-bit masks.
- `NewSWTypeRegistry`: Phobos's negative-index registry (`Type=` lookup).
- `choose_one_weighted` / `weighted_rolls`: `GeneralUtils::ChooseOneWeighted`
  and `WeightedRollsHandler` with injected dice (deterministic host tests).
- `TechnoPresence`, `SWTechnoGroup`, `is_inhibitor_eligible*`,
  `is_designator_eligible*`, `has_inhibitor`, `has_designator`: the Ares 0.A
  targeting gates, including Phobos's early return from the first type with a
  range.
- `is_launch_site`, `is_launch_site_eligible`, `cell_in_range`.
- `SWAvailability` + `sw_is_available`: `IsAvailable` (tech level, shots,
  player/AI, house masks, aux/neg buildings and technos).
- `limbo_kill_select`: `ApplyLimboKill`'s per-house ID/count selection.
- `sw_next_launch`, `sw_link_apply`, `show_timer_before`.
- `use_weeds_progress`, `use_weeds_anim`, `use_weeds_tick`.
- `sw_audience`, `message_color`, `detonate_damage`.
- `empulse_cannon_range`, `empulse_cannon_eligible`.
- `can_target_house`, `parse_affected_house`, `house_mask`.

`tests/yr_swtype_test.cpp` covers all of the above and is compiled by
`.github/workflows/android.yml` (normal and ASan/UBSan loops). Locally:
`g++ -std=c++17 -Wall -Wextra -o yr_swtype_test tests/yr_swtype_test.cpp` then
run it: `swtype ext: all checks passed`.

## Capability matrix (INI keys)

Legend: `host_tested` = model in `yr_swtype.hpp` covered by the host test;
`implemented` = parsed/modeled but no behavioural test; `integrated` = wired to
the engine (none yet); `gameplay_validated` = none; `unsupported` = not done in
this batch, with the reason.

| # | Keys (all from `Body.cpp:112-309`) | Status | Where / why |
|---|---|---|---|
| 1 | `Type` | host_tested (model) | `NewSWTypeRegistry`; activating the custom type needs the `SuperClass::Launch` seam (`super.cpp:594`) |
| 2 | `Money.Amount`, `SW.UseAITargeting`, `SW.AutoFire`, `SW.ManualFire`, `SW.ShowCameo`, `SW.Unstoppable` | implemented | parsed; the charge/payment/cameo behaviour is in `SuperClass::AI`/`Launch`/sidebar, not wired |
| 3 | `SW.AllowPlayer`, `SW.AllowAI`, `SW.RequiredHouses`, `SW.ForbiddenHouses` | host_tested | `sw_is_available`, `house_mask` |
| 4 | `SW.Inhibitors`, `SW.AnyInhibitor`, `SW.Designators`, `SW.AnyDesignator`, `SW.RangeMinimum`, `SW.RangeMaximum` | host_tested | `has_inhibitor`, `has_designator`, `is_launch_site_eligible` |
| 5 | `SW.AuxBuildings`, `SW.NegBuildings`, `SW.AuxTechnos`, `SW.NegTechnos`, `SW.TechLevel`, `SW.InitialReady`, `SW.PostDependent`, `SW.MaxCount`, `SW.Shots` | host_tested | `sw_is_available` (PostDependent and InitialReady are data only; their consumers are `HouseClass`/`SuperClass`, not wired) |
| 6 | `EVA.Impatient`, `EVA.InsufficientFunds`, `EVA.SelectTarget`, `Message.CannotFire`, `Message.InsufficientFunds`, `Message.Color`, `Message.FirerColor`, `UIDescription`, `CameoPriority` | implemented (`Message.Color`/`FirerColor` host_tested) | `message_color`; EVA and side text need `VoxClass`/`MessageListClass` |
| 7 | `LimboDelivery.Types`, `.IDs`, `.RollChances`, `.RandomWeights[N]`; `LimboKill.Affected`, `.AffectsHouse`, `.IDs`, `.Counts` | host_tested (rolls, kill selection) | creating/killing buildings needs `BuildingClass::CreateObject`/`Limbo`; `LimboDelivery` is implemented, `LimboKill` selection is modeled |
| 8 | `SW.Next`, `SW.Next.RealLaunch`, `.IgnoreInhibitors`, `.IgnoreDesignators`, `.RollChances`, `.RandomWeights[N]` | host_tested | `sw_next_launch`, `weighted_rolls` |
| 9 | `SW.Link`, `.Grant`, `.Ready`, `.Reset`, `.RollChances`, `.RandomWeights[N]`; `Message.LinkedSWAcquired`, `EVA.LinkedSWAcquired`; `Message.Activated.{Owner,Allies,Enemies}`, `EVA.Activated.{Owner,Allies,Enemies}` | host_tested (`sw_link_apply`, `sw_audience`) | granting/adding a cameo needs `SuperClass::Grant` and `MouseClass::AddCameo` |
| 10 | `ShowTimer.Priority`, `ShowTimer.Percentage`, `TabIndex`, `SuperWeaponSidebar.Allow`, `.PriorityHouses`, `.RequiredHouses`, `.Significance`, `SidebarPalette`, `SidebarPCX` | host_tested (`show_timer_before`, masks) / implemented (rest) | `Grant`'s `ShowTimers` sort and the sidebar hooks; palette/PCX need the sidebar draw seam |
| 11 | `Detonate.Warhead`, `.Weapon`, `.Damage`, `.Warhead.Full`, `.AtFirer`, `ShowDesignatorRange` | implemented (`detonate_damage` host_tested) | detonation needs `WeaponTypeExt::DetonateAt`/`MapClass::DamageArea`; range drawing needs `Tactical` |
| 12 | `UseWeeds`, `.Amount`, `.StorageTimer`, `.ReadinessAnimationPercentage` | host_tested | `use_weeds_anim`, `use_weeds_tick`; the three hooks below are the wiring |
| 13 | `EMPulse.WeaponIndex`, `.SuspendOthers`, `.Cannons`, `.TargetSelf` | host_tested (range/eligibility) | suspension needs `HouseExt::SuspendedEMPulseSWs` (House subsystem) |

## Hook matrix (the 18 pinned sites)

All 18 are `mapped` (address known) and none is wired in this worktree.
`Model` says whether the pure header already carries the logic the hook needs.

| Address | Phobos hook (file:line) | Cluster | Engine anchor (`vendor/ra2-decomp`) | Model | Blocker / reason |
|---|---|---|---|---|---|
| 0x0053B276 | `PsyDom_Fire_Select` (Hooks.cpp:282) | S3 dominator fix | `src/ion.cpp` `FUN_0053B080+0x1f6` | none | ownership/mind-control change in engine source; needs a `PsyDom` seam and an Ares check |
| 0x006A5F6E | `SidebarClass_6A5F20_TabIndex` | S2 UI | `src/sidebar.cpp` `SidebarClass::OnTechnoDestroyed+0x4e` | none | sidebar tab index; shared with the Sidebar subsystem (Subagent D) |
| 0x006A614D | `SidebarClass_6A6140_TabIndex` | S2 UI | `src/sidebar.cpp` `Factory_Link+0xd` | none | same |
| 0x006A633D | `SidebarClass_AddCameo_TabIndex` | S2 UI | `src/sidebar.cpp` `Add+0x3d` | none | same |
| 0x006A8D07 | (jump) | S2 UI | `src/sidebar.cpp` `StripClass::AI+0x1d7` | none | skips the tab-index check; same sidebar seam |
| 0x006ABC9D | `SidebarClass_GetObjectTabIndex_Super` | S2 UI | `src/sidebar.cpp` `GetObjectTabIdx+0x3d` | none | same |
| 0x006AC67A | `SidebarClass_6AC5F0_TabIndex` | S2 UI | `src/sidebar.cpp` `FUN_006AC5F0+0x8a` | none | same |
| 0x006CB5EB | `SuperClass_Grant_ShowTimer` | S2 UI | `src/super.cpp` `Grant+0x8b` | `show_timer_before` | needs the `Grant` seam; Ares edits `super.cpp` heavily (52 rows) |
| 0x006CBD2C | `SuperClass_AI_UseWeeds` | S2 UI | `src/super.cpp` `AI+0x8c` | `use_weeds_tick` | needs the `AI` seam |
| 0x006CBEF4 | `SuperClass_AnimStage_UseWeeds` | S2 UI | `src/super.cpp` `Anim_Stage+0x14` | `use_weeds_anim` | needs the `Anim_Stage` seam |
| 0x006CC1E6 | `SuperClass_SetSWCharge_UseWeeds` | S2 UI | `src/super.cpp` `SetCharge+0x6` | `data.use_weeds` | needs the `SetCharge` seam |
| 0x006CC390 | `SuperClass_Launch` | S1 NewSWType | `src/super.cpp` `Launch+0x0` | `NewSWTypeRegistry` | the central launch seam; Ares hooks the same entry |
| 0x006CC390 | `SuperClass_Place_FireExt` (again) | S1 NewSWType | `src/super.cpp` `Launch+0x0` | `sw_*` effects | same |
| 0x006CDE40 | `SuperClass_Place_FireExt` | S1 NewSWType | `src/super.cpp` `Launch+0x1ab0` | `sw_*` effects | same |
| 0x006CE6F6 | `SuperWeaponTypeClass_CTOR` | S1 NewSWType | `src/suprtype.cpp` ctor `+0x146` | `SWTypeExtData` | type-side-table seam (`yr_ext_host.cpp` is shared) |
| 0x006CEE43 | `SuperWeaponTypeClass_LoadFromINI` | S1 NewSWType | `src/suprtype.cpp` `Read_INI+0x423` | `load_swtype_ext` | the INI seam: the pure loader is ready to be called from `yr_ext_host.cpp` |
| 0x006CEFE0 | `SuperWeaponTypeClass_SDDTOR` | S1 NewSWType | `src/suprtype.cpp` `~SuperWeaponTypeClass+0x0` | none | side-table teardown; same seam |
| 0x006DBE74 | `Tactical_SuperLinesCircles_ShowDesignatorRange` | S2 UI | `src/tactical.cpp` `Tactical::Draw_Radial_Indicators+0x54` | `has_designator`/`has_inhibitor` | needs the tactical draw seam; also `TechnoTypeExt::DesignatorRange`/`InhibitorRange` (TechnoType subsystem) |

## Dependencies and shared seams

1. **Type INI read** (`SuperWeaponTypeClass::Read_INI`, `src/suprtype.cpp`):
   calls `load_swtype_ext` into a host side table and stores it per
   `SuperWeaponTypeClass::ArrayIndex`. Needs `yr_ext_host.cpp` +
   `yr_ext_host.h` (hard limit).
2. **Launch dispatch** (`SuperClass::Launch`, `src/super.cpp:594`): the
   `NewSWType::Activate` hook, then `FireSuperWeaponExt` at the fire entry.
   `yr/glue/super_native.inc` is the current native draft of this function.
   Needs a fixup in `yr/fixups.json` (hard limit), checked against Ares's 52
   rows in `src/super.cpp`.
3. **Charge/timer** (`Grant`, `AI`, `Anim_Stage`, `SetCharge`): four hooks in
   `super.cpp`, each needing a seam call inside the reconstructed source.
4. **Sidebar** (`TabIndex`, `SuperWeaponSidebar.*`, `SidebarPalette/PCX`):
   shares `src/sidebar.cpp` with the Sidebar subsystem (21 Ares rows there).
5. **Targeting display** (`Tactical::Draw_Radial_Indicators`): needs the
   TechnoType `DesignatorRange`/`InhibitorRange` fields (TechnoType subsystem).
6. **Effects**:
   - `Detonate.*` → Weapon/Warhead subsystems (`DetonateAt`, `DamageArea`).
   - `LimboDelivery`/`LimboKill` → House subsystem (`OwnedLimboDeliveredBuildings`,
     `HouseExt::SuperExts`, `LimboID`; the two `HouseClass::Recalc_Center` hooks
     0x004FD1CD/0x004FD463).
   - `EMPulse.SuspendOthers` → House `SuspendedEMPulseSWs`.
   - `SW.Link` cameo → `MouseClass::AddCameo` (sidebar).
   - messages/EVA → `MessageListClass`/`VoxClass`.
7. **Save/load**: `SWTypeExt` serializes ~80 fields (`Body.cpp:18-110`);
   `yr_ext_save.hpp` has the stream but the SW block is not registered.
8. **Type conversion** (`Convert.From/To`, `TypeConvertGroup`) is shared with
   the TechnoType conversion subsystem.

## Ares overlap index

`E:\Temp\ra2yr-ares-2bbe99d\fixups.json`: 103 rows mention superweapons.
By file: `src/super.cpp` 52 (39 SW), `src/house.cpp` 82 (20 SW),
`src/building.cpp` 142 (15 SW), `src/ion.cpp` 9, `src/bullet.cpp` 37 (4),
`src/sidebar.cpp` 21 (4), `src/display.cpp` 11 (4), `src/suprtype.cpp` 3 (2),
`src/techno.cpp` 173 (1), plus one each in `fly.cpp`, `team.cpp`, `event.cpp`.
Any new fixup in these functions must be checked for an exact-line collision
first; if both layers must edit the same line, route through
`yr/glue/yr_ext_seam.cpp` and update `yr/ext_overlap.json` (both hard-limit
files in this batch).

## Proposed tracker rows (not applied: the files are hard-limited)

`phobos/hook-status.json` (address keys, for the SWType sites once wired; the
model-only state today is `mapped`):

```json
"0x006CEE43": {"note": "SWTypeExt INI read: yr/glue/yr_swtype.hpp load_swtype_ext is host-tested (tests/yr_swtype_test.cpp); the engine seam in yr_ext_host.cpp is not wired", "status": "mapped"},
"0x006CC390": {"note": "NewSWType dispatch and FireSuperWeaponExt: the registry and the SW effect models are host-tested; the SuperClass::Launch seam is not wired", "status": "mapped"},
"0x006CB5EB": {"note": "ShowTimer.Priority ordering: show_timer_before is host-tested; the Grant seam is not wired", "status": "mapped"}
```

`phobos/feature-map.json`/`feature-status.json` entry (proposed):

```json
{
  "layer": "phobos",
  "name": "Superweapon extensions (SWTypeExt: INI keys, availability, inhibitors/designators, LimboDelivery/Kill, SW.Next/Link, UseWeeds, EMPulse)",
  "modules": ["src/Ext/SWType"],
  "status": "remaining",
  "inherited": "ares (the same key family; BSD-4-Clause, not merged)",
  "seam_owner": "",
  "evidence": ["yr/glue/yr_swtype.hpp"],
  "tests": ["tests/yr_swtype_test.cpp"],
  "limitations": "Pure model only: no SWTypeExt side table, no INI read, no launch/charge/sidebar wiring. The 18 hooks are mapped, not ported."
}
```

## Next steps (ordered)

1. Land `yr_swtype.hpp` + the host test (this worktree) and merge the CI lines.
2. Add the `SWTypeExt` side table and `load_swtype_ext` call to the type INI
   read in `yr_ext_host.cpp`, with `resolve_swtype_house_lists` after the house
   type array is loaded; register the save block.
3. Wire `SuperClass::Launch` (dispatch + `FireSuperWeaponExt`), starting with
   the effects that need no other subsystem: `SW.Next`, `SW.Link` (without the
   cameo), `ShowTimer.Priority`, `UseWeeds`.
4. Add `Detonate.*` through the weapon/warhead seams; `LimboDelivery/Kill`
   with the House subsystem; `EMPulse` after House's suspension list.
5. Sidebar `TabIndex`/`SuperWeaponSidebar`/palette/PCX with the Sidebar
   subsystem; designator range with the TechnoType fields and the tactical
   draw seam.
6. `PsyDom_Fire_Select` last (it is an engine behaviour fix, not a mod key).
7. Gameplay validation only on a physical device (P5): one super of each
   `Type`, charge drain, weed charge, next/link chains, limbo delivery/kill,
   save/load mid-charge.
