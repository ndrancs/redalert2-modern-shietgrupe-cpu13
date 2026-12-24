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
| CI `51393650840` (merge + preflight fixes) | configure failed: an orphaned Android block inside the Apple branch of `ra2/ra2.cmake` (a merge artifact) |
| CI `51394559918` (after `09db338`) | configure failed: `ra2_probe.py` kept a stale Android block after upstream unified the target flags (`NameError: target`) |
| CI `51395862256` (after `8f48738`) | configure failed: `yr_coff` on the Android/ELF link (a name the block defines itself was flagged); the Android host used a missing `make_dirs` |
| CI `51397606697` (after `d697605`) | failed: combined configure rejected the one-executable build on Android (upstream guard treated a2_yr_linux as desktop Linux); arm64 compile failed because make_dirs returned void |
| CI `51398718284` (after `710c5a5`) | failed: Android libarchive config inherited Linux HAVE_NL_LANGINFO but bionic exposes 
l_langinfo only from API 26 (target is android-24); combined build also produced two libmain.so outputs (a2yr-native thin host + a2yr-one) |
| CI `51508653796` (after `8c10908`) | failed: NDK r27/libc++ (wide chars disabled) + -fno-wchar broke `<__type_traits/is_integral.h>` / `<wchar.h>` / `<wctype.h>` in the Android build |
| CI `51509847228` (after `1aa6ddb`) | failed preflight: `yr_sdk_test.py` expected `#include <wchar.h>` in the Android prelude block (test updated) |
| CI `51510617850` (after `2539cd8`) | failed: libc++ `is_integral.h` still specialised `wchar_t` beside `unsigned short` (`_LIBCPP_HAS_WIDE_CHARACTERS 0` was not the switch), and `yr_prelude.h`'s Linux branch included libc++ `<wchar.h>`/`<wctype.h>` on Android |
| CI `51512693224` (after `8955148`) | failed: `rb_units_objs` (`straw.cpp`) hit libc++ `<wchar.h>` `#error` in both `combined` and `arm64` because `ra2/ra2.cmake` lacked the Android `wchar.h`/`wctype.h` shim that `yr/yr.cmake` had (all 773 `yr_units_objs` compiled cleanly) |
| CI `51518428511` (after `1c1cdba`) | failed: all `yr_units_objs` and `rb_units_objs` compiled cleanly; failed in link-closure (`link_closure.py` rejected `--target linux` and had `NameError: paths` from a botched merge) |
| CI `51519605744` (after `940cf6b`) | `arm64` passed (first green build since the upstream merge); `combined` reached `[1424/1449]` and failed linking `libyr-native.so` on `__start_yr_init_array`/`__stop_yr_init_array` (merge artifact in `yr/glue/yr_host_glue.cpp`) |
| CI `51520576566` (after `6bc5f0f`) | `arm64` passed; `combined` reached `[1443/1449]` (`libyr-native.so`, `ra2-native`, and both relocatable engine objects built cleanly) and failed only on `yr/combined/one_game.cpp` falling into the macOS `#else` include branch (`<mach-o/dyld.h>`) |
| CI `51521838404` (after `0359206`) | **green** (`arm64` 3m47s, `combined` 7m41s, including standard capability definitions check) |
| Merge `origin/main` (`f67b14c`, v0.1.11) | 13 upstream commits integrated (including `9f31df2` Android save layouts, `afbaadf` notch layout fix, vsync pacing, mouse-thread upload safety, focus-loss pause, movie scaling); Android `wchar.h`/`wctype.h` shim wired into `tools/original_layouts.py`; private APK upload enabled on `android-upstream-next` |
| CI `51529167783` (after `e43440c`) | failed: all C++ units compiled; `original_layouts.py` / `ra2_original_layouts.py` (now fatal after `9f31df2`) crashed with Clang 18 SIGSEGV (exit 139) in both `arm64` and `combined` |
| CI `51530492562` (after `d034430`) | **green** (`arm64` 5m15s, `combined` 7m06s — 0 original-layout problems with `llvm-mingw` Clang 21+) |
| CI `51531612244` (`android-upstream-next`, `d034430`) | `arm64` ✓, `combined` ✓, `apk: assembleDebug` ✓ (`libmain.so` carries both games); caught missing `Java_io_github_ra2native_RA2_RA2Activity_nativeFolderChosen` export (mismatch between upstream `host_android.cpp` and active `RA2.RA2Activity`) |
| CI `51534270381` (`android-upstream-next`, `5dfc9fd`) | `arm64` ✓ (5m33s), `combined` ✓ (6m24s), `apk: assembleDebug` ✓ (rerun after transient Maven 429); `llvm-nm` guard hit exit 74 (`EX_IOERR` / broken pipe when `grep -q` closed stdout early under `pipefail` after matching the exported JNI symbol!) |
| CI `51538214395` (`android-upstream-next`, `ef6650d`) | **green** (`arm64` 4m22s, `combined` 6m16s, `apk` 7m24s); delivered `RA2Native-phobos-ef6650d308a0.apk` (SHA-256 `11d50f779221c8190c8cdad947766f84a458f51e0a51be053652596d4428b22e`) |
| Device test (`ef6650d`, POCO X7 Pro) | **crash on launch (`--game=yr`)**: ran RA2's 270 static initialisers and SIGSEGV'd in `ra2port::host_path+0xeac` (`dir_cache` uninitialized) because `ra2-engine-one.o` and `yr-engine-one.o` were not localized in `yr/combined.cmake`, so RA2 globals shadowed YR |
| CI `51541713863` (`android-upstream-next`, `c994837`) | **green** (`arm64` 5m32s, `combined` 7m04s, `apk` 5m20s); delivered `RA2Native-phobos-c9948377b1f9.apk` (SHA-256 `ae4c30c4c4c68df9273da9ec084ac91a56d5d97a152e18314f04012d70ae71f4`) |
| Device test (`c994837`, POCO X7 Pro) | previous `host_path` crash **fixed** (YR ran all 286 initialisers, loaded `RA2MD.INI` and `EXPANDMD*.MIX`, started AAudio); new SIGSEGV in `Speech_Init` → `AudioStreamerCreate` → `AudioDeviceGetChannel` → `ListNodeNext` (`audlists.cpp:166`) due to stale pre-P113 padding in `yr/fixups.json` `hdr/auddsnd.h` and `src/wpaudio/audplay.cpp` |
| CI `51549790476` (`android-upstream-next`, `7bc9a8f`) | **green** (`arm64` 4m38s, `combined` 5m58s, `apk` 4m29s); delivered `RA2Native-phobos-7bc9a8fd2491.apk` (SHA-256 `0380c63f7e3c142d31d6414f3ee173d76bc08e6230c16110b8a3fbf5752c3333`) |
| Device test (`7bc9a8f`, POCO X7 Pro) | **boots cleanly into a live Yuri's Revenge skirmish**; screenshot showed two floating left-side HUDs (upstream's yellow `toggles[]` column and our green `draw_rail` command rail) because `shown_buttons()` regressed to returning `kToggleCount` in `Controls::play` during the upstream merge |
| CI next (after `shown_buttons` play-mode fix) | validates upstream play-mode `toggles[]` column suppressed (both drawing and touch hit-testing) while keeping our green `draw_rail` command rail and non-play overlays (`menu` / `cutscene`) |
| Device test (`7bc9a8f`, `Select Engagement`) | **invisible listbox rows** in `Game Type` and `Game Map` (scrollbar and map preview render, no item text) because upstream PR #8 / lanes P103 & P104 were missing from `yr/fixups.json` (`OwnerDraw::ListBoxHandler` gated row painting on `GetUpdateRect`, which returns 0 in the port, and `FUN_0060D380` truncated 64-bit dialog results to `int`) |
| CI next (after restoring P103/P104 fixups) | single combined build with both `bc6bf43` (duplicate HUD removal) and P103/P104 (`src/ownrdraw.cpp` `GetUpdateRect || GetClientRect` + `intptr_t` `FUN_0060D380`); supersedes run `51558644566` (cancelled) |

## Merge artifacts fixed after the merge

- `ra2/ra2.cmake`: an orphaned Android block inside the Apple branch -> CMake "flow control statements are not properly nested". Removed; the Android path is the `RA2_LINUX` branch. Nesting checked statically in all merged CMake files.
- `ra2/tools/ra2_probe.py`: our old Android block survived upstream's unified `windows/linux/android` parameters and referenced an undefined `target`. Removed; `-ffp-contract=off` kept in the Android branch (aarch64 FMA would change the game's results and saves). Verified locally: `--print-flags --target android` exits 0.
- `yr/tools/yr_coff.py`: the merge enabled the COFF-copy pass on the Android/ELF link, and its C++-name heuristic flagged an ELF-only alias block that defines the name itself (`_ZN... = Session + 776`). It now only flags names the block does not define. Verified locally: `yr_coff: 2 of 467 units with COFF labels`.
- `platform/android/host_android.cpp`: `make_dirs` defined locally for the settings folder.

## Not verified yet

- A device run of this branch's APK (no APK is produced off `android-port`, and the
  phone is only available to the user).
- Behavioural parity of the merged engine beyond compilation.
