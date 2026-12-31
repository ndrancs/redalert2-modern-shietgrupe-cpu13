# RA2Modern handoff

Updated 2026-12-31 UTC. Active checkout is `/tmp/ra2modern-mod-compat`, branch `codex/mod-compatibility`, HEAD `303b85a7dd330d0f0b6b808245b92d9fdcbf2139`. Remote is `shietgrupe-cpu13/redalert2-modern`; this commit is pushed to `android-upstream-next`. GitHub CLI is logged out locally after an authentication token was exposed in a process listing. User must revoke the exposed token in GitHub settings before reauthenticating or doing more remote GitHub work.

## User's current goal

Improve Ares and Phobos compatibility and prevent FPS drops, using real installed mod files. The user asked for 1v1 all-units stress fights through the normal **modified RA2Modern shell/layout**. B40 with logic subphase timing is installed. The 1,675-per-side ROTE fight completed; `Logic::AI` time is almost entirely per-object AI. 500- and 1,000-target evenly sampled fights both crashed in `strcasecmp()` before the measurement window, near 473/980 created units per side. Keep this reproducible crash as a priority and do not treat those as performance comparisons. Do not claim Ares was enabled: this APK is Phobos-only.

## Build and installation

B40 succeeded on public GitHub Actions run [52912016881](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/52912016881) from commit `303b85a7`. ARM64 and combined lanes passed; Ares jobs were skipped. APK artifact was verified and installed over the existing package.

- APK `RA2Native-phobos-303b85a7dd33.apk`
- Package `io.github.ra2native.RA2`
- Version `0.1.11-android B40`, versionCode 40
- SHA-256 `0d690deb3c88288d9149a437cf16f4a15a31dd91806090dd181638a75ae14c3b`
- Signer SHA-256 `f511ff32e75cf345a415254a1a4596f04693ce438f143c696698a15ce1219e6a`
- Private release `https://github.com/shietgrupe-cpu13/RA2ModernFiles/releases/tag/nightly`

ADB install reported Success. `versionCode=40`, `versionName=0.1.11-android B40`, and the installed APK SHA matched. B40 is Phobos mode. The user's settings show `ext_ares=on`, but the APK does not contain Ares. Do not describe this APK as containing Ares or claim Ares parity.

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

1. Symbolicate the new `strcasecmp()` crash. Both smaller-target logs show `libc.so+0x821a0` (`strcasecmp+0x10`), caller `libmain.so+0xc6cefc`, and a null comparison argument. Last throttled progress sample was `BLIGHT_E` in the 500 run and `FAKECOM2` in the 1,000 run; these are breadcrumbs, not proven faulting types. The 1,000 run reached 980/1,000 per side. Logs are in `/tmp/ra2-shell-bench/run-rote-profile-500-v3/` and `/tmp/ra2-shell-bench/run-rote-profile-1000-v1/`. The exact unstripped artifact is from run `52912016881`, artifact ID `18307144964`; download after the exposed token has been revoked and the CLI is reauthenticated. The APK's bundled `libmain.so` is stripped.
2. The 1,675-per-side run completed and its preserved output is `/tmp/ra2-shell-bench/run-rote-profile-all-v1/`. Average FPS 7.717, low1 1.894, p95 258.806 ms, worst 2,355.830 ms, 927 frames at 800x600; first 12 windows median 15.15 FPS, last 12 4.95 FPS; RSS around 831 MB. Logic was 93,400 ms across 918 calls; `logic_objects` accounted for 93,217 ms (99.8%). Other subtotals: scenario 35 ms, teams 16 ms, effects 6 ms, map 6 ms, houses 115 ms. Rendering was 21,290 ms. Next useful profiler should sample per-object RTTI/classes inside the existing object-AI loop before changing execution order.
3. Full roster had 1,675 loaded unit/infantry/aircraft types and reached 1,675 objects per side. 18 IDs remained unplaceable on the map: `ATHENAD`, `ATHENAD_E`, `BBUSD`, `BBUSDAI`, `DMAGTNK`, `DMAGTNK_E`, `DMAGTNK_E2`, `JNAUTD`, `JNAUTD_E`, `JNAUTD_E2`, `LOCOMOTIVE`, `NUKCAND`, `NUKCAND_E`, `NUKCAND_E2`, `REPTNKD`, `REPTNKD_E`, `REPTNKD_E2`, `TRAINCAR`. The harness filled targets by repeating other types. Use the correct map path `Maps/Yuri's Revenge/RiseoftheEast/2p_acrossf.map`; the shorter path is absent from the shell map catalog.
4. Continue the six-mod audit and Ares coverage separately; B40 was Phobos-only. Keep prior B37 `libmain.so+0xe27920` separate from the newer ROTE crash. Re-run preflight after source changes. No gameplay optimization has yet been applied from the new profile; the harness log throttling is test-only.

## Existing artifacts and paths

- Device B37 diagnostic pulled to `/tmp/report191505/report.zip`.
- B38 app-private native log pulled to `/tmp/live38/live.log`.
- B40 workflow receipt `/tmp/b40.receipt`.
- All-mod scan `/tmp/all-mods-audit.json`.
- Current checkout has the generic static audit `tools/mod_compat.py`, matrix/docs, tests, and benchmark code under `bench/`.

## 2026-12-31 all-types stress run update

Current active branch is `codex/mod-compatibility`, HEAD `a61e418d56a0729ab69aef0975fd67d2f85473ec`, pushed to `origin/android-upstream-next`. The Android flow is verified as `LauncherActivity -> ModShellActivity` (modified shell) `-> lobby -> RA2Activity`. The debug runner is `bench/device.py`; it auto-selects the requested map, uses shell-owned lobby settings, applies deterministic engine orders, waits until the full roster spawns before `hunt all`, and saves failure logs plus crash details in its JSON summary.

The test uses Rise of the East map `Maps/Yuri's Revenge/RiseoftheEast/2p_acrossf.map`. The mod loads 1,675 unit/infantry/aircraft types, so the actual target is 1,675 units per side. Debug shell launch forces two distinct sides and opposite starts; earlier saved settings selected allied houses and caused all enemy attempts to fail.

The first run crashed when rendering `SCDUMMY` (type index 117/1,675): SIGSEGV, fault `0x6`, PC `libmain.so+0xdd70c8`. Symbols resolved it to `ShapeSet::Get_Count()` in `UnitClass::Unit_Draw_Shape()`. A null-SHP guard fixed this; `SCDUMMY` spawned successfully afterward. A later run crashed at `ASW` (type index 1,532): SIGSEGV, fault `0x8`, PC `libmain.so+0xa403d0`. Symbols resolved it to `MotionLibrary::Get_Frame_Count()` in `AircraftClass::Draw_It()`. A guard for missing VXL/HVA data and zero frame counts was added. The latest device run passed both sites and had no crash through its full 120-second benchmark.

Latest APK build is public-runner Actions run [52906847226](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/52906847226), commit `a61e418d`. Installed APK is `RA2Native-phobos-a61e418d56a0.apk`, SHA-256 `d2172a7694aeca9949ec208702043e0993ff6528e505e5b7b1a00a00a71ad8e2`. This is the standard Phobos APK; ROTE logs that it needs Ares, so this was partial Ares compatibility coverage, not an Ares-enabled build.

The all-types benchmark output is `/tmp/ra2-shell-bench/run-rote-all-types-v6/` (`summary.json`, `ra2-native.log`). It reached 1,675 created objects per side and issued `hunt all`; 18 type IDs per side could not be placed on this map (`ATHENAD*`, `BBUSD*`, `DMAGTNK*`, `JNAUTD*`, `LOCOMOTIVE`, `NUKCAND*`, `REPTNKD*`, `TRAINCAR`). The harness filled the target by repeating spawnable types, so 1,657 unique roster entries appeared per side. The 120-second battle benchmark completed without a crash: 7.762 FPS average, 1.894 FPS low1, 238.77 ms p95, 2,125.15 ms worst, 933 frames at 800x600. FPS trend fell from 13.2 (first 12 windows) to 5.2 (last 12); RSS stayed near 860 MB. This is a completed stress run, but the 18 map-unplaceable types are not represented. Ares remains disabled in this APK.

## 2026-12-31 profiling and target-size work

Commit `303b85a7` adds the six `LogicClass::AI()` subphase timers, evenly sampled 500/1,000 targets plus the full target, and throttled mix logging. Python preflight passed before that final harness output adjustment; the final Actions run passed ARM64, combined, and APK jobs. The local checkout lacks the external catalog reader under `tools/original_target`, so full native generation happens on the workflow runner.
