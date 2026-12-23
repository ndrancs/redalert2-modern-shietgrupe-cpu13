# Upstream integration progress

The execution record of UPSTREAM-INTEGRATION-PLAN.md. Updated as work lands; every
claim here points at a commit, a command or a run.

## Baseline (pinned)

| Ref | Commit | Date |
|---|---|---|
| `integration/upstream-0.1.10` base (`android-upstream-next`) | `dacec63` | 2026-12-23 |
| Upstream `main` at the audit | `036cb63` | 2026-12-23 |
| `android-port` at the audit | `ce757ba` | 2026-12-23 |

Counts (`git rev-list --count`, quoted ranges):

- `android-upstream-next` vs `origin/main`: **628 ahead, 8 behind**.
- `android-upstream-next` vs `android-port`: **268 ahead, 13 behind**.
- `android-port` vs `origin/main`: **568 ahead, 203 behind**.

The 13 commits `android-port` had and the integration base lacked were exactly the
command-rail / C1-C10 / JNI work of the previous session.

## Work done

- `3a24c2e` - the JNI CI guard recovered. The localization-specific commits
  (`0e6920e`, `ef8324f`) do not apply: this branch's combined link has a different
  layout (`ra2yr-one` links `--allow-multiple-definition --no-dependent-libraries`,
  no `llvm-objcopy -G` keep-list pass). The apk job's `llvm-nm` guard will catch the
  symbol if it is missing on this branch too.
- `c49c9d1` - the command rail ported onto this branch's refactored host:
  - the rail's global state, settings (same `RA2_NATIVE_SETTINGS` / `settings_dir()`
    path as `app_mode.hpp`), geometry, drawing and input handling (358 lines);
  - geometry scaled by this branch's `units_per_point()` (it already sizes every
    touch control in points);
  - `usable` instead of the old `safe_area`, and `draw_rail` called from
    `draw_overlay` before the system-toolbar early return;
  - the rail reloads when entering play, and when the settings file changes;
  - the pure module and its test are the latest from `android-port`
    (`command rail: all checks passed`).
- `b1d4e07` - merge of `origin/main` (the 8 upstream commits), 20 conflicted
  files resolved semantically (see below).
- `8682c8b` - preflight fixes: `import_picks_directly()` restored in the Android
  host (the import flow needs it), and two tests updated to the merged structure.

## Merge decisions (b1d4e07)

Kept ours (the Android app build and launcher):

- `android/app/build.gradle`, `android/build.gradle`, `android/gradle.properties`,
  `android/settings.gradle`, `AndroidManifest.xml`, `values/strings.xml`.
  Upstream redesigned the app build around `build.sh android` and
  `-Pra2.*` properties; adopting it would replace the working launcher, signing
  and Ares/Phobos lane. Deliberate exclusion, to be revisited on its own.
- `CMakeLists.txt`: SDL3 stays shared on every Android build (the APK packages
  `libSDL3.so`).

Took upstream (newer):

- `platform/android/host_android.cpp` (host services rewrite), with
  `settings_dir()` kept at `Documents/Ra2Native` when writable so the launcher
  and the game read the same settings file, and `import_picks_directly()`
  re-added.
- `platform/sdl/app_mode.hpp` (the staged import flow).
- The unified Linux/Android build path: `RA2_ANDROID` in `yr/yr.cmake`,
  `ra2/ra2.cmake`, `tools/link_closure.py`, `yr/tools/yr_data.py`,
  `ra2/tools/ra2_probe.py`.
- `port/src/port_core.cpp`, `port/src/run_progress.cpp`,
  `port/include/ra2port/backtrace_port.hpp`, `yr/sdk/yr_prelude.h` (small fixes).
- `yr/combined/one_game.cpp` (upstream's Android include block and settings path;
  the `#ifdef __ANDROID__` settings return at the top is ours and stays).

## Validation

| Gate | Result |
|---|---|
| `command_rail_test` on this branch | passed |
| Host syntax check of the ported `host.cpp` | clean (only a pre-existing g++/MSVC header quirk) |
| CI `51388519165` (rail + groups port, before the upstream merge) | green (arm64, combined) |
| `preflight --python` after the merge | `preflight: ok` |
| CI `51393650840` (merge + preflight fixes) | configure failed: an orphaned Android block inside the Apple branch of `ra2/ra2.cmake` (a merge artifact); fixed in the next commit |

## Not verified yet

- A device run of this branch's APK (no APK is produced off `android-port`, and the
  phone is only available to the user).
- Behavioural parity of the merged engine beyond compilation.
