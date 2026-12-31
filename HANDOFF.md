# RA2Modern handoff

Updated 2026-12-31 UTC. Active checkout is `/tmp/ra2modern-mod-compat`, branch `codex/mod-compatibility`, HEAD `89bd9fe6a17ab8dd8b1311575378e3077e7e7395`. Remote is `shietgrupe-cpu13/redalert2-modern`. Keep work on this branch unless the user asks otherwise.

## User's current goal

Improve Ares and Phobos compatibility across the user's installed RA2/YR mods and prevent FPS drops. The user wants the normal **modified RA2Modern shell/layout** tested. A previous automated run launched `RA2Activity` directly, which bypassed that UI. The user explicitly rejected that as the wrong route. Do not use `bench/device.py` for their requested comparison until its launch is changed to use the modified shell and that route is verified. The connected phone was in the foreground on another app when the last attempt ran. B40 was installed, but no B40 match was measured through the modified shell.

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

1. Rework the benchmark so it launches the **modified shell** path, not the classic/direct engine activity. Determine the existing shell export/intent flow. If an interactive handoff is needed, have the user open the modified shell and start the fixed match, then collect the log after the match. Same map, game mode, AI count, credits, VSync, resolution and mod settings are required for comparison.
2. Pull and preserve fresh native and Java logs after that run. Capture B40 `bench: DONE`, phase timings, HUD windows, resolution, frame limit/VSync, thermal status, and crashes. B38 log showed VSync off, while the separate B37 report showed VSync on, so those are not a paired comparison.
3. Symbolicate B37 `libmain.so+0xe27920` with the exact run-52679952930 unstripped artifact if available. Keep its diagnosis separate from any B40 crash.
4. Extend and review the six-mod audit. Prioritize actual key callers and common unclassified keys, then add generic implementation/tests. Do not hardcode mod names. Check known archive issues against a trusted YR MIX implementation before changing parsing, especially Mental Omega archives the scanner currently rejects.
5. Run `python3 -B tests/mod_compat_test.py`, `python3 -B tools/preflight.py --host`, and `python3 -B tools/preflight.py --python` after edits. Public APK workflow is `.github/workflows/android-phobos-private.yml`, invoked with the reviewed full engine SHA and delivers only to the private release.

## Existing artifacts and paths

- Device B37 diagnostic pulled to `/tmp/report191505/report.zip`.
- B38 app-private native log pulled to `/tmp/live38/live.log`.
- B40 workflow receipt `/tmp/b40.receipt`.
- All-mod scan `/tmp/all-mods-audit.json`.
- Current checkout has the generic static audit `tools/mod_compat.py`, matrix/docs, tests, and benchmark code under `bench/`.

## 2026-12-31 all-types stress run update

Current active branch is `codex/mod-compatibility`; last pushed HEAD is `c2c90c458d4002ca3687bbb2535430b601716c74`, with a new aircraft-art guard being prepared. The Android flow is verified as `LauncherActivity -> ModShellActivity` (modified shell) `-> lobby -> RA2Activity`. The debug runner is `bench/device.py`; it auto-selects the requested map, uses shell-owned lobby settings, applies deterministic engine orders, waits until the full roster spawns before `hunt all`, and saves failure logs plus crash details in its JSON summary.

The test uses Rise of the East map `Maps/Yuri's Revenge/2p_acrossf.map`. The mod loads 1,675 unit/infantry/aircraft types, so the actual target is 1,675 units per side (the harness takes max(1,000, loaded type count)). Debug shell launch now forces two distinct sides and opposite starts; earlier saved settings selected allied houses and caused all enemy attempts to fail.

The first run crashed when rendering `SCDUMMY` (type index 117/1,675): SIGSEGV, fault `0x6`, PC `libmain.so+0xdd70c8`. Symbols resolved it to `ShapeSet::Get_Count()` in `UnitClass::Unit_Draw_Shape()`. A null-SHP guard was added. Later runs spawned `SCDUMMY` successfully for both houses. The newest pulled crash log `/tmp/ra2-shell-bench/run-rote-all-types-v5/ra2-native-crash.log` crashed later at `ASW` (type index 1,532): SIGSEGV, fault `0x8`, PC `libmain.so+0xa403d0`. Symbols resolve it to `MotionLibrary::Get_Frame_Count()` in `AircraftClass::Draw_It()`. A null VXL/HVA and zero-frame guard is now being added in `vendor/ra2-decomp/src/aircraft.cpp`; it has not yet been built or device-verified.

Latest APK build is public-runner Actions run [52902399521](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/52902399521), commit `c2c90c45`. Installed APK is `RA2Native-phobos-c2c90c458d40.apk`, SHA-256 `f64f9de45829fcc818617c864de766f54341e2e508a7027283e7c52641042b91`. This is the standard Phobos APK; do not claim Ares was enabled.

The first recorded partial output is `/tmp/ra2-shell-bench/run-rote-all-types-v4/`. The latest pulled crash log is `/tmp/ra2-shell-bench/run-rote-all-types-v5/ra2-native-crash.log`; it shows both houses reaching index 1,532/1,675, then the aircraft missing-motion-library crash. Previous spawn-phase windows were 6–13 FPS, low1 0.6–1 FPS, worst frames near 1.6 seconds, and RSS around 900 MB. No run has yet completed the full roster or produced a valid post-fight FPS comparison. The phone may bring Zero Hour Reforged to the foreground; do not force-stop that app without explicit approval.
