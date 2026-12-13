# Progress

Updated 2026-12-12. Details and evidence: `docs/ANDROID-PORT.md`.

## Working on Android (verified on the device)

- Red Alert 2, arm64-v8a, Android 17 (POCO X7 Pro): the engine starts, runs its 270
  deferred initialisers, reaches the main menu and takes touch input.
- Game files read where they are (a picked folder under `/storage/emulated/0`, All-files
  access) or imported transactionally through the SAF picker; `GameData` is never
  destroyed by a failed import.
- User data in `Documents/Ra2Native`: settings, RA2.INI and saves (`Game`), mods, logs,
  and the remembered in-place folder.
- The launcher before the game: Play and the Controls section (scheme, tap-again deploy,
  double-tap type select, two-finger tap, hold/double-tap times, sensitivity, camera
  speed, edge scrolling, haptics, reset) on the same settings file the engine reads.
- Touch gesture engine from RA2AndroidPort-private (plus IronHarborMobile's cursor-first
  touch UX): tap selects/orders, second tap deploys, hold is a band box or right click,
  two fingers pan and pinch, sidebar swipes wheel, dialog-scoped taps.
- Crash diagnostics: full register/fault context in the log, and an exportable ZIP on
  the next launch.

## In progress: the combined RA2 + YR app

- The YR engine now **compiles and links for arm64-v8a**: `libyr-native.so`
  (`[739/740] Linking CXX shared library libyr-native.so`, run 48988391557). The
  combined configuration (YR + combined + one executable) also configures.
- Android compatibility applied to the YR pipeline by class, mostly reused from the
  RA2 build: dialect flags (`-fsigned-char`, `-fms-compatibility-version=19`), the SDK
  intrinsic renames (`yr_sdk.py --target android`), the wide-character shim,
  `_malloca`/`_freea`, case-correct includes, YR glue includes, the ELF host-glue
  branch, the Android closure target, `yr_data.py`'s NDK system exports, the NDK link
  libraries, `--allow-multiple-definition`, the `--defsym` aliases, and the shared
  library target (the app's entry is `SDL_main`).
- The one-executable (`ra2yr-one`) now reaches its final link on Android: both engine
  partial links pass (`ra2-engine-one.o`, `yr-engine-one.o`, with `--defsym` entry
  aliases) and `one_game.cpp` compiles with its ELF branch. The last error is duplicate
  symbols between the two engines (`app::support_dir`, `hostos::settings_dir`, ...): the
  Mach-O build localises everything but each engine entry and its markers with
  `-exported_symbol`, which on ELF is an `objcopy --keep-global-symbol` pass after each
  partial link (the same set: `<engine>_*_begin/end`, `ra2_engine_main_<engine>`).
- Next after that: package `libra2yr-one.so` as the APK's `libmain.so`, add the
  RA2/YR choice to the launcher, and validate both games on the device.

## Open

- YR engine runtime on Android (its trap list will be audited like RA2's).
- Device validation of tap-again deployment and the Mobile scheme in a live skirmish.
- The APK job's occasional failure is a Maven Central HTTP 429 on the shared runner,
  not the code (reruns pass).
