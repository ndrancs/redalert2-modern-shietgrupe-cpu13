# AI / Scripting subsystem (Phobos + Ares)

Scope: `src/Ext/Team`, `src/Ext/TeamType`, `src/Ext/Script`, `src/Ext/Mission`,
`src/Ext/Trigger`, `src/Ext/TEvent`, `src/Ext/TAction`, `src/Ext/Event`,
`src/Ext/Scenario`, and the AI hooks that live in `src/Misc/Hooks.BugFixes.cpp`.

Sources read for this audit:

- Phobos, pinned `6878a4949cc54e19cf998b7b7656091779485d0f` (`.reference/Phobos`),
  its `docs/AI-Scripting-and-Mapping.md` and the source files above.
- Ares, pinned `2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295` (`E:\Temp\ra2yr-ares-2bbe99d`),
  read only (BSD-4-Clause; never merged).
- `vendor/ra2-decomp` for the reconstructed engine anchors.
- This worktree's `phobos/hooks.json`, `phobos/hook-status.json`,
  `ares/fixups-summary.json`, `yr/ext_overlap.json`, `yr/fixups.json`.

## 1. Inventory

`phobos/hooks.json` lists the pinned tree's sites. The subsystem's files own:

| File (Phobos) | Sites | What |
|---|---:|---|
| `src/Ext/Event/Body.cpp` | 4 | extended event kinds, event data sizes |
| `src/Ext/Event/Hooks.cpp` | 44 | 42 `EventClass_OutList_MakeRoom` capacity checks, one replay, one planning-order cap |
| `src/Ext/Scenario/Body.cpp` | 8 | scenario extension lifetime, save/load, INI, per-frame trackers |
| `src/Ext/Scenario/Hooks.Variables.cpp` | 14 | local/global variable read/write/carry-over, SkipMapSelect |
| `src/Ext/Scenario/Hooks.Waypoints.cpp` | 19 | the scenario waypoint map |
| `src/Ext/Scenario/Hooks.cpp` | 4 | missionmd loading screen/briefing, `<Player @ X>` owner |
| `src/Ext/Script/Hooks.cpp` | 11 | team AI entry, script node read, chrono SW fixes, infantry capture fix |
| `src/Ext/TAction/Hooks.cpp` | 9 | action dispatcher, build-at fix, anim-at fix, retint fix, in-game movie |
| `src/Ext/TEvent/Hooks.cpp` | 7 | event dispatcher, flags, persistable, spy events |
| `src/Ext/Team/Body.cpp` | 2 | team extension lifetime |
| `src/Ext/Team/Hooks.cpp` | 6 | transport loading, member matching, liberate/recruit |
| `src/Ext/TeamType/Body.cpp` | 4 | team type extension lifetime + INI |
| `src/Ext/TeamType/Hooks.cpp` | 1 | paratroop plane |
| `src/Ext/Trigger/Hooks.cpp` | 7 | `<Player @ X>` trigger owners, local/global set events |
| **subtotal** | **140** | 135 hooks, 4 jumps, 1 function jump |
| `src/Misc/Hooks.BugFixes.cpp` (AI hooks) | 5 | AI trigger upgrades, naval transports, script reachability, team veterancy |
| **total** | **145** | |

None of these 145 sites has an entry in `phobos/hook-status.json`: they are all
at the default `mapped` state (audited, not ported). The two files that hold
repeated sites are `EventClass_OutList_MakeRoom` (42 x86 capacity checks of one
ring buffer) and `TActionClass_Retint_LightSourceFix` (3 colour writes of one
fix).

## 2. What already exists in the port

- `yr/fixups.json`: `MissionClass::Current_Mission_Control` (P44, the
  `MISSION_NONE` record), `TeamClass::AI`'s `INVOKE_YR` cast (P64), and the
  sidebar `Yr_Queue_Five_Add` event path (Y8). Nothing else in this subsystem.
- `yr/glue/yr_harness.cpp` reads `Teams[i]` only for the game setup, not AI.
- No file under `yr/glue/` implements any AI/scripting extension yet.
- Ares lane (`ares/`): the pinned Ares tree has 1368 rows; the ones in this
  subsystem's engine files are `team.cpp` 7, `tevent.cpp` 8, `taction.cpp` 9,
  `event.cpp` 4, `scenario.cpp` 6, `aitrig.cpp` 2, plus `house.cpp` 82 and
  `super.cpp` 52. `yr/ext_overlap.json` currently owns no AI rows.

## 3. Ares overlap (do not duplicate)

Ares' own AI/trigger implementation lives in `src/ares_trigger.cpp`,
`src/ares_swai.cpp`, `src/ares_house.cpp` and the `house.cpp` / `super.cpp`
rows. It already provides, in the combined build:

- Ares trigger events 60/61 and 62-88, and Ares trigger actions
  (Activate/DeactivateFirestorm 92/93, AuxiliaryPower 146, KillDriversOf 147,
  SetEVAVoice 148, SetGroup 149).
- Team script actions 64 GarrisonStructure, 65 AuxiliaryPower, 66 KillDrivers,
  67 TakeVehicles, 70 DisableWeapons.
- `TEventClass` attach flags and persistable for Ares events, `TActionClass`
  modes/flags, `<Player @ X>` resolution in event house parameters
  (`resolve_house`), AI trigger side indices and superweapon AI targeting.

Phobos re-implements some of the same concepts (for example `<Player @ X>` for
pre-placed objects and trigger owners, and its own variable events). The rule
is one implementation per behaviour:

- `<Player @ X>`: Ares resolves it in `TEventClass` house parameters.
  Phobos resolves it for trigger type owners and pre-placed object owners
  (`GetHouseIndexFromName_PlayerAtX` 0x50C186, `TriggerTypeClass_ReadINI_PlayerAtX`
  0x727292, `TriggerClass_Logic_PlayerAtX` 0x72652D/0x7265F7,
  `TriggerClass_CTOR_PlayerAtX` 0x725FC7, `TriggerClass_Destroy_PlayerAtX` 0x726727).
  Keep Phobos' owner mapping, but it must use the same
  `HouseClass::GetPlayerAtFromString` / `FindByPlayerAt` helpers as Ares.
- Superweapon AI: Phobos' `AIChronoSphereSW` / `AIChronoWarpSW` should feed
  `HouseExt::GetAIChronoshiftSupers`, which the ChronoShift hooks replace; Ares'
  `SW.AITargeting` chooses targets for the same launches. One seam decides the
  super and one launches it.

### Exact hook collisions (blockers)

| Phobos site | Ares row | Effect |
|---|---|---|
| `0x6E9443` `TeamClass_AI` | `src/team.cpp` row 614, Antares `TeamClass_Update` 0x6E9443 (`ScriptExt::Handled`) | **Same bytes.** Phobos' force-jump + `ProcessAction` and Ares' script actions 64-70 must be one seam. |
| `0x71F9C0` `TEventClass_GetStateB_SpyEvent` | `src/tevent.cpp` row 609, Antares `TEventClass_Persistable` 0x71F9C0 (`TEventExt::GetPersistable`) | **Same bytes.** Phobos' spy-event state and Ares' persistable answer must be one seam. |

Adjacent, same function, no byte overlap (keep both, order by address):

| Phobos site | Ares row | Note |
|---|---|---|
| `0x71E940` `TEventClass_Execute` (5 bytes) | `0x71E949` `TEventClass_HasOccured` | Phobos ends at 0x71E945; Ares starts at 0x71E949. |
| `0x6DD8B0` `TActionClass_Execute` (6 bytes) | `0x6DD8D7` `TActionClass_Execute` | Phobos ends at 0x6DD8B6. |
| `0x4C6CC8` `Networking_RespondToEvent` (5 bytes) | `0x4C6CCD` `Networking_RespondToEvent` | Exactly back to back. |

### Proposed seam patches (not applied: the seam files are the lead's)

`TeamClass::AI` one entry (replaces both rows):

```
// yr/glue/yr_ext_seam.cpp, called from the single 0x6E9443 row
void YR_Ext_Team_AI(TeamClass *team)
{
    // Phobos timed force jump first: it may end the step before any action.
    if (Yr_Team_ForceJump(team)) return;         // Ext/Team ForceJump fields
    ScriptExt::ProcessAction(team);              // Phobos 10000+ actions
#if RA2_HAVE_ARES
    ares::team_script(team, mission, argument);   // Ares 64-70; disjoint numbers
#endif
}
```

`TEventClass` persistable one entry (replaces both rows):

```
bool YR_Ext_TEvent_Persistable(TEventClass *event)
{
    if (ext::is_extended_trigger_event(event->EventKind)) return true;  // Phobos
#if RA2_HAVE_ARES
    if (ares::enabled) return ares::event_persistable(event);           // Ares
#endif
    return event->GetStateB();                                          // engine
}
```

Ares overlap indices for `yr/ext_overlap.json` (when the seam lands):
`src/team.cpp` row 614 and `src/tevent.cpp` row 609, both with
`"owner": "YR_Ext_Team_AI"` / `"YR_Ext_TEvent_Persistable"`.

## 4. Capability matrix

Status legend: `mapped` = audited, anchor known, not ported; `implemented` =
code exists in this tree but is not wired; `integrated` = wired; `host_tested` =
host test compiled and run by CI; `gameplay_validated` = P5 device; `unsupported`
with a reason. Ares-owned behaviour is marked "Ares" and must not be re-done.

### 4.1 Script actions (`Ext/Script`, aimd.ini `[ScriptType]`)

| Capability / action | Phobos source | Engine anchor | Ares | Status | Notes |
|---|---|---|---|---|---|
| `24` Play speech | `Body.cpp` PlaySpeech | `TeamClass::AI` team.cpp:321, `VoxClass` | no | mapped | needs the Vox seam only. |
| `10000-10017` attack actions (18) | Mission.Attack.cpp | `TeamClass::AI`, `TechnoClass::Array`, `MissionControl` | no | mapped | depends on FootExt `LastKillWasTeamTarget`, TechnoTypeExt `TargetZoneScanType`/`VHPScan`, Rules `AITargetTypes`. Model: `script_action_range`. |
| `10050-10061` move actions (12) | Mission.Move.cpp | `TeamClass::Coordinate_Move` team.cpp:1104 | no | mapped | same dependencies; `move_mission_end` modelled. |
| `10100` timed area guard | `Body.cpp` ExecuteTimedAreaGuardAction | `TeamClass::AI` team.cpp:321 (team timer in its saved state) | no | mapped | the timer is part of TeamClass' state; decomp field names differ from YRpp's. |
| `10101` wait for full ammo | WaitUntilFullAmmoAction | `FootClass::Ammo`, `AircraftClass` | no | mapped | |
| `10102` gather around leader | Mission_Gather_NearTheLeader | `TeamClass::Fetch_A_Leader` team.cpp:134 | no | mapped | `ForceJumpState`-style state model. |
| `10103` load into transports | LoadIntoTransports | `FootClass::Passengers` | no | mapped | |
| `10104` chronoshift to enemy base | ChronoshiftToEnemyBase | `SuperClass::Launch` super.cpp:594 | Ares SW AI | mapped | shares the HouseExt chrono seam. |
| `10105` repair at waypoint | RepairToWarpoint | `BuildingClass`, `InfantryClass::Capture` | no | mapped | depends on BuildingTypeExt `EngineerRepairable`/Rubble. |
| `12000` wait if no target | WaitIfNoTarget | team ext state | no | mapped | |
| `12001` modify target distance | SetCloseEnoughDistance | team ext state | no | mapped | |
| `12002` move end mode | SetMoveMissionEndMode | team ext state | no | mapped | `move_mission_end` modelled. |
| `14000-14003` trigger weight utility | Body.cpp | `AITriggerTypeClass::Record_Success/Failure` aitrig.cpp:1021/1045 | Ares AI trigger rows | mapped | one seam with Ares' AI trigger weight code. |
| `14004` force OnlyTargetHouseEnemy | ForceGlobalOnlyTargetHouseEnemy | `HouseExt` (house.cpp:1130 `HouseClass::AI`) | Ares house rows | mapped | needs HouseExt. |
| `16000/16001` timed jumps | Set_ForceJump_Countdown | `TeamClass::AI` 0x6E9443 | **collides** | mapped | `ForceJumpState` modelled; seam in section 3. |
| `16002` stop timed jumps | Stop_ForceJump_Countdown | same | **collides** | mapped | same seam. |
| `16003` random skip | SkipNextAction | `ScenarioClass::Random` | no | implemented | `skip_next_action` in `yr_aiext.hpp`. |
| `16004` pick random script | PickRandomScript | `ScriptTypeClass` script.cpp:196 | no | mapped | reads `[AIScriptsList]` (RulesExt). |
| `16005` jump back to previous script | JumpBackToPreviousScript | `TeamExt::PreviousScriptList` | no | mapped | save/load of the list needed. |
| `18000-18071` variable edits (72) | VariablesHandler | ScenarioClass variable tables | no | implemented (ops) | 12 ops, 6 comparisons modelled; the scenario variable table is the seam. |
| `ScriptActionNode::Read` building-name target | Hooks.cpp:150 | `ScriptTypeClass::Read_INI` script.cpp:196 | no | implemented | `script_target` models the scan offsets. |
| `TeamClass_AI_MoveToCell` NewINIFormat divisor | Hooks.cpp:56 | `TeamClass` mission `MOVE_CELL` team.cpp:1409 | no | mapped | plain arithmetic; engine cell format. |
| AttackFocus capture/infiltrate fixes | Hooks.cpp:200, 221 | `TeamClass::Attack_Focus` | no | mapped | bugfix, not a new feature. |

### 4.2 Teams (`Ext/Team`, `Ext/TeamType`)

| Capability / INI key | Phobos source | Engine anchor | Ares | Status | Notes |
|---|---|---|---|---|---|
| `[General] SetRecruitableOnLiberate`, `[TeamType] SetRecruitableOnLiberate` | TeamType/Body.cpp, Team/Hooks.cpp:154 | `TeamClass::Remove` team.cpp:738 | no | implemented (read) | `load_teamtype_ext` / `recruitable_on_liberate` modelled. |
| `[TeamType] ParaDropAircraft` | TeamType/Hooks.cpp | `TeamTypeClass::Create_One_Of` teamtype.cpp:151, dropship | Ares droppod | mapped | one droppod seam with Ares. |
| `[TechnoType] TeamMember.ConsideredAs` | Team/Hooks.cpp:62,87,113,127 | `TeamClass::Can_Add` team.cpp:658, `AddMember` 622, `Remove` 738 | no | implemented (match) | `team_member_matches` modelled; list read from TechnoTypeExt. |
| Team member transport loading fix (actions 7/80/107) | Team/Hooks.cpp:7 | `TeamTypeClass` `Create_Members` | Ares opentopped | mapped | needs `ScenarioExt::RegisterAutoDeath` (Techno `AutoDeath`) and `Passengers`. |
| Team extension lifetime (`TeamClass_CTOR` 0x6E8B46, `DTOR` 0x6E8EC6) | Team/Body.cpp | `TeamClass` ctor/dtor | no | mapped | side table in `yr_ext_host`. |
| TeamType extension lifetime + INI (4 sites) | TeamType/Body.cpp | `TeamTypeClass::Read_INI` teamtype.cpp:331 | no | mapped | |

### 4.3 Trigger events (`Ext/TEvent`)

| Capability / event | Phobos source | Engine anchor | Ares | Status | Notes |
|---|---|---|---|---|---|
| `500-535` variable comparisons (36) | TEvent/Body.cpp | `TEventClass::operator()` tevent.cpp:95 | Ares has its own 60-88 range, not these | implemented (compare) | `variable_compare`, `variable_event_comparison`, `variable_event_operands` modelled. |
| `600` shield broken | TEvent/Body.cpp | `ShieldClass` (port `yr_shield.hpp`) | no | mapped | shield subsystem is already ported. |
| `601-602` house owns / does not own techno | TEvent/Body.cpp | `HouseClass` arrays, `CountOwnedNow` | Ares events 81/82 (different parameter) | mapped | do not duplicate Ares 81/82. |
| `604-605` cell has techno / AITargetTypes list | TEvent/Body.cpp | `TechnoClass`, `[AITargetTypes]` | no | mapped | depends on RulesExt lists. |
| `606` AttachEffect attached | TEvent/Body.cpp | `TechnoExt::HasAttachedEffects` | no | mapped | depends on AttachEffect (ported) and its notify path. |
| `TEventClass_Execute` dispatcher 0x71E940 | TEvent/Hooks.cpp:5 | tevent.cpp:95 | adjacent 0x71E949 | mapped | see section 3. |
| `GetFlags` 0x7271F9, `BuildINIEntry` 0x71F3FE, `Persistable` 0x726577 | TEvent/Hooks.cpp | tevent.cpp:364/384 | Ares GetFlags/Persistable | implemented (flags) | `trigger_event_attach_flags`, `trigger_event_ini_entry_type`, `trigger_event_persistable` modelled. |
| `GetStateB` spy event 0x71F9C0 | TEvent/Hooks.cpp:67 | `TEventClass::GetStateB` | **collides** 0x71F9C0 | mapped | exact collision; seam in section 3. |
| SpyAsInfantry/SpyAsHouse 0x71ECE1/0x71ED5E | TEvent/Hooks.cpp:84/85 | `TriggerClass` spy events | Ares spy rows | mapped | coordinate with Ares' spy trigger events. |

### 4.4 Trigger actions (`Ext/TAction`)

| Capability / action | Phobos source | Engine anchor | Ares | Status | Notes |
|---|---|---|---|---|---|
| `500` Save game | TAction/Body.cpp | save system (`original_save.cpp`) | no | mapped | needs the port's save path and a spawner for multiplayer. |
| `501` Edit variable | TAction/Body.cpp | Scenario variables | no | implemented (ops) | shared `variable_apply`. |
| `502` Generate random number | TAction/Body.cpp | `ScenarioClass::Random` | no | mapped | |
| `503` Print variable | TAction/Body.cpp | `MessageListClass` | no | mapped | |
| `504` Binary operation | TAction/Body.cpp | Scenario variables | no | implemented (ops) | shared `variable_apply`. |
| `505/506` fire SW at location/waypoint | TAction/Body.cpp | `SuperClass::Launch` super.cpp:594 | Ares SW AI | mapped | one superweapon seam with Ares. |
| `510` toggle MCV redeploy | TAction/Body.cpp | `GameModeOptionsClass` | no | mapped | also scenario `MCVRedeploys`. |
| `511` undeploy to waypoint | TAction/Body.cpp | `BuildingClass::Sell`, `SetArchiveTarget` | no | mapped | depends on waypoint map + HouseExt limbo list. |
| `512` follower index | TAction/Body.cpp | `UnitClass::FollowerCar` | no | mapped | |
| `513` mission timer | TAction/Body.cpp | `ScenarioExt::MissionTimer_*` + UI | no | mapped | rendering is a UI dependency. |
| `600` configure drop crate | TAction/Body.cpp | TechnoExt crate fields | no | mapped | crate subsystem dependency. |
| `606/607` edit/clear anger node | TAction/Body.cpp | `HouseClass::AngerNodes` house.cpp | Ares anger rows (house.cpp) | mapped | one seam with Ares' anger code. |
| `608` force enemy | TAction/Body.cpp | `HouseExt::ForceEnemyIndex` | Ares house rows | mapped | HouseExt seam. |
| `609` radar mode | TAction/Body.cpp | `HouseClass::RecheckRadar` | Ares radar rows | mapped | coordinate with Ares' radar fixes. |
| `610` team delay | TAction/Body.cpp | `HouseClass::TeamDelayTimer` | no | mapped | plus dynamic `TeamDelays` (not yet read by our Rules). |
| `611` next scenario | TAction/Body.cpp | `ScenarioClass::NextScenario` | no | mapped | campaign flow; depends on SkipMapSelect. |
| `800-802` banners | TAction/Body.cpp | `BannerClass` (new class) | no | mapped | **blocked**: BannerClass is not ported; depends on UI/drawing. |
| `125` Build At fix | TAction/Hooks.cpp:26 | taction.cpp `TAction_CREATE_BUILDING` | Ares building rows | mapped | engine-level; coordinate with Ares' building fixes. |
| `41` Play anim at fix | TAction/Hooks.cpp:109 | taction.cpp | Ares anim rows | mapped | depends on Anim owner/`IsInert`. |
| Retint light source fix (3 sites) | TAction/Hooks.cpp:77-79 | `LightSourceClass` | Ares light rows | mapped | one fix, three colour writes. |
| In-game movie in non-campaign (2 jumps) | TAction/Hooks.cpp:124 | movie action | no | mapped | |
| `TActionClass_Execute` dispatcher 0x6DD8B0 | TAction/Hooks.cpp:6 | taction.cpp:388 | adjacent 0x6DD8D7 | mapped | see section 3. |

### 4.5 Scenario, variables, waypoints and mapping

| Capability / INI key | Phobos source | Engine anchor | Ares | Status | Notes |
|---|---|---|---|---|---|
| Unlimited scenario waypoint map, `[Waypoints]` | Scenario/Hooks.Waypoints.cpp (19) | `ScenarioClass::Read_Waypoints` scenario.cpp:3357, `Write_Waypoints` 3377, `Set_Waypoint` 3398, `Get_Waypoint_Cell` 3313, `Clear_All_Waypoints` 3337 | Ares scenario rows are elsewhere | implemented (names) | waypoint A-Z/AA naming modelled; the map itself replaces the engine's fixed array. |
| Unlimited local/global variables, `[VariableNames]` | Scenario/Hooks.Variables.cpp (14) | `ScenarioClass` variable tables | no | mapped | the TEvent/TAction/script variable actions all depend on it. |
| `SaveVariablesOnScenarioEnd`, `locals.ini`/`globals.ini` | Scenario/Body.cpp | scenario end flow | no | mapped | |
| `<Player @ X>` for trigger owners / pre-placed objects | Scenario/Hooks.cpp + Trigger/Hooks.cpp (7) | `HouseClass::FindByPlayerAt`, `GetPlayerAtFromString` | Ares resolves event params already | mapped | one helper with Ares; see section 3. |
| missionmd loading screen/briefing defaults, par times | Scenario/Hooks.cpp, Body.cpp | `Read_Scenario_INI` scenario.cpp | Ares scenario rows [335-339] | mapped | adjacent rows; the loading screen is UI. |
| `ShowBriefing`, `BriefingTheme`, `MCVRedeploys` | Scenario/Body.cpp | ScenarioClass fields | no | mapped | |
| SkipMapSelect + `AltNextScenario` | Scenario/Hooks.Variables.cpp | `MapSelectClass::SetNextScenario` | no | mapped | function jump, see site 0x5ADD63. |
| Scenario extension lifetime + save/load + per-frame trackers | Scenario/Body.cpp (8) | `ScenarioClass::ScenarioClass` scenario.cpp:171, save/load | Ares scenario save rows | mapped | must share the save stream with Ares (`yr_ext_save.hpp`). |
| `GetHouseIndexFromName_PlayerAtX`, missionmd casing | Scenario/Hooks.cpp | scenario.cpp | no | mapped | |

### 4.6 Event queue and networking (`Ext/Event`)

| Capability | Phobos source | Engine anchor | Ares | Status | Notes |
|---|---|---|---|---|---|
| Extended event kinds `0x40` ApproachObject, `0x41` TogglePlayerAutoRepair | Event/Body.cpp | `EventClass::Execute` event.cpp:370 | Ares events 0x60/0x61 | mapped | event numbers are disjoint from Ares'. |
| Event data sizes (3 sites) | Event/Body.cpp | event.cpp serialization | Ares event size rows | mapped | |
| `EventClass_OutList_MakeRoom` (42 sites) | Event/Hooks.cpp | the `EventClass::OutList` ring buffer (`MAX_EVENTS`), event.h | Ares adds events too | unsupported as 42 hooks | **One native capability**: make the ring buffer capacity-checked at its own enqueue/dequeue in `event.cpp` (or grow it), not 42 instruction patches. The combined build must size it for Ares + Phobos events. |
| Replay pending events each frame | Event/Hooks.cpp:105 | `UpdateFrame` | no | mapped | pairs with the ring buffer change. |
| Planning order cap 128 -> 256 | Event/Hooks.cpp:121 | `PlanningManager::Can_Add` | no | mapped | engine `MegaMissionList` holds 256; keep the cap. |

### 4.7 Mission and AI hooks

| Capability | Phobos source | Engine anchor | Ares | Status | Notes |
|---|---|---|---|---|---|
| `MissionExt` empty intermediate base | Ext/Mission/Body.h | `MissionClass` | no | mapped | it only mirrors the extension hierarchy. |
| AITrigger recognizes building upgrades | Misc/Hooks.BugFixes.cpp:349 | `AITriggerTypeClass::ConditionMet` aitrig.cpp:178 | Ares aitrig rows [616,617] elsewhere | mapped | needs BuildingTypeExt upgrade counts. |
| AITrigger script reachability | Misc/Hooks.BugFixes.cpp:3872 | aitrig.cpp:178 | no | implemented (rule) | `script_requires_target_reachability` modelled. |
| AITrigger naval transports | Misc/Hook.BugFixes.cpp:3857 | aitrig.cpp:178 | no | mapped | MovementZone check. |
| Team members' veterancy skip | Misc/Hooks.BugFixes.cpp:3273 | `TeamTypeClass` create members | Ares team rows | mapped | one-line bugfix. |

## 5. Dependencies on other subsystems

- **Scenario variable tables** (`ScenarioExt::Variables[2]`) are the base of
  TEvent 500-535, TAction 501/502/503/504/513/606/607, script 18000-18071,
  `VariableNames`, `<Alternate Next Scenario>` and save/load. Nothing in this
  subsystem can be *integrated* before the variable map replaces the engine's
  fixed arrays.
- **Waypoint map** (`ScenarioExt::Waypoints`) is used by TAction 506/511,
  script 10105, `PlayAudioAtRandomWP`, SkipMapSelect and the multiplayer start
  points.
- **HouseExt** for anger nodes, forced enemy, radar, team delay and the
  chronoshift superweapon lookup.
- **RulesExt** for `[AITargetTypes]`, `[AIScriptsList]`, `SetRecruitableOnLiberate`,
  `ExtendedPlayerRepair`, `UseRetintFix`.
- **TechnoTypeExt / FootExt / BuildingTypeExt** for
  `TeamMember.ConsideredAs`, `TargetZoneScanType`, `VHPScan`,
  `LastKillWasTeamTarget`, `EngineerRepairable`, rubble and superweapons.
- **AttachEffect / Shield** for TEvent 600/606 (both already ported).
- **UI** for banners 800-802 and the mission timer 513.
- **Save/load** (`yr_ext_save.hpp`) for the Team/TeamType/Scenario/Script
  extension state and `PreviousScriptList`.

## 6. Implemented by this batch

No shared seam was touched. This batch adds:

- `yr/glue/yr_aiext.hpp`, a pure C++ model of the portable parts:
  script action ranges/knownness and `RequiresTargetReachability`; the twelve
  variable operations and the six trigger comparisons with their operand
  descriptors; Phobos event ranges, attach flags, persistable and
  local/global set-event classification; waypoint A-Z/AA names both ways;
  `[TeamType]` INI values; `TeamMember.ConsideredAs` matching; the timed force
  jump state machine; the move-action end modes; vanilla target scan offsets;
  random-skip; target-mask metadata.
- `tests/yr_aiext_test.cpp`, 13 test groups (ranges, reachability, variable
  ops, event comparisons, event flags, waypoints, team type INI, member
  matching, force jump, move end, script target, random skip, target masks).
  No compiler exists on this machine, so it has not been run here; CI compiles
  and runs it with the other host tests.

Status of the model: `implemented`. It becomes `host_tested` when CI runs
`tests/yr_aiext_test.cpp`. The workflow lists each host test explicitly, so the
lead's CI wiring needs one line next to the other `yr_*` tests in
`.github/workflows/android.yml`:

```
g++ -std=c++17 -Wall -Wextra -o "$RUNNER_TEMP/yr_aiext_test" tests/yr_aiext_test.cpp
"$RUNNER_TEMP/yr_aiext_test"
```

## 7. Next steps (ordered)

1. Land the scenario variable map and waypoint map (sections 4.5): they unlock
   the largest number of trigger/script features.
2. Land the two shared seams of section 3 (`TeamClass::AI`,
   `TEventClass` persistable) and the adjacent ordering rows; add the two Ares
   overlap indices.
3. Wire TAction 501/504/606 and script 18000-18071 to the variable map through
   `yr_aiext.hpp` (`variable_apply`), then TEvent 500-535
   (`variable_compare` / operand descriptors).
4. Wire the script dispatcher: `script_action_range` / `script_action_known` /
   `script_requires_target_reachability`, then the attack/move target selection
   (depends on FootExt/TechnoTypeExt/RulesExt).
5. Team extension tables (`SetRecruitableOnLiberate`, `ParaDropAircraft`,
   `TeamMember.ConsideredAs`, force jump) with save/load.
6. Replace the 42 `OutList_MakeRoom` hooks with one ring-buffer change sized
   for both extension layers.
7. UI-dependent last: banners 800-802, mission timer 513.
