# Wave 2: AI, scripting, triggers and superweapons

Scope: Phobos `src/Ext/Team`, `Ext/TeamType`, `Ext/Script`, `Ext/TEvent`,
`Ext/TAction`, `Ext/Trigger`, `Ext/Scenario` (variables/waypoints), `Ext/SWType`,
and the AI hooks in `Misc/Hooks.BugFixes.cpp`. This file is the wave-2 record;
the earlier audit is `docs/subsystems/ai-scripting.md` and
`docs/subsystems/superweapons.md` (read them for the full hook inventory).

Sources read before writing code:

- Phobos pinned `6878a49` (`.reference/Phobos`, GPL-3.0-or-later):
  `src/Ext/Script/Body.{h,cpp}` (the 18000-18071 handler, force jump, trigger
  weight, skip-next, previous-script stack), `src/Ext/Scenario/Body.cpp`
  (`ReadVariables`, `SetVariableToByID`, `GetVariableStateByID`,
  `SaveVariablesToFile`), `src/Ext/Scenario/Hooks.Variables.cpp`
  (carry-over, Alternate Next Scenario, SkipMapSelect), `src/Ext/TEvent/Body.cpp`
  (`VariableCheck`/`VariableCheckBinary`), `src/Ext/SWType/FireSuperWeapon.cpp`
  (`FireSuperWeaponExt`, LimboDelivery/Kill, EMPulse launch, messages).
- Engine APIs: `vendor/ra2-decomp` `include/scenario.h`, `include/team.h`,
  `include/script.h`, `include/tevent.h`, `include/super.h`,
  `include/suprtype.h`; `src/scenario.cpp`, `src/team.cpp`, `src/super.cpp`,
  `src/suprtype.cpp`, `src/aitrig.cpp`.
- Ares reference `E:\Temp\ra2yr-ares-2bbe99d` (BSD-4-Clause, read only, never
  merged): `src/ares_trigger.cpp`, `src/ares_swai.cpp`, `fixups.json`
  (`scenario.cpp` 6, `team.cpp` 7, `tevent.cpp` 8, `taction.cpp` 9,
  `event.cpp` 4, `aitrig.cpp` 2, `super.cpp` 52, `suprtype.cpp` 3,
  `house.cpp` 82).

## 1. Capability matrix

Legend: `host_tested` = pure model, compiled and run by the host test;
`implemented` = modelled but no engine wiring; `integrated` = wired to the
engine; `gameplay_validated` = P5 device only; `unsupported` = not done, with
the reason. Every row below is `host_tested` in this batch; the hook that would
make it `integrated` is the "seam" column.

### 1.1 Script variable actions (18000-18071)

| Capability | Model | Seam |
|---|---|---|
| Target kind and source kind of each action (local/global x number/local/global) | `script_variable_action`, `VariableSourceKind` | `TeamClass::AI` 0x6E9443 (collides with Ares `src/team.cpp` row 614) |
| LOWORD/HIWORD argument split | `script_argument_low/high` | same |
| Apply one action to the variable map (12 operations, missing variable refuses the write, divide/mod by zero refuses) | `apply_script_variable` | same + the variable map seam below |
| Operation arithmetic (set/add/.../and) | `variable_apply` (earlier batch) | same |

### 1.2 AI trigger weight and script flow

| Capability | Model | Seam |
|---|---|---|
| `14000-14003` weight delta: argument, then rules default, decrease negates a positive modifier | `ai_trigger_weight_delta` | `TeamClass::AI` 0x6E9443; the weight lives on `AITriggerTypeClass` (`src/aitrig.cpp`) |
| Clamp to `Weight_Maximum` first, then `Weight_Minimum` | `ai_trigger_weight` | same |
| Timed force jump: `count = 15 * argument` when the count is non-positive | `force_jump_countdown` | same |
| `PreviousScriptList` push/pop (`16005`, empty pop just finishes the step) | `PreviousScriptStack` | same + save/load |
| `16003` random skip with the argument fallback and clamp | `skip_next_action_percentage`, `skip_next_action_roll` | same |
| `12000` wait-if-no-target attempts (non-positive = wait forever) | `wait_no_target_attempts` | same |
| `14004` force OnlyTargetHouseEnemy mode fallback | `force_only_target_house_enemy_mode` | `HouseExt::SetForceOnlyTargetHouseEnemy` (House subsystem) |

### 1.3 Scenario variable map (`yr/glue/yr_varmap.hpp`)

| Capability | Model | Seam |
|---|---|---|
| Local/global map keyed by index, name + value | `VariableMap`, `ExtendedVariable` | `ScenarioClass` `Variables[2]` (`src/scenario.cpp`); fixups in `yr/fixups.json` |
| `[VariableNames]` read: local clears first, a loaded global map is kept, `index` key prefix, `Name,Value` split, missing value 0 | `read_variables`, `leading_int`, `atoi_prefix` | `ScenarioClass::ReadLocalVariables` 0x689B20, `ReadGlobalVariables` 0x689880/0x6876C2 |
| `SetVariableToByID` / `GetVariableStateByID` (only an existing, different value changes) | `set_variable_by_id`, `get_variable_state_by_id` | 0x689910 / 0x689A00 / 0x689670 / 0x689760 |
| Clear globals (returns the indices to notify) | `clear_globals` | 0x685354 |
| Carry over globals across a scenario end | `carry_over_snapshot`, `carry_over_restore` | 0x4C6185 / 0x4C6217 |
| Save to `locals.ini`/`globals.ini` (section = scenario file, key = variable name) | `variables_to_save`, `VariableFileEntry` | 0x6857EA / 0x685EB1 |
| Alternate Next Scenario (exact `strcmp` name, local then global, then global index 1) | `alternate_next_scenario` | 0x5ADD63 function jump + 0x685A38 |
| Variable trigger events 500-535 evaluated against the map (both operands must exist) | `variable_event_hit` | `TEventClass::Execute` 0x71E940 (adjacent to Ares 0x71E949) |

### 1.4 Superweapon fire effects (`yr/glue/yr_swtype.hpp`)

| Capability | Model | Seam |
|---|---|---|
| Effect order of `FireSuperWeaponExt`: LimboDelivery, LimboKill, Detonate, SW.Next, conversion, SW.Link, EMPulse, message, EVA | `sw_fire_steps`, `SWFireStep` | `SuperClass::Launch` 0x6CC390 (Ares hooks the same entry; 52 Ares rows in `src/super.cpp`) |
| LimboDelivery ID assignment (the ID persists when the list is short) | `limbo_delivery_plan`, `limbo_delivery_all`, `LimboDelivery` | same |
| EMPulse cannon assignment cap (`SW.MaxCount <= 0` assigns all, the upstream loop quirk) | `empulse_assign_count` | same |
| EMPulse `SuspendOthers` test between two cannon lists (empty first list never matches) | `empulse_should_suspend` | same + `HouseExt::SuspendedEMPulseSWs` |
| Detonate coordinate (`AtFirer` uses the launch site centre, else the target cell) | `detonate_target_cell` | same + Weapon/Warhead |

## 2. What this batch added

- `yr/glue/yr_aiext.hpp`: `ScriptVariableAction` + `script_variable_action`,
  `script_argument_low/high`, `skip_next_action_percentage`,
  `skip_next_action_roll`, `force_jump_countdown`, `PreviousScriptStack`,
  `ai_trigger_weight_delta`, `ai_trigger_weight`, `wait_no_target_attempts`,
  `force_only_target_house_enemy_mode`.
- `yr/glue/yr_varmap.hpp` (new): the scenario variable map and everything in
  table 1.3, including `apply_script_variable` (the 18000-18071 handler over
  the map) and `variable_event_hit` (TEvent 500-535).
- `yr/glue/yr_swtype.hpp`: `sw_fire_steps`, `SWFireStep`,
  `limbo_delivery_plan`, `limbo_delivery_all`, `empulse_assign_count`,
  `empulse_should_suspend`, `detonate_target_cell`.
- `tests/yr_aiext_test.cpp`: six new test groups (script variable decode,
  applying it, variable map I/O, variable map state, save/next scenario,
  variable event hit) plus force-jump/previous-stack, skip-next fallback and
  AI-trigger-weight checks.
- `tests/yr_swtype_test.cpp`: `test_fire_effects` (effect order, limbo plan,
  EMPulse count/suspend, detonate cell).

No hard-limit file was edited.

## 3. Test evidence

Both tests are already compiled by `.github/workflows/android.yml` (normal and
ASan/UBSan lanes), so no workflow change is needed.

```
$ g++ -std=c++17 -Wall -Wextra -o yr_aiext_test.exe tests/yr_aiext_test.cpp
AIEXT_COMPILE_EXIT=0
$ ./yr_aiext_test.exe
AI/scripting ext: all checks passed
AIEXT_RUN_EXIT=0

$ g++ -std=c++17 -Wall -Wextra -o yr_swtype_test.exe tests/yr_swtype_test.cpp
SWTYPE_COMPILE_EXIT=0
$ ./yr_swtype_test.exe
swtype ext: all checks passed
SWTYPE_RUN_EXIT=0
```

No warnings under `-Wall -Wextra`. The local MinGW toolchain has no
`-lasan`/`-lubsan`, so the sanitizer lane is CI-only (Linux runners).

## 4. Dependencies and shared seams

1. **Scenario variable map** is the base of TEvent 500-535, TAction
   501/502/503/504/513/606/607, script 18000-18071, `[VariableNames]`,
   `<Alternate Next Scenario>` and save/load. The model is ready; the engine
   seam is a set of `yr/fixups.json` rows on `src/scenario.cpp` plus a host
   bridge. Proposed bridge signatures (for `port/include/ra2port/yr_ext_host.h`
   when the lead lands it):
   ```cpp
   void yr_ext_read_variables(ScenarioClass *scenario, bool is_global, void *ini);
   bool yr_ext_set_variable(ScenarioClass *scenario, bool is_global, int index, int state);
   bool yr_ext_get_variable(ScenarioClass *scenario, bool is_global, int index, int *out);
   void yr_ext_clear_globals(ScenarioClass *scenario);
   void yr_ext_save_variables(ScenarioClass *scenario);
   ```
2. **TeamClass::AI** 0x6E9443 is the same bytes as Ares `src/team.cpp` row 614.
   One seam (`YR_Ext_Team_AI`) must run the force jump, the Phobos dispatcher
   and Ares' 64-70 actions in that order; the model in 1.1/1.2 is what the seam
   calls. Ares overlap index: `src/team.cpp` row 614.
3. **TEventClass::GetStateB** 0x71F9C0 is the same bytes as Ares
   `src/tevent.cpp` row 609 (`YR_Ext_TEvent_Persistable`); the variable-event
   evaluation (0x71E940) is adjacent to Ares 0x71E949, not overlapping.
4. **SuperClass::Launch** 0x6CC390 is shared by Phobos NewSWType and Ares
   `SW.AITargeting`; `sw_fire_steps` is the ordered plan the seam executes.
   `Grant` 0x6CB5EB, `AI` 0x6CBD2C, `Anim_Stage` 0x6CBEF4, `SetCharge` 0x6CC1E6
   are the four charge hooks, each an Ares-adjacent row in `src/super.cpp`.
5. **HouseExt** for anger/forced enemy/radar/team delay, chrono supers and the
   EMPulse suspension list; **UI** for banners 800-802 and the mission timer.

## 5. Limitations

- All rows are pure models: nothing here is wired into a running engine, so
  none is past `implemented`/`host_tested`; `gameplay_validated` is reserved
  for P5 device runs.
- The variable map model keeps names as `std::string`; the engine buffer is
  0x100 bytes and a longer name would fault in the original, which the model
  does not reproduce.
- `variables_to_save` returns the entries; merging them into an existing INI
  file and writing it is the engine/host's file I/O, not modelled.
- Numeric parsing follows `sscanf("%d")`/`atoi` prefixes, not a strict number.
- The superweapon effect plan covers the effects `SWTypeExtData` owns; type
  conversion is passed in as a flag because its data belongs to the
  TechnoType conversion subsystem.
- The AI trigger weight model is the arithmetic only; finding the trigger by
  `Team1`/`Team2` needs `AITriggerTypeClass::Array` (the seam).
- The 42 `EventClass_OutList_MakeRoom` capacity hooks are still classified as
  one native ring-buffer change, not 42 instruction patches (see
  `docs/subsystems/ai-scripting.md`), and are untouched here.
