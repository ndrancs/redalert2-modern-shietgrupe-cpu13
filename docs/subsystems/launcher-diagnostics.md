# Subsystem: Launcher diagnostics and the Share button

Status: implemented in this worktree, host-checked (javac/java and a javac
type-check against `android.jar`). Not device-verified: the share sheet, the
content URI grant and the APK build need a device or CI, and local Android
builds are forbidden (`SAVANT-GOAL-PHOBOS-ARES.md` rule 1).

## What already existed

The launcher already had a complete crash-diagnostics chain; the Share button
reuses it instead of duplicating it.

- `android/.../RA2/RA2Application.java` (the manifest's `Application`, so it
  runs before the activity and the native library):
  - writes `files/RA2Native/Diagnostics/device.txt` (package, version, model,
    Android version, ABIs, pid, start time);
  - reads Android's `ApplicationExitInfo` history into
    `process-exits.txt` and up to three `exit-<timestamp>.trace` files;
  - writes `pending-crash.txt` when Android's last exit was a crash/ANR or the
    native log ends in a crash record;
  - installs an uncaught-exception handler that writes `java-crash.txt` and a
    `CRASH` line to the launcher log.
- `android/.../RA2/Diagnostics.java`:
  - `pendingCrash` / `clearPending`, `logCrashed` (the last
    `ra2-native: crash` record with no later `session started`),
    `lastExitCrashed`;
  - `export(Context)`: Zips `files/RA2Native/Logs` (as `Logs`) and the
    `Diagnostics` folder into `cache/reports/ra2-diagnostics-<millis>.zip`,
    keeping the two newest archives;
  - `promptIfCrashed(Activity)`: the once-per-crash dialog with Share/Later,
    then an `ACTION_SEND` of the ZIP;
  - `RA2Activity.onCreate` calls the prompt.
- `android/.../RA2/ReportProvider.java`: the dependency-free, read-only
  `ContentProvider` (`${applicationId}.reports`) that exposes only
  `cache/reports` to the share sheet (declared in `AndroidManifest.xml` with
  `grantUriPermissions`).
- `android/.../RA2/SessionLog.java`: the launcher's own log, `Logs/java.log`
  (rotated at 1 MB), in shared storage when the app has all-files access and
  the app's private folder otherwise.
- Native side: `platform/sdl/app_mode.hpp` redirects stdout/stderr to
  `ra2-native.log` (`open_log` keeps the previous session as
  `ra2-native.previous.log`) and writes the crash records
  (`ra2-native: crash:`, `crash detail:`, `nested crash`, backtraces).
  `platform/android/host_android.cpp` puts `log_dir` at
  `<internal files>/RA2Native/Logs`, so the native log is in the exported
  `Logs` folder.
- Launcher UI: the System tab had one informational row
  ("Diagnostics / Session logs in Documents/Ra2Native/Logs") with no action.

## What was added

- `android/.../RA2/DiagnosticBundle.java` (new, pure Java, no Android APIs):
  - `SUMMARY_ENTRY = "summary.txt"`, `SETTINGS_ENTRY = "Startup/settings.txt"`;
  - `fileName(long)` / `fileName(long, TimeZone)` and
    `stamp(long, TimeZone, pattern)`: `ra2-diagnostics-yyyyMMdd-HHmmss.zip`
    (local time to the second);
  - `Info`: the data the launcher fills (identity, build mode and
    capabilities, device, Android version, game folder, settings path,
    mod-startup text, settings map, crash flags);
  - `crashSection(pending, logCrashed, lastExitCrashed)`;
  - `settingsSection(Map)`: every launcher setting in its map order,
    empty values included;
  - `summary(Info)`: the complete `summary.txt` (identity, crash context,
    mod startup, settings).
- `android/.../RA2/ModsCatalog.java`:
  - `startupSummary(game, selectedFolder, mods, pendingZips, phobosBuild,
    aresBuild, phobosOn, aresOn)`: the `--- mod startup ---` section - the
    game, the load order (base game, then the Phobos/Ares layers with
    on/off/not-in-build, then the chosen mod with folder and version, or
    vanilla, or an explicit "not found, falls back to vanilla"), every folder
    found in the engine's order (`name`, `game`, `version`, `requires`,
    `needs_layer`, `runs_here`, `missing`, `[selected]`), and the pending
    `.zip` count. No full path is written.
  - Helpers `layerState` and `joinNames`.
- `android/.../RA2/Diagnostics.java`:
  - `export(Context, String summary, File settings)` and an internal
    `export(..., long now)` overload; the old `export(Context)` delegates;
  - the ZIP now also contains `summary.txt` and `Startup/settings.txt` when
    given, and `Logs-shared` when the launcher log lives in
    `Documents/Ra2Native/Logs` (all-files access);
  - `uniqueName` avoids overwriting an archive made in the same second;
    `addText` writes the summary entry; missing files are still skipped and
    each entry stays capped at 8 MB;
  - `share(Activity, String summary, File settings)` is now the one share
    path (the crash prompt calls it with nulls) and returns the ZIP, or null
    when packaging or starting the chooser failed. The subject carries the
    timestamp; the intent is `ACTION_SEND`, `application/zip`, the stream and
    clipData URI, and `FLAG_GRANT_READ_URI_PERMISSION`.
- `android/.../RA2/LauncherActivity.java`:
  - a visible `Share diagnostics` row (with `LOGS · CRASH · MODS`) right under
    the "Starting:" summary, plus a `Share` action on the System tab's
    Diagnostics row;
  - `shareDiagnostics()`: collects the visible widgets (not saved - a share
    writes no settings), builds the summary, shares, and reports the archive
    name (or the failure) in the status line;
  - `diagnosticInfo()`: fills `DiagnosticBundle.Info` from the package, the
    build capabilities (`NativeCapabilities`), the device, the game folder,
    the settings file, a fresh `ModsCatalog.scan` (not the possibly stale
    list on screen), the pending archive count and the three crash flags.
- Tests:
  - `tests/ModsCatalogTest.java`: checks for the startup section (game,
    load order, layer states, selected mod and version, `[selected]`, the
    pending count, no full path, vanilla, not-found fallback, RA2's "no
    layers").
  - `tests/DiagnosticBundleTest.java` (new): fixed timestamps in UTC, the
    archive name, the crash section, the settings section (order, empty
    values, none), and the composed summary (every field, section order, an
    empty Info).

## The share flow

1. The player taps `Share diagnostics` (launcher summary) or `Share`
   (System tab).
2. `collect()` folds the widgets into `values`; nothing is saved.
3. `diagnosticInfo()` gathers identity, capabilities, device, paths, a fresh
   mod scan, the mod-startup section, the settings map and the crash flags.
4. `DiagnosticBundle.summary` composes `summary.txt`.
5. `Diagnostics.share` packages `cache/reports/ra2-diagnostics-<stamp>.zip`
   (`Logs`, `Logs-shared` when present, `Diagnostics`, `summary.txt`,
   `Startup/settings.txt`), prunes to the two newest archives and fires the
   chooser for `content://<package>.reports/<zip>`.
6. The status line shows `Sharing <zip> …` or the failure; the archive can be
   shared again from the chooser's recent list until it is pruned.

The crash prompt keeps its own entry point: on the next launch after a crash
it offers the same ZIP (without the launcher summary, since the prompt comes
from `RA2Activity` before the launcher).

## Local verification

```
javac -d <tmp> android/app/src/main/java/io/github/ra2native/RA2/ModsCatalog.java `
  android/app/src/main/java/io/github/ra2native/RA2/DiagnosticBundle.java `
  tests/ModsCatalogTest.java tests/DiagnosticBundleTest.java
java -cp <tmp> io.github.ra2native.RA2.ModsCatalogTest
java -cp <tmp> io.github.ra2native.RA2.DiagnosticBundleTest
```

Both print `all checks passed`. A javac type-check of every launcher source
against `E:\Android\Sdk\platforms\android-37.0\android.jar` (with stub
`BuildConfig` and `org.libsdl.app.SDLActivity`, which Gradle and the SDL source
tree provide in a real build) also passes; `RA2Activity` only warns about a
deprecated API.

## Not verified locally, and limitations

- The Android runtime: the chooser, the content URI grant to the receiving
  app, the external-storage log path, and the launcher layout on a device.
  Only a device/CI run can confirm them; no Android/NDK/Gradle build was run.
- `tests/DiagnosticBundleTest.java` is not wired into
  `.github/workflows/android.yml` yet (a lead-owned file): CI runs
  `ModsCatalogTest` only, so the new test currently runs by hand. The lead can
  add one `javac`/`java` step beside the existing mods step.
- The export includes files up to 8 MB each and keeps the two newest
  archives; a huge native log is truncated only by that cap (the engine's own
  rotation bounds it).
- The summary reflects the launcher's state at the moment of the share. The
  mod list is rescanned, but a game that is running writes to the same logs
  while the ZIP is read, so the tail may be incomplete.
- The ZIP includes the game-folder path, the settings path and the settings
  values (and the logs contain more); nothing is uploaded automatically, but
  the archive is meant for a bug report and should be reviewed before sharing
  publicly. Game data files are never included.
- No logcat capture: the archive holds the files the app and the engine write,
  not the system's log buffer.
