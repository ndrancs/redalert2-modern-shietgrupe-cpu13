# RA2Modern handoff

Updated 2026-12-31 UTC. Active checkout is `/tmp/ra2modern-mod-compat`, branch `codex/mod-compatibility`, HEAD `a61e418d56a0729ab69aef0975fd67d2f85473ec`. Remote is `shietgrupe-cpu13/redalert2-modern`, pushed to `android-upstream-next`. Keep work on this branch unless the user asks otherwise.

## User's current goal

Improve Ares and Phobos compatibility and prevent FPS drops, using real installed mod files. The user asked for a 1v1 all-units stress fight to pinpoint crashes, launched through the normal **modified RA2Modern shell/layout**. That shell route is verified. The latest Phobos APK completed a 120-second Rise of the East battle after fixing two missing-art render crashes. It reached the 1,675-object target on each side, but 18 helper/train/dead-state types could not be placed on the selected map. The next build adds six subphases inside logic AI, exact 500/1,000/all mix targets, and throttled harness logging so benchmark I/O is lower. Do not claim Ares was enabled: ROTE logs that it needs Ares, and the installed workflow APK is Phobos-only.

## Build and installation

B40 succeeded on public GitHub Actions run [52812558057](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/52812558057) from commit `89bd9fe6`. The workflow verified and uploaded the APK and receipt to the private nightly release.

- APK `RA2Native-phobos-89bd9fe6a17a.apk`
- Package `io.github.ra2native.RA2`
- Version `0.1.11-android B40`, versionCode 40
- SHA-256 `6d5749f5a1105bebf523612f4a6a1be894ec511e20ecfed7cd3dd6ae3907e731`
- Signer SHA-256 `f511ff32e75cf345a415254a1a4596f04693ce438f143c696698a15ce1219e6a`
- Private release `https://github.com/shietgrupe-cpu13/RA2ModernFiles/releases/tag/nightly`

ADB install reported Success. The phone was B40 after that. B40 is Phobos mode. The user's B37 report had `ares=false` even though their settings showed `ext_ares=on`. Do not describe this APK as containing Ares or claim Ares parity.

## Recent commits

- `bf0ed5e2` B39 shared Android map catalog, map selection fixes and native phase timing.
- `64738344` YR MIX filename CRC/order matching and initial MIX/map regression coverage.
- `662e468a` B40 extension-table tombstone/churn fix, skip idle extension and factory-owner work, mode path and alliance setting fixes.
- `30b99aa9` generic mod compatibility audit, key matrix and benchmark parser/runner.
- `a5626b11` prepare YR i686 layout headers before parallel dumps. A later build found this race fix necessary. The final B40 run passed.
- `89bd9fe6` preserve a mod's bundled `spawnmap.ini` by generating a writable alternative scenario filename.

The map mode fixes were checked against actual Rise of the East Siberia, Mental Omega and RA20XX maps. Host tests exercise the bundled spawnmap collision. B40 passed host and Python preflight, plus the new six-test compatibility/benchmark test suite.

## Device evidence

The newest native log in `Documents/Ra2Native/Logs` was stale, dated Dec 23. Its `java.log` was current through Dec 31 02:10. The newer app-private native log was `/sdcard/Android/data/io.github.ra2native.RA2/files/Logs/ra2-native.log`, from a B38 Rise of the East session on `Maps/Yuri's Revenge/RiseoftheEast/8p_siberia.map`.

That B38 session logged FPS around 62 early, then 31, 30, and 27.5 near its end. RSS stayed around 435–438 MB. It returned to the shell normally. B38 did not have full frame phase timings, so the responsible logic/render/present phase is not established. Its worst-frame report reached 913 ms near the exit flow. Do not call the B40 FPS issue fixed without a same-route B40 match measurement.

The user-provided Download diagnostic `ra2-diagnostics-20261230-191505.zip` was from another phone, OPPO CPH2461, running B37 Mental Omega on `MapsMO/Standard/lettherebefight.map`, with one AI, 1336x600, VSync on. It ran near 60 FPS, later 40–45 FPS, and crashed with SIGSEGV. Crash note was `Logic::AI object (YMIN)`. The LR was `libmain.so+0xe27920`, with an invalid-looking fault address. Exact B37 symbols were not downloaded/symbolicated yet. The exact symbols artifact is available on public Actions run `52679952930`, artifact `RA2Native-debug-unstripped`, artifact ID `18211183212`, size about 81.8 MB. An earlier download was interrupted at about 15 MB in `/tmp/b37-unstripped.zip`. Resume using the artifact endpoint or `gh run download` if symbolication is still useful. B37 predates B40, so its crash cannot establish B40 behavior.

## Installed mods and static scan

The six unpacked mod folders on the phone were scanned with `tools/mod_compat.py`, with results saved locally to `/tmp/all-mods-audit.json` (not committed): Mental Omega 330, Rise of the East, RA20XX, Red-Resurrection, DDay 3.7 and Elaina 1.4. This is a static inventory, not full runtime parity certification.

- Mental Omega: 10 MIX archives and 41 loose INIs. Six MIX indexes failed the current bounds validator.
- Rise of the East: 24 MIX archives, 93 loose INIs, 2 embedded INIs, and 2,828 indexed candidate art assets across SHP/VXL/HVA/PAL. Fifteen scan issues, including encrypted/short/invalid archives and SHP or VXL/HVA checks that need review.
- RA20XX: 19 MIX, 75 INIs, and 4,482 indexed art candidates. Two SHP-table checks need review.
- Red-Resurrection: 18 MIX, 65 INIs, 2 embedded INIs, 1,331 indexed art candidates. Six loose/cross-archive VXL/HVA pairing issues need checking.
- DDay 3.7: 3 MIX, 1 INI, 2 embedded INIs, 2,448 indexed art candidates, no issues in the scan.
- Elaina 1.4: 13 MIX and 195 INIs. Nine encrypted MIX archives were skipped.

Frequent unclassified keys include `SW.AITargeting.Constraints`, `SW.AIRequiresTarget`, `SW.AffectsTarget`, `SW.AIRequiresHouse`, `SW.RequiresTarget`, `SW.Warhead`, `SW.Damage`, `SW.RequiresHouse`, `SW.Range`, `SW.TimerVisibility`, `SW.VirtualCharge`, `SW.AnimationHeight`, `AttachEffect.PenetratesIronCurtain`, `AttachEffect.TemporalHidesAnim`, and `Convert.From/To/AffectedHouses`. Some may have vanilla engine behavior even when absent from the extension matrix. Review callers and semantics before marking them missing or changing code. Matrix and usage guide are `docs/mod-keys.csv` and `docs/MOD-COMPATIBILITY.md`.

## Work to continue

1. Find a deterministic way to place the 18 map-rejected types, or classify them generically as non-combat/helper types without hardcoding mod-specific IDs. The current run did spawn 1,657 distinct types per side and filled the 1,675 population target by repeating spawnable types.
2. Use the completed phase metrics to target logic cost first: logic averaged about 96 ms/call, versus render about 27 ms/call. Pending build: run matched 500, 1,000, and all-type tests with the new logic subphase profiler, then optimize the dominant measured path and repeat the same tests. Keep Ares coverage separate; the existing run used the standard Phobos APK and partial ROTE mode.
3. Continue the six-mod audit. Prioritize real key callers and common unclassified keys; do not hardcode mod names. Check archive issues against a trusted YR MIX implementation before changing parsing, especially Mental Omega archives the scanner rejects.
4. Keep prior B37 `libmain.so+0xe27920` diagnosis separate from the two ROTE crashes resolved here. Re-run the static compatibility/preflight checks after source changes. Public APK workflow is `.github/workflows/android-phobos-private.yml`; it uploads to the private nightly release.

## Existing artifacts and paths

- Device B37 diagnostic pulled to `/tmp/report191505/report.zip`.
- B38 app-private native log pulled to `/tmp/live38/live.log`.
- B40 workflow receipt `/tmp/b40.receipt`.
- All-mod scan `/tmp/all-mods-audit.json`.
- Current checkout has the generic static audit `tools/mod_compat.py`, matrix/docs, tests, and benchmark code under `bench/`.

## 2026-12-31 all-types stress run update

Current active branch is `codex/mod-compatibility`, HEAD `a61e418d56a0729ab69aef0975fd67d2f85473ec`, pushed to `origin/android-upstream-next`. The Android flow is verified as `LauncherActivity -> ModShellActivity` (modified shell) `-> lobby -> RA2Activity`. The debug runner is `bench/device.py`; it auto-selects the requested map, uses shell-owned lobby settings, applies deterministic engine orders, waits until the full roster spawns before `hunt all`, and saves failure logs plus crash details in its JSON summary.

The test uses Rise of the East map `Maps/Yuri's Revenge/2p_acrossf.map`. The mod loads 1,675 unit/infantry/aircraft types, so the actual target is 1,675 units per side (the harness takes max(1,000, loaded type count)). Debug shell launch now forces two distinct sides and opposite starts; earlier saved settings selected allied houses and caused all enemy attempts to fail.

The first run crashed when rendering `SCDUMMY` (type index 117/1,675): SIGSEGV, fault `0x6`, PC `libmain.so+0xdd70c8`. Symbols resolved it to `ShapeSet::Get_Count()` in `UnitClass::Unit_Draw_Shape()`. A null-SHP guard fixed this; `SCDUMMY` spawned successfully afterward. A later run crashed at `ASW` (type index 1,532): SIGSEGV, fault `0x8`, PC `libmain.so+0xa403d0`. Symbols resolved it to `MotionLibrary::Get_Frame_Count()` in `AircraftClass::Draw_It()`. A guard for missing VXL/HVA data and zero frame counts was added. The latest device run passed both sites and had no crash through its full 120-second benchmark.

Latest APK build is public-runner Actions run [52906847226](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/52906847226), commit `a61e418d`. Installed APK is `RA2Native-phobos-a61e418d56a0.apk`, SHA-256 `d2172a7694aeca9949ec208702043e0993ff6528e505e5b7b1a00a00a71ad8e2`. This is the standard Phobos APK; ROTE logs that it needs Ares, so this was partial Ares compatibility coverage, not an Ares-enabled build.

The all-types benchmark output is `/tmp/ra2-shell-bench/run-rote-all-types-v6/` (`summary.json`, `ra2-native.log`). It reached 1,675 created objects per side and issued `hunt all`; 18 type IDs per side could not be placed on this map (`ATHENAD*`, `BBUSD*`, `DMAGTNK*`, `JNAUTD*`, `LOCOMOTIVE`, `NUKCAND*`, `REPTNKD*`, `TRAINCAR`). The harness filled the target by repeating spawnable types, so 1,657 unique roster entries appeared per side. The 120-second battle benchmark completed without a crash: 7.762 FPS average, 1.894 FPS low1, 238.77 ms p95, 2,125.15 ms worst, 933 frames at 800x600. FPS trend fell from 13.2 (first 12 windows) to 5.2 (last 12); RSS stayed near 860 MB. This is a completed stress run, but the 18 map-unplaceable types are not represented. Ares remains disabled in this APK.

## 2026-12-31 profiling and target-size work

The working tree now adds `logic_scenario`, `logic_teams`, `logic_effects`, `logic_objects`, `logic_map`, and `logic_houses` timers within `LogicClass::AI()`. `bench/device.py --target 500|1000|all` schedules the corresponding mix; smaller targets sample evenly across the complete roster and `all` retains a minimum target of 1,000 while reaching the loaded roster size. The mix harness samples progress every 32 attempts and omits one log line per successful spawn to cut file I/O during the benchmark while retaining regular crash breadcrumbs. `python3 -B tools/preflight.py --python`, `py_compile`, and `git diff --check` passed. The first local `native_units.py` run could not proceed because this checkout lacks the external catalog reader under `tools/original_target`; the workflow runner fetches that upstream source. No new APK or matched 500/1,000/all measurements exist yet.
