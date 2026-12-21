# House / Production / Tech Tree

Subsystem owner: House / Production / tech-tree agent (worktree
`phobos-house`). Upstream: Phobos `6878a49`, Ares `2bbe99d` (reference only),
engine reconstruction `vendor/ra2-decomp`.

This document audits the pinned Phobos source of the subsystem, states what
this port already has, classifies every upstream INI key and every hook site,
and records what was actually implemented here. It never claims more than it
has: the per-site tracker (`PHOBOS-HOOK-STATUS.md`) and
`phobos/feature-status.json` are lead-owned and are not edited from this
worktree.

## 1. Scope and upstream sources

| Area | Phobos files | Hook sites |
|---|---|---|
| House runtime | `src/Ext/House/Body.cpp`, `Hooks.cpp`, `Hooks.AINavalProduction.cpp`, `Hooks.AIPower.cpp`, `Hooks.ForceEnemy.cpp`, `Hooks.UnitFromFactory.cpp`, `Power.cpp` | 68 |
| House type | `src/Ext/HouseType/Body.cpp`, `Hooks.cpp` | 8 |
| Building type | `src/Ext/BuildingType/Body.cpp`, `Hooks.cpp`, `Hooks.Placing.cpp`, `Hooks.Upgrade.cpp`, `Hooks.Academy.cpp`, `Power.cpp` | 81 |
| Building production | `src/Ext/Building/Hooks.Production.cpp` | 9 |
| Crates | `src/Misc/Hooks.Crates.cpp` | 7 |
| **Total** | | **173** |

Prerequisite *logic* mostly lives in Ares (`ares_prereq.cpp`), not Phobos;
Phobos's tech-tree contribution is `BuildLimitGroup.*`, the factory/plant
economy, academies, power and placement rules. Ares code is BSD-4-Clause:
read for reference, never merged.

Current tracker state of the 173 sites: **172 unmapped, 1 mapped** (the two
address-level IDA notes: `0x007E3FB4` House vtable/call pointer and
`0x007E4610` Building vtable pointer). No site in this subsystem is integrated
or host-tested by the engine today.

## 2. Existing port state

- `yr/glue/yr_house.cpp` only defines `HouseClass::IonSensitivesShouldBeOffline`
  (a native function the tree must define). Nothing else of the House
  extension exists.
- `port/include/ra2port/yr_ext_host.h` has no House, BuildingType or
  production state. `yr/glue/yr_ext.hpp` likewise.
- `phobos/feature-status.json` lists this subsystem only as
  `remaining`: "laser draw, animations, weapons beyond versus,
  superweapons, house/sidebar/tooltips, bug fixes" and
  "the rest of the Ares extension (superweapons, prerequisites, AI, UI, saves)".
- No fixup row in `yr/fixups.json` targets a House/BuildingType function.
- Ares overlap: `ares/fixups-summary.json` has no row at `0x004FF9C9`,
  `0x004FFA99`, `0x00500910` or `0x004FF8F0`, so the factory-count hooks are
  collision-free at the exact addresses. Ares still owns neighbouring
  production behaviour (`ares_buildtime.cpp`, `ares_prereq.cpp`,
  `ares_storage.cpp`, `ares_house.cpp`); any shared line must go through
  `yr/glue/yr_ext_seam.cpp` and `yr/ext_overlap.json`.

## 3. What was implemented in this worktree

`yr/glue/yr_house.hpp` - pure C++ models (no game headers) of the parts of the
subsystem whose logic does not need an engine seam, with
`tests/yr_house_test.cpp` (compiled in the CI host and ASan/UBSan lanes):

| Model | Phobos origin | Covered behaviour |
|---|---|---|
| `FactoryPlantEntry`, `factory_plant_multiplier` | `HouseExt::GetRestrictedFactoryPlantMult` | per-category cost bonus, Allow/DisallowTypes, MaxCount per building type, `FactoryPlant.Multiplier` blend |
| `AcademyEntry`, `academy_veterancy` | `BuildingTypeExt::ApplyAcademy` | country filter, white/black lists, strongest bonus, VeteranCap, never lowers origin, naval uses the vehicle bonus |
| `PowerEnhancerEntry`, `enhance_power` | `ApplyPowerEnhancers` (BuildingType/Power.cpp) | AffectTypes, range/distance, MaxCount, factor product and additive Amount, rounding |
| `damage_scaled_power` | `CalculatePowerOutput` | `PowerPlant.DamageFactor` health scaling, no negative output |
| `FactoryCounts`, `factory_count_without_non_mfb` | `HouseExt::GetFactoryCountWithoutNonMFB` | ExcludeFromMultipleFactoryBonus subtraction per factory kind, clamped at 0 |
| `GrindingRules`, `can_grind` | `BuildingExt::CanGrindTechno` | AllowOwner/AllowAllies switches, Allow/DisallowTypes |
| `AdjacentRules`, `classify_adjacent` | `DisplayClass_BuildingProximityCheck_BuildArea` | Allowed list, Disallowed list (same house), Prohibit |
| `BuildLimitGroupRule`, `effective_build_limits`, `build_limit_decision_ex` | `HouseExt::BuildLimitGroupUpgradeCheck` | ExtraLimit counts/caps/MaxNum, deployed-type contributions, ContentIfAny, single/multi limits, and requested queue cleanup (`MatchingItem` count or `AllMatchingItem`) |

Status per the project ladder: these are **implemented** (our code exists) and
exercised by a host test of the model, but **not integrated** into the engine,
so they are not claimed as `host_tested` engine behaviour or
`gameplay_validated`. The queue decision is modeled, but the engine still needs
verified ownership, upgrade, factory queue and removal adapters before the
behavior can be integrated.

## 4. Capability matrix

Legend for "Status":

- **model** - pure model in `yr/glue/yr_house.hpp` + host test; not wired.
- **remaining** - mapped/known, no implementation in this worktree.
- **unsupported** - cannot be ported as-is; reason given.
- **Ares overlap** - Ares has a related tag/behaviour; never merged, tracked in
  the Ares layer.

### 4.1 BuildingType keys (`src/Ext/BuildingType/Body.cpp`)

| INI key | Status | Notes / next step |
|---|---|---|
| `PowersUp.Owner` | remaining | AffectedHouse filter for upgrade ownership; needs the upgrade seam |
| `PowersUp.Buildings` | remaining | Replaces the old `PowersUpBuilding`; feeds `GetUpgradesAmount` (used by BuildLimitGroup) |
| `PowerPlant.DamageFactor` | model | `damage_scaled_power`; integration needs the power recalculation seam |
| `PowerPlantEnhancer.PowerPlants` (deprecated) | model | parsed as `AffectTypes` |
| `PowerPlantEnhancer.AffectTypes` | model | `enhance_power` |
| `PowerPlantEnhancer.Range` | model | distance check when the adapter supplies distance |
| `PowerPlantEnhancer.Amount` | model | added after scaling |
| `PowerPlantEnhancer.Factor` | model | multiplied |
| `PowerPlantEnhancer.MaxCount` | model | per building type |
| `Powered.KillSpawns` | remaining | needs the spawn manager |
| `CanC4.AllowZeroDamage` | remaining | C4 damage seam |
| `InitialStrength.Cloning` | remaining | needs cloning production |
| `Cloning.Powered` | remaining | Ares overlap (`CloningFacility`) |
| `ExcludeFromMultipleFactoryBonus` | model | `factory_count_without_non_mfb` |
| `Grinding.AllowAllies` | model | `can_grind` |
| `Grinding.AllowOwner` | model | `can_grind` |
| `Grinding.AllowTypes` | model | `can_grind` |
| `Grinding.DisallowTypes` | model | `can_grind` |
| `Grinding.Sound` | remaining | audio |
| `Grinding.PlayDieSound` | remaining | audio |
| `Grinding.Weapon` | remaining | needs weapon firing |
| `Grinding.Weapon.RequiredCredits` | remaining | needs the grinding refund accumulator |
| `DisplayIncome` | remaining | UI floating text |
| `DisplayIncome.Delay` | remaining | UI |
| `DisplayIncome.Houses` | remaining | UI |
| `DisplayIncome.Offset` | remaining | UI |
| `ConsideredVehicle` | remaining | needs the object-type classification seam |
| `SellBuildupLength` | remaining | animation timing |
| `IsDestroyableObstacle` | remaining | needs the obstacle/pathfinding seam |
| `Explodes.DuringBuildup` | remaining | needs the buildup state |
| `FactoryPlant.AllowTypes` | implemented | `yr_ext_factory_plant_applies` at cost/refund |
| `FactoryPlant.DisallowTypes` | implemented | `yr_ext_factory_plant_applies` at cost/refund |
| `FactoryPlant.MaxCount` | host_tested | `factory_plant_multiplier`; restricted plants also enforce the cap per product |
| `Units.RepairRate` | remaining | repair depot |
| `Units.RepairStep` | remaining | repair depot |
| `Units.RepairPercent` | remaining | repair depot |
| `Units.UseRepairCost` | remaining | repair depot |
| `NoBuildAreaOnBuildup` | remaining | placement |
| `NoAlphaImageOnBuildup` | remaining | rendering |
| `Adjacent.Allowed` | model | `classify_adjacent` |
| `Adjacent.Disallowed` | model | `classify_adjacent` |
| `Adjacent.Disallowed.Prohibit` | model | `classify_adjacent` |
| `Adjacent.Disallowed.ProhibitDistance` | remaining | needs map distance / proximity check |
| `BarracksExitCell` | remaining | needs the exit-cell seam |
| `Overpower.KeepOnline` | remaining | overpower |
| `Overpower.ChargeWeapon` | remaining | overpower |
| `DisableDamageSound` | remaining | audio |
| `OccupyDamageMultiplier` | remaining | needs the fire-at damage seam |
| `OccupyROFMultiplier` | remaining | needs the fire-at ROF seam |
| `BunkerDamageMultiplier` | remaining | bunker damage seam |
| `BunkerROFMultMultiplier` (deprecated) | remaining | parsed as `BunkerROFMultiplier` |
| `BunkerROFMultiplier` | remaining | bunker ROF seam |
| `BunkerWallsUpSound` | remaining | audio |
| `BunkerWallsDownSound` | remaining | audio |
| `BunkerStateUpdateDelay` | remaining | bunker update |
| `BuildingRepairedSound` | remaining | audio |
| `Refinery.UseStorage` | remaining | Ares overlap (`ares_storage.cpp`) |
| `UndeploysInto.Sellable` | remaining | sell |
| `BuildingRadioLink.SyncOwner` | remaining | radio link |
| `GuardRetryDelay` | remaining | AI |
| `TurretAnim.IdleFrames` | remaining | animation |
| `TurretAnim.LowPowerIdleFrames` | remaining | animation |
| `TurretAnim.FiringFrames` | remaining | animation |
| `TurretAnim.LowPowerFiringFrames` | remaining | animation |
| `TurretAnim.IdleRate` | remaining | animation |
| `TurretAnim.FiringRate` | remaining | animation |
| `StartFacing` | remaining | needs the facing seam |
| `StartFacing.Random` | remaining | needs the facing seam |
| `SetTabBySelecting` | remaining | sidebar/UI |
| `RevealToAll.Radius` | remaining | map shroud |
| `AircraftDockingDir` | remaining | aircraft docking |
| `AircraftDockingDir.DefaultToPoseDir` (Art) | remaining | aircraft docking |
| `DeployFireDelay` | remaining | deploy |
| `PreProductionAnim*` (Art) | remaining | animation |
| `ProductionAnim*` (Art) | remaining | animation |
| `RoofProductionAnim*` (Art) | remaining | animation |
| `Refinery.UseNormalActiveAnim` (Art) | remaining | animation |
| `Academy.InfantryVeterancy` | model | `academy_veterancy` |
| `Academy.VehicleVeterancy` | model | `academy_veterancy` |
| `Academy.AircraftVeterancy` | model | `academy_veterancy` |
| `Academy.BuildingVeterancy` | model | `academy_veterancy` |
| `Academy.Country.Types.N` | model | per-country allow list |
| `Academy.Country.Ignore.N` | model | per-country ignore list |
| `AutoUpgrade` | remaining | placement |
| `AI.BasePlan.Rebuild` | remaining | AI |
| `SpyEffect.Custom` | remaining | spy infiltration |
| `SpyEffect.VictimSuperWeapon` | remaining | spy infiltration |
| `SpyEffect.InfiltratorSuperWeapon` | remaining | spy infiltration |
| `PlacementPreview` | remaining | rendering |
| `PlacementPreview.Shape` | remaining | rendering |
| `PlacementPreview.ShapeFrame` | remaining | rendering |
| `PlacementPreview.Offset` | remaining | rendering |
| `PlacementPreview.Remap` | remaining | rendering |
| `PlacementPreview.Palette` | remaining | rendering |
| `PlacementPreview.Translucency` | remaining | rendering |
| `IsAnimDelayedBurst` (Art) | remaining | animation |
| `ZShapePointMove.OnBuildup` (Art) | remaining | rendering |
| `CloningFacility` | remaining | Ares overlap (Ares 0.2 tag) |
| `Rubble.Intact` | remaining | Ares overlap (`ares_urban.cpp`) |
| `Rubble.Intact.Remove` | remaining | Ares overlap |
| `Tunnel` | remaining | Ares overlap (`ares_tunnel.cpp`); currently stored as bool |
| `EngineerRepairable` | remaining | Ares overlap |
| `UnitSell` | remaining | Ares overlap |

### 4.2 House keys and runtime features

| Key / feature | Status | Notes |
|---|---|---|
| `[House] RepairBaseNodes` | remaining | the only INI key HouseExt reads directly (`Nullable<bool>[3]`) |
| Unit power drain (`UnitPowerDrain`, `AI_Power_AffectedByEnhancers`, `AI_Power`) | remaining | needs the power seam; `enhance_power` is the reusable core |
| Refinery storage (`Refinery.UseStorage`, `Storage.TiberiumIndex`) | remaining | Ares overlap |
| Base-center recalculation / limbo delivery / `IgnoreForBaseCenter` | remaining | needs limbo tracking |
| Limbo tracking counters | remaining | host side table fields |
| Multiple-factory exclusion | model | count logic only; the speed formula stays in `FactoryClass::Build_Rate` |
| AI fire sale / all-to-hunt / team delay | remaining | AI |
| Force enemy targeting | remaining | AI |
| AI naval production | remaining | AI |
| AI power delta | remaining | AI |
| Unit-from-factory | remaining | production |
| Beacon order, combat alert, auto repair, free/force radar | remaining | mixed UI/AI |
| Placement (`Common`/`Combat` placing struct) | remaining | needs display/placement seam |

### 4.3 HouseType keys

| Key | Status | Notes |
|---|---|---|
| `Academy.AllowCountryFilter` | model | input of `academy_veterancy` |
| `EVATag` | remaining | EVA type registry |
| `AttachEffects` / `AttachEffects.AttachOnOwnerChange` | remaining | AttachEffect on owner change |
| `Crew` | remaining | survivor crew |
| `RevealHouses` | remaining | shroud |
| `DisguiseBlinkingVisibility` | remaining | rendering |

### 4.4 TechnoType / Rules / UnitType keys in scope

| Key | Status | Notes |
|---|---|---|
| `BuildLimitGroup.Types` | model | `build_limit_result` |
| `BuildLimitGroup.Nums` | model | `effective_build_limits` |
| `BuildLimitGroup.Factor` | model | per item and per group type |
| `BuildLimitGroup.ContentIfAnyMatch` | model | decision input (Rules default too) |
| `BuildLimitGroup.NotBuildableIfQueueMatch` | model | decision input (Rules default too) |
| `BuildLimitGroup.ExtraLimit.Types` | model | `effective_build_limits` |
| `BuildLimitGroup.ExtraLimit.Nums` | model | `effective_build_limits` |
| `BuildLimitGroup.ExtraLimit.MaxCount` | model | `effective_build_limits` |
| `BuildLimitGroup.ExtraLimit.MaxNum` | model | `effective_build_limits` |
| `FactoryPlant.Multiplier` | implemented | blended with the restricted plant product at cost/refund |
| `DropCrate` | remaining | crate spawning on death |
| `CrateGoodie.RerollChance` | remaining | crate goodie selection |
| `[CrateRules] CrateOnlyOnLand` | remaining | crate placement |
| `[CrateRules] UnitCrateVehicleCap` | remaining | crate placement |
| `[CrateRules] HealBaseNoScatter` | remaining | crate collection |
| `[CrateRules] FreeMCV.CreditsThreshold` | remaining | crate collection |
| `[General] BuildLimitGroup.ContentIfAnyMatch` | model | default input |
| `[General] BuildLimitGroup.NotBuildableIfQueueMatch` | model | default input |

## 5. Reconstructed engine anchors

From `vendor/ra2-decomp/data/manifest.csv` (gamemd addresses):

| Capability | Anchor |
|---|---|
| Multiple factory count | `HouseClass::Factory_Counter` `0x004FF8F0` (`src/house.cpp`); hooks patch `0x004FF9C9`, `0x004FFA99`, `0x00500910` |
| Factory lookup / production | `HouseClass::Fetch_Factory` `0x00500510`, `HouseClass::Set_Factory` `0x00500850`, `FactoryClass::Set` `0x004C9C70`, `FactoryClass::Build_Rate` `0x004C9FB0`, `FactoryClass::Cost_Per_Tick` `0x004CA180`, `FactoryClass::Total` `0x004CA670` |
| Power | `HouseClass::Power_Output` `0x004F6A00`, `Power_Drain` `0x004F6A10`, `Adjust_Power` `0x00501750`, `Recalc_Power_Drain` `0x00508C30`, `Adjust_House_Power` `0x00454CE0` |
| Prerequisites | `HouseClass::AI_Has_Prerequisites` `0x00505360` (Ares overlap) |
| Upgrade counting | `BuildingClass::Can_Upgrade` `0x00452670` |
| Placement / adjacency | `BuildingTypeClass::Legal_Placement` `0x00464AC0`, `BuildingTypeClass::Flush_For_Placement` `0x0045EE70` |
| Crate placement | `MapClass::PlaceRandomCrate` hook `0x0056BD8B`, `CellClass::GoodieCheck` hooks `0x00481BB8`, `0x00481C27`, `0x004821BD` |

## 6. Shared seams and dependencies

None of these were edited from this worktree (they are lead-owned):

1. **Host side table** (`port/include/ra2port/yr_ext_host.h`,
   `port/src/yr_ext_host.cpp`). This subsystem needs, at minimum:
   - House: non-MFB factory counters (5 ints), academy list, power-enhancer
     list, restricted factory-plant list.
   - BuildingType: the parsed INI fields above (a compact struct, not one
     member per saved class).
   All of it is host-side state, so no saved engine class changes.
2. **Fixup seam** (`yr/fixups.json`): the factory-count hooks
   (`0x4FF9C9`/`0x4FFA99`/`0x500910`), the power hooks (`0x508D8D`,
   `0x4F84D9`, `0x5025F0`, `0x502A80`) and the BuildLimitGroup hooks must be
   added as exact 1x rows and checked against Ares. No exact-address collision
   exists today for the four factory addresses above.
3. **Engine glue** (`yr/glue/yr_ext_engine.cpp`, `yr_ext_seam.cpp`): adapters
   from `BuildingTypeClass`/`HouseClass` pointers to the models, and the
   queue-removal side effect of `BuildLimitGroupUpgradeCheck`.
4. **Trackers** (`phobos/hook-status.json`, `phobos/feature-status.json`,
   `PHOBOS-HOOK-STATUS.md`, `PROGRESS.md`): lead-owned; statuses are proposed
   here but not written.

## 7. Next steps

1. Land the host-side House/BuildingType structs and the INI parser wiring;
   then an `integrated` batch that calls `yr_house.hpp` from the glue at the
   five factory/power/placement anchors.
2. Add the hooks to `yr/fixups.json` in one batch after exact-match and Ares
   overlap verification; route any shared line through `yr_ext_seam.cpp`.
3. Prioritise the highest-impact, lowest-risk rows: multiple-factory
   exclusion, factory-plant restrictions, academies, power enhancers, then the
   placement (`Adjacent.*`, `NoBuildAreaOnBuildup`) and BuildLimitGroup queue
   behaviour.
4. Keep UI/audio/animation rows (`DisplayIncome`, `PlacementPreview`,
   `TurretAnim.*`, grinding sounds) for a later UI batch; they need rendering
    and audio seams, not this one.
5. Crates need the crate-placement seam first (`MapClass::PlaceRandomCrate`,
   `CellClass::GoodieCheck`).

## 8. Test instructions

```
g++ -std=c++17 -Wall -Wextra -o yr_house_test.exe tests/yr_house_test.cpp
./yr_house_test.exe
```

Local result in this worktree: all checks passed. The CI host-test step in
`.github/workflows/android.yml` does not yet list this test; the exact patch is
one line next to `yr_lasertrail_test` plus `yr_house_test` in the ASan loop
(not edited here to avoid colliding with the other parallel subsystem
agents).

## Appendix: per-site hook inventory

Status is the current tracker state read from phobos/hook-status.json (unmapped = no entry). The capability matrix above is the authoritative classification; a site listed unmapped may still have its logic modelled in yr/glue/yr_house.hpp.

| Address | Phobos site | Kind | Hook | Tracker |
|---|---|---|---|---|
| 0x00413FD2 | src/Ext/BuildingType/Hooks.Academy.cpp:76 | hook | AircraftClass_Init_Academy | unmapped |
| 0x00415A7A | src/Ext/House/Hooks.cpp:441 | hook | AircraftClass_Mission_Retreat_PickEdgeCell | unmapped |
| 0x0042EB65 | src/Ext/BuildingType/Hooks.Placing.cpp:78 | hook | BaseClass_GetBaseNodeIndex_Rebuild | unmapped |
| 0x0042EB8E | src/Ext/BuildingType/Hooks.Placing.cpp:134 | hook | BaseClass_GetBaseNodeIndex_CheckValidBaseNode | unmapped |
| 0x00430C64 | src/Ext/House/Hooks.cpp:856 | hook | BeaconManagerClass_PlaceBeacon_RecordOrder | unmapped |
| 0x00430E5D | src/Ext/House/Hooks.cpp:855 | hook | BeaconManagerClass_PlaceBeacon_RecordOrder | unmapped |
| 0x0043131B | src/Ext/House/Hooks.cpp:830 | hook | BeaconManagerClass_DeleteBeacon_RecordOrder | unmapped |
| 0x004401BB | src/Ext/Building/Hooks.Production.cpp:5 | hook | BuildingClass_AI_PickWithFreeDocks | unmapped |
| 0x0044043D | src/Ext/BuildingType/Hooks.cpp:21 | hook | BuildingClass_AI_Temporaled_Chronosparkle_MuzzleFix | unmapped |
| 0x004408EB | src/Ext/BuildingType/Hooks.Upgrade.cpp:48 | hook | BuildingClass_Unlimbo_UpgradeBuildings | unmapped |
| 0x00440988 | src/Ext/BuildingType/Hooks.Upgrade.cpp:189 | hook | BuildingClass_Unlimbo_UpgradeAnims | unmapped |
| 0x004426DB | src/Ext/BuildingType/Hooks.cpp:375 | hook | BuildingClass_ReceiveDamage_DisableDamageSound | unmapped |
| 0x00442D34 | src/Ext/BuildingType/Hooks.Academy.cpp:86 | hook | BuildingClass_Init_Academy | unmapped |
| 0x00443CCA | src/Ext/Building/Hooks.Production.cpp:221 | hook | BuildingClass_KickOutUnit_AircraftType_Phobos | unmapped |
| 0x00444113 | src/Ext/House/Hooks.AINavalProduction.cpp:12 | hook | BuildingClass_ExitObject_NavalProductionFix1 | unmapped |
| 0x00444119 | src/Ext/Building/Hooks.Production.cpp:182 | hook | BuildingClass_KickOutUnit_UnitType_Phobos | unmapped |
| 0x00444131 | src/Ext/Building/Hooks.Production.cpp:197 | hook | BuildingClass_KickOutUnit_InfantryType_Phobos | unmapped |
| 0x00444137 | src/Ext/House/Hooks.AINavalProduction.cpp:29 | hook | BuildingClass_ExitObject_NavalProductionFix2 | unmapped |
| 0x004449FB | src/Ext/Building/Hooks.Production.cpp:233 | hook | BuildingClass_KickOutUnit_CloningVats | unmapped |
| 0x004451F8 | src/Ext/BuildingType/Hooks.Placing.cpp:872 | hook | BuildingClass_KickOutUnit_CleanUpAIBuildingSpace | unmapped |
| 0x004452F0 | src/Ext/BuildingType/Hooks.Placing.cpp:99 | hook | BuildingClass_KickOutUnit_CompleteUpgradeNode | unmapped |
| 0x0044531F | src/Ext/Building/Hooks.Production.cpp:209 | hook | BuildingClass_KickOutUnit_BuildingType_Phobos | unmapped |
| 0x00445639 | src/Ext/BuildingType/Hooks.Placing.cpp:125 | hook | BuildingClass_KickOutUnit_NoBaseNodeToDelete | unmapped |
| 0x00445905 | src/Ext/BuildingType/Hooks.Academy.cpp:18 | hook | BuildingClass_Remove_Academy | unmapped |
| 0x00446366 | src/Ext/BuildingType/Hooks.Academy.cpp:8 | hook | BuildingClass_Place_Academy | unmapped |
| 0x00446816 | src/Ext/BuildingType/Hooks.cpp:448 | hook | BuildingClass_Place_RevealToAll_UpdateSight | unmapped |
| 0x00448AB2 | src/Ext/BuildingType/Hooks.Academy.cpp:28 | hook | BuildingClass_SetOwningHouse_Remove_Academy | unmapped |
| 0x004491D5 | src/Ext/BuildingType/Hooks.Academy.cpp:38 | hook | BuildingClass_SetOwningHouse_Add_Academy | unmapped |
| 0x0044E826 | src/Ext/BuildingType/Hooks.cpp:412 | hook | BuildingClass_GetPowerOutput_Enhancer | unmapped |
| 0x004502F4 | src/Ext/Building/Hooks.Production.cpp:37 | hook | BuildingClass_Update_Factory_Phobos | unmapped |
| 0x00450319 | src/Ext/House/Hooks.AINavalProduction.cpp:42 | hook | BuildingClass_AI_Factory_NavalProductionFix | unmapped |
| 0x0045063F | src/Ext/House/Hooks.cpp:802 | hook | BuildingClass_UpdateRepairSell_PlayerAutoRepair | unmapped |
| 0x00451630 | src/Ext/BuildingType/Hooks.Upgrade.cpp:216 | hook | BuildingClass_CreateUpgradeAnims_AnimIndex | unmapped |
| 0x0045189D | src/Ext/BuildingType/Hooks.cpp:506 | hook | BuildingClass_PlayAnim_BlockPoweredAnims | unmapped |
| 0x00452678 | src/Ext/BuildingType/Hooks.Upgrade.cpp:31 | hook | BuildingClass_CanUpgrade_UpgradeBuildings | unmapped |
| 0x0045387A | src/Ext/BuildingType/Hooks.cpp:37 | hook | BuildingClass_FireOffset_Replace_MuzzleFix | unmapped |
| 0x00458623 | src/Ext/BuildingType/Hooks.cpp:52 | hook | BuildingClass_KillOccupiers_Replace_MuzzleFix | unmapped |
| 0x0045933D | src/Ext/BuildingType/Hooks.cpp:341 | hook | BuildingClass_BunkerSound | unmapped |
| 0x00459494 | src/Ext/BuildingType/Hooks.cpp:343 | hook | BuildingClass_BunkerSound | unmapped |
| 0x004595D9 | src/Ext/BuildingType/Hooks.cpp:342 | hook | BuildingClass_BunkerSound | unmapped |
| 0x0045DD04 | src/Ext/BuildingType/Hooks.Placing.cpp:1405 | hook | BuildingTypeClass_InitFoundationOutsides | unmapped |
| 0x0045E50C | src/Ext/BuildingType/Body.cpp:1058 | hook | BuildingTypeClass_CTOR | unmapped |
| 0x0045E732 | src/Ext/BuildingType/Body.cpp:1083 | hook | BuildingTypeClass_DTOR | unmapped |
| 0x0045EF3A | src/Ext/BuildingType/Hooks.Placing.cpp:545 | hook | BuildingTypeClass_FlushForPlacement_BuildableTerrain | unmapped |
| 0x00460285 | src/Ext/BuildingType/Hooks.cpp:6 | hook | BuildingTypeClass_LoadFromINI_Muzzle | unmapped |
| 0x00464749 | src/Ext/BuildingType/Hooks.Upgrade.cpp:133 | hook | BuildingTypeClass_ReadINI_PowerUpAnims | unmapped |
| 0x00464A49 | src/Ext/BuildingType/Body.cpp:1070 | hook | BuildingTypeClass_LoadFromINI | unmapped |
| 0x00465D40 | src/Ext/BuildingType/Hooks.cpp:154 | hook | BuildingTypeClass_IsVehicle | unmapped |
| 0x0047C640 | src/Ext/BuildingType/Hooks.Placing.cpp:253 | hook | CellClass_CanThisExistHere_IgnoreSomething | unmapped |
| 0x0047EEBC | src/Ext/BuildingType/Hooks.Placing.cpp:627 | hook | CellClass_DrawPlaceGrid_RecordCell | unmapped |
| 0x0047EFAE | src/Ext/BuildingType/Hooks.cpp:138 | hook | CellClass_Draw_It_SetPlacementGridTranslucency | unmapped |
| 0x00481BB8 | src/Misc/Hooks.Crates.cpp:44 | hook | CellClass_GoodieCheck_FreeMCV | unmapped |
| 0x00481C27 | src/Misc/Hooks.Crates.cpp:63 | hook | CellClass_GoodieCheck_UnitCrateVehicleCap | unmapped |
| 0x00481F9D | src/Misc/Hooks.Crates.cpp:96 | hook | CellClass_SpringCrate_RevealMap | unmapped |
| 0x004821BD | src/Misc/Hooks.Crates.cpp:75 | hook | CellClass_GoodieCheck_CrateGoodie | unmapped |
| 0x00482C61 | src/Misc/Hooks.Crates.cpp:110 | hook | CellClass_CollectCrate_HealBaseNoScatter | unmapped |
| 0x004A8F3E | src/Ext/BuildingType/Hooks.cpp:203 | hook | DisplayClass_BuildingProximityCheck_BeforeChecks | unmapped |
| 0x004A8FD7 | src/Ext/BuildingType/Hooks.cpp:236 | hook | DisplayClass_BuildingProximityCheck_BuildArea | unmapped |
| 0x004A9361 | src/Ext/BuildingType/Hooks.Placing.cpp:206 | jump | - | unmapped |
| 0x004AACD9 | src/Ext/BuildingType/Hooks.Placing.cpp:205 | jump | - | unmapped |
| 0x004AC534 | src/Ext/House/Hooks.cpp:99 | hook | DisplayClass_ComputeStartPosition_IllegalCoords | unmapped |
| 0x004AC6CA | src/Ext/House/Hooks.cpp:929 | hook | DisplayClass_SellModeControl_OwnedBuildingsOverride | unmapped |
| 0x004AC92A | src/Ext/House/Hooks.cpp:920 | hook | DisplayClass_RepairModeControl_OwnedBuildingsOverride | unmapped |
| 0x004AC9B2 | src/Ext/House/Hooks.cpp:873 | hook | MouseClass_ToggleBeaconMode_AllUsed | unmapped |
| 0x004ADE55 | src/Ext/BuildingType/Hooks.cpp:461 | hook | Sub_4ADCD0_RevealToAll_UpdateSight | unmapped |
| 0x004C7665 | src/Ext/BuildingType/Hooks.Placing.cpp:1147 | hook | EventClass_RespondToEvent_StopDeployInIdleEvent | unmapped |
| 0x004CA016 | src/Ext/Building/Hooks.Production.cpp:123 | jump | - | unmapped |
| 0x004CA05B | src/Ext/BuildingType/Hooks.Placing.cpp:851 | hook | FactoryClass_AbandonProduction_AbandonCurrentBuilding | unmapped |
| 0x004CA07A | src/Ext/Building/Hooks.Production.cpp:125 | hook | FactoryClass_AbandonProduction_Phobos | unmapped |
| 0x004CA0A1 | src/Ext/House/Hooks.AINavalProduction.cpp:95 | hook | FactoryClass_Abandon_NavalProductionFix | unmapped |
| 0x004DE60B | src/Ext/House/Hooks.cpp:157 | function_jump | - | unmapped |
| 0x004F6532 | src/Ext/House/Body.cpp:1258 | hook | HouseClass_CTOR | unmapped |
| 0x004F7371 | src/Ext/House/Body.cpp:1268 | hook | HouseClass_DTOR | unmapped |
| 0x004F7877 | src/Ext/BuildingType/Hooks.Upgrade.cpp:113 | hook | HouseClass_CanBuild_UpgradesInteraction_WithoutAres | unmapped |
| 0x004F7877 | src/Ext/BuildingType/Hooks.Upgrade.cpp:121 | apply | - | unmapped |
| 0x004F8361 | src/Ext/BuildingType/Hooks.Upgrade.cpp:93 | hook | HouseClass_CanBuild_UpgradesInteraction | unmapped |
| 0x004F8361 | src/Ext/BuildingType/Hooks.Upgrade.cpp:117 | apply | - | unmapped |
| 0x004F84D9 | src/Ext/House/Hooks.cpp:41 | hook | HouseClass_Update_RecheckUnitPower | unmapped |
| 0x004F8ACC | src/Ext/House/Hooks.cpp:598 | hook | HouseClass_Update_ResetTeamDelay | unmapped |
| 0x004F8B14 | src/Ext/House/Hooks.cpp:938 | hook | HouseClass_AI_OwnedBuildingsOverride | unmapped |
| 0x004F8DB1 | src/Ext/BuildingType/Hooks.Placing.cpp:1172 | hook | HouseClass_Update_CheckHangUpBuilding | unmapped |
| 0x004F9038 | src/Ext/House/Hooks.cpp:517 | hook | HouseClass_AI_Superweapons | unmapped |
| 0x004F90F0 | src/Ext/House/Hooks.AINavalProduction.cpp:160 | hook | HouseClass_AI_NavalProductionFix | unmapped |
| 0x004F91A4 | src/Ext/House/Hooks.AINavalProduction.cpp:115 | hook | HouseClass_AI_BuildingProductionCheck | unmapped |
| 0x004F9250 | src/Ext/House/Hooks.AINavalProduction.cpp:161 | hook | HouseClass_AI_NavalProductionFix | unmapped |
| 0x004F9BFC | src/Ext/House/Hooks.ForceEnemy.cpp:22 | hook | HouseClass_ClearForceEnemy | unmapped |
| 0x004FAB83 | src/Ext/BuildingType/Hooks.Placing.cpp:832 | hook | HouseClass_AbandonProductionOf_SkipMouseClear | unmapped |
| 0x004FB1EA | src/Ext/BuildingType/Hooks.Placing.cpp:656 | hook | HouseClass_UnitFromFactory_HangUpPlaceEvent | unmapped |
| 0x004FB339 | src/Ext/BuildingType/Hooks.Placing.cpp:810 | hook | HouseClass_UnitFromFactory_SkipMouseClear | unmapped |
| 0x004FB395 | src/Ext/BuildingType/Hooks.Placing.cpp:787 | hook | HouseClass_UnitFromFactory_SkipMouseReturn | unmapped |
| 0x004FB63A | src/Ext/House/Hooks.UnitFromFactory.cpp:5 | hook | HouseClass_UnitFromFactory_DisablingEVAUnitReady | unmapped |
| 0x004FB64B | src/Ext/House/Hooks.UnitFromFactory.cpp:13 | hook | HouseClass_UnitFromFactory_VoiceCreated | unmapped |
| 0x004FB6FC | src/Ext/House/Hooks.AINavalProduction.cpp:172 | hook | HouseClass_JustBuilt_NavalProductionFix | unmapped |
| 0x004FD166 | src/Ext/House/Hooks.cpp:73 | hook | HouseClass_RecalcCenter_SetContext | unmapped |
| 0x004FD1CD | src/Ext/House/Hooks.cpp:83 | hook | HouseClass_RecalcCenter_LimboDelivery | unmapped |
| 0x004FD463 | src/Ext/House/Hooks.cpp:82 | hook | HouseClass_RecalcCenter_LimboDelivery | unmapped |
| 0x004FD538 | src/Ext/BuildingType/Hooks.Placing.cpp:32 | hook | HouseClass_AIHouseUpdate_CheckAIBaseCenter | unmapped |
| 0x004FD616 | src/Ext/House/Hooks.cpp:705 | hook | HouseClass_UpdateAI_DontAngerOnAlly | unmapped |
| 0x004FD635 | src/Ext/House/Hooks.cpp:716 | hook | HouseClass_UpdateAI_DistCalcFix | unmapped |
| 0x004FD772 | src/Ext/House/Hooks.ForceEnemy.cpp:23 | hook | HouseClass_ClearForceEnemy | unmapped |
| 0x004FD77C | src/Ext/House/Hooks.cpp:507 | hook | HouseClass_ExpertAI_Superweapons | unmapped |
| 0x004FD8F7 | src/Ext/House/Hooks.cpp:576 | hook | HouseClass_UpdateAI_OnLastLegs | unmapped |
| 0x004FE0A3 | src/Ext/House/Hooks.AINavalProduction.cpp:150 | hook | HouseClass_AI_RaiseMoney_NavalProductionFix | unmapped |
| 0x004FE713 | src/Ext/House/Hooks.AIPower.cpp:14 | hook | HouseClass_AI_BaseConstructionUpdate_AIPower | unmapped |
| 0x004FF9C9 | src/Ext/House/Hooks.cpp:543 | hook | HouseClass_ExcludeFromMultipleFactoryBonus | unmapped |
| 0x004FFA99 | src/Ext/House/Hooks.cpp:542 | hook | HouseClass_ExcludeFromMultipleFactoryBonus | unmapped |
| 0x00500910 | src/Ext/House/Hooks.cpp:561 | hook | HouseClass_GetFactoryCount | unmapped |
| 0x0050114D | src/Ext/House/Body.cpp:1277 | hook | HouseClass_InitFromINI | unmapped |
| 0x005025F0 | src/Ext/House/Hooks.cpp:16 | hook | HouseClass_RegisterGain | unmapped |
| 0x00502A80 | src/Ext/House/Hooks.cpp:17 | hook | HouseClass_RegisterGain | unmapped |
| 0x005047D0 | src/Ext/House/Hooks.ForceEnemy.cpp:3 | hook | HouseClass_UpdateAngerNodes_SetForceEnemy | unmapped |
| 0x00508D45 | src/Ext/House/Hooks.AIPower.cpp:7 | hook | HouseClass_UpdatePower_BeforeDrainClamp | unmapped |
| 0x00508D8D | src/Ext/House/Hooks.cpp:29 | hook | HouseClass_UpdatePower_AfterBuildings | unmapped |
| 0x00508E17 | src/Ext/House/Hooks.cpp:675 | hook | HouseClass_UpdateRadar_FreeRadar | unmapped |
| 0x0050ACAF | src/Ext/House/Hooks.AIPower.cpp:64 | hook | HouseClass_AITakeover_AIPower | unmapped |
| 0x0050AEBD | src/Ext/House/Hooks.AIPower.cpp:63 | hook | HouseClass_AITakeover_AIPower | unmapped |
| 0x0050B669 | src/Ext/House/Hooks.cpp:492 | hook | HouseClass_ShouldDisableCameo_GreyCameo | unmapped |
| 0x0050BF60 | src/Ext/House/Hooks.cpp:726 | hook | HouseClass_CalculateCostMultipliers | unmapped |
| 0x00511635 | src/Ext/HouseType/Body.cpp:80 | hook | HouseTypeClass_CTOR_1 | unmapped |
| 0x00511643 | src/Ext/HouseType/Body.cpp:88 | hook | HouseTypeClass_CTOR_2 | unmapped |
| 0x0051214F | src/Ext/HouseType/Body.cpp:105 | hook | HouseTypeClass_LoadFromINI | unmapped |
| 0x0051215A | src/Ext/HouseType/Body.cpp:104 | hook | HouseTypeClass_LoadFromINI | unmapped |
| 0x005127CF | src/Ext/HouseType/Body.cpp:96 | hook | HouseTypeClass_DTOR | unmapped |
| 0x00517D57 | src/Ext/BuildingType/Hooks.Academy.cpp:48 | hook | InfantryClass_Init_Academy | unmapped |
| 0x00535005 | src/Ext/HouseType/Hooks.cpp:5 | hook | ScenarioClass_LoadSide_SetEVAIndex | unmapped |
| 0x00536FA0 | src/Ext/House/Hooks.cpp:775 | hook | ToggleRepariModeCommandClass_Execute_PlayerAutoRepair | unmapped |
| 0x005684B1 | src/Ext/BuildingType/Hooks.Placing.cpp:460 | hook | MapClass_PlaceDown_BuildableTerrain | unmapped |
| 0x0056BD8B | src/Misc/Hooks.Crates.cpp:3 | hook | MapClass_PlaceRandomCrate_Sampling | unmapped |
| 0x005885D1 | src/Ext/BuildingType/Hooks.Placing.cpp:153 | hook | MapClass_BuildingToFirestormWall_SkipExtraWalls | unmapped |
| 0x00588664 | src/Ext/BuildingType/Hooks.Placing.cpp:1047 | hook | MapClass_BuildingToFirestormWall_DisableWhenHaveTechnos | unmapped |
| 0x005887C1 | src/Ext/BuildingType/Hooks.Placing.cpp:179 | hook | MapClass_BuildingToWall_SkipExtraWalls | unmapped |
| 0x00588873 | src/Ext/BuildingType/Hooks.Placing.cpp:1033 | hook | MapClass_BuildingToWall_DisableWhenHaveTechnos | unmapped |
| 0x005F5416 | src/Ext/BuildingType/Hooks.cpp:171 | hook | ObjectClass_ReceiveDamage_CanC4DamageRounding | unmapped |
| 0x005FC49C | src/Ext/BuildingType/Hooks.Placing.cpp:518 | hook | OverlayClass_CTOR_CustomTerrainWall | unmapped |
| 0x005FD2B6 | src/Ext/BuildingType/Hooks.Placing.cpp:491 | hook | OverlayClass_Unlimbo_SkipTerrainCheck | unmapped |
| 0x0065E6DB | src/Ext/House/Hooks.cpp:411 | hook | HouseClass_SendParadrop_PickEdgeCell | unmapped |
| 0x0065E73A | src/Ext/House/Hooks.cpp:429 | hook | HouseClass_SendParadrop_PlaceAircraft | unmapped |
| 0x0065E881 | src/Ext/House/Hooks.cpp:381 | hook | HouseClass_SendAirstrike_PickEdgeCell | unmapped |
| 0x0065E997 | src/Ext/House/Hooks.cpp:399 | hook | HouseClass_SendAirstrike_PlaceAircraft | unmapped |
| 0x0065EB2D | src/Ext/House/Hooks.cpp:351 | hook | HouseClass_SendSpyPlane_PickEdgeCell | unmapped |
| 0x0065EB8D | src/Ext/House/Hooks.cpp:369 | hook | HouseClass_SendSpyPlane_PlaceAircraft | unmapped |
| 0x006656B3 | src/Misc/Hooks.Crates.cpp:42 | patch | - | unmapped |
| 0x00687B18 | src/Ext/House/Hooks.cpp:123 | hook | ScenarioClass_ReadINI_StartTracking | unmapped |
| 0x0068AD0C | src/Ext/HouseType/Hooks.cpp:26 | hook | ScenarioClass_ReadMap_SetEVAIndex | unmapped |
| 0x006A5395 | src/Ext/House/Hooks.cpp:761 | hook | SidebarClass_InitIO_InitRepairButton | unmapped |
| 0x006A78F6 | src/Ext/House/Hooks.cpp:784 | hook | SidebarClass_Update_ToggleRepair | unmapped |
| 0x006A7AE1 | src/Ext/House/Hooks.cpp:793 | hook | SidebarClass_Update_RepairButton | unmapped |
| 0x006A8E34 | src/Ext/BuildingType/Hooks.Placing.cpp:1391 | hook | StripClass_Update_AutoBuildBuildings | unmapped |
| 0x006D504C | src/Ext/BuildingType/Hooks.Placing.cpp:1308 | hook | TacticalClass_DrawPlacement_DrawPlacingPreview | unmapped |
| 0x006D528A | src/Ext/BuildingType/Hooks.cpp:68 | hook | TacticalClass_DrawPlacement_PlacementPreview | unmapped |
| 0x006D57C1 | src/Ext/BuildingType/Hooks.Placing.cpp:441 | hook | TacticalClass_DrawLaserFencePlacement_BuildableTerrain | unmapped |
| 0x006D5A9D | src/Ext/BuildingType/Hooks.Placing.cpp:1019 | hook | TacticalClass_DrawFirestormWallGrid_DisableWhenHaveTechnos | unmapped |
| 0x006D5D38 | src/Ext/BuildingType/Hooks.Placing.cpp:1005 | hook | TacticalClass_DrawOverlayWallGrid_DisableWhenHaveTechnos | unmapped |
| 0x006F6BC9 | src/Ext/House/Hooks.cpp:160 | hook | TechnoClass_Limbo_AddTracking | unmapped |
| 0x006F6D85 | src/Ext/House/Hooks.cpp:175 | hook | TechnoClass_Unlimbo_RemoveTracking | unmapped |
| 0x006FD183 | src/Ext/BuildingType/Hooks.cpp:302 | hook | TechnoClass_RearmDelay_BuildingOccupyROFMult | unmapped |
| 0x006FD1C7 | src/Ext/BuildingType/Hooks.cpp:320 | hook | TechnoClass_RearmDelay_BuildingBunkerROFMult | unmapped |
| 0x006FE3F1 | src/Ext/BuildingType/Hooks.cpp:277 | hook | TechnoClass_FireAt_OccupyDamageBonus | unmapped |
| 0x006FE421 | src/Ext/BuildingType/Hooks.cpp:288 | hook | TechnoClass_FireAt_BunkerDamageBonus | unmapped |
| 0x007015C9 | src/Ext/House/Hooks.cpp:198 | hook | TechnoClass_Captured_UpdateTracking | unmapped |
| 0x0070272E | src/Ext/BuildingType/Hooks.cpp:377 | hook | BuildingClass_ReceiveDamage_DisableDamageSound | unmapped |
| 0x00702777 | src/Ext/BuildingType/Hooks.cpp:376 | hook | BuildingClass_ReceiveDamage_DisableDamageSound | unmapped |
| 0x00707D40 | src/Ext/HouseType/Hooks.cpp:40 | hook | TechnoClass_GetCrew_NationalOverride | unmapped |
| 0x0071F003 | src/Ext/House/Hooks.AINavalProduction.cpp:189 | hook | TEventClass_Execute_NavalProductionFix | unmapped |
| 0x00735678 | src/Ext/BuildingType/Hooks.Academy.cpp:58 | hook | UnitClass_Init_Academy | unmapped |
| 0x0073946C | src/Ext/BuildingType/Hooks.Placing.cpp:1057 | hook | UnitClass_TryToDeploy_CleanUpDeploySpace | unmapped |
| 0x00739889 | src/Ext/BuildingType/Hooks.Placing.cpp:22 | hook | UnitClass_TryToDeploy_AISetBaseCenter | unmapped |
| 0x0073E474 | src/Ext/House/Hooks.cpp:49 | hook | UnitClass_Unload_Storage | unmapped |
| 0x0073F5A7 | src/Ext/BuildingType/Hooks.cpp:425 | hook | UnitClass_IsCellOccupied_UnlimboDirection | unmapped |
| 0x0073FF8F | src/Ext/BuildingType/Hooks.Placing.cpp:1134 | hook | UnitClass_MouseOverObject_ShowDeployCursor | unmapped |
| 0x00740A11 | src/Ext/BuildingType/Hooks.Placing.cpp:12 | hook | UnitClass_Mission_Guard_AIAutoDeployMCV | unmapped |
| 0x0074689B | src/Ext/BuildingType/Hooks.Academy.cpp:59 | hook | UnitClass_Init_Academy | unmapped |
| 0x007E3FB4 | src/Ext/House/Hooks.cpp:158 | function_jump | - | mapped |
