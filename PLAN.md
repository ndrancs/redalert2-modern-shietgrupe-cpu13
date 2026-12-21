# Android RA2 + Yuri's Revenge engineering plan — revision 0

Audit date: 2026-12-13 (Asia/Manila)
Branch: `android-port`
Audited source: `73e66d6436f532b6865aa8c1f514b67369e804df`
Scope: source and CI log review, not a device test or a completed implementation.
Owner goal: native ARM64 SDL3 RA2 + YR in one Android APK, initially pursuing the existing one-library combined architecture; preserve the working standalone RA2 baseline.

## 0. Execution and revision contract

- Read this entire plan, current branch HEAD, PROGRESS.md and docs/ANDROID-PORT.md before editing. Read any applicable repository/local agent instructions. Reconcile findings against current HEAD; never roll back newer fixes simply to match this snapshot.
- This is PLAN.md (revision 0), an immutable audit snapshot. Keep it. A subsequent owner-approved revision is PLAN1.md, then PLAN2.md, etc. Highest numeric revision on the target branch is authoritative, supersedes earlier conflicting instructions, and must include prior plan reference, audited SHA, date, changes, evidence, open issues and carried-forward acceptance gates. Do not invent a new revision or discard an unresolved gate just because CI is green. Record implementation evidence in PROGRESS.md, not by rewriting audit history.
- Use the existing native game code and SDL3 platform architecture. Reference RA2AndroidPort-private read-only where useful; do not transplant an unrelated engine. Do not publish proprietary game assets, executables, private reference files, device logs containing personal data, credentials or signing material. Tests using commercial game data use the owner's legally supplied local/device data only.
- Keep all development edits in the designated workspace on E:, preserve existing user edits, no destructive reset/clean or unrelated changes. Heavy compilation, automated tests and analysis fixtures run in GitHub Actions, not on the owner's PC; lightweight source inspection and ADB device validation are allowed. Keep macOS/iOS/Windows behavior intact.
- Start with small targeted proof fixtures, then group related fixes. Do not burn full rebuilds on avoidable sequential linker errors. Do not change release/default APK until the combined variant is verified.
- Use event-driven CI: dispatch/push once per coherent change set; associate the run with exact SHA; one blocking watcher per run (no repeated agent-side polling); when terminal, verify required jobs/artifacts and SHA, inspect relevant failure logs and resume fixes automatically if the environment supports a genuine completion callback. If no callback exists, state that limitation; never claim an unattended agent will resume without an actual mechanism.
- Stop for destructive changes, architecture changes outside the owner's goal, or genuine blockers requiring owner input; otherwise continue through the gates. Do not mark a test skipped as passed. Do not fake functionality by suppressing errors, nulling required functions, or replacing runtime validation with log strings.

## 1. Evidence and current state

- PROGRESS.md lines 5–21 records RA2 boot/menu/touch on POCO X7 Pro, 270 deferred initializers, transactional import and diagnostics. This is a developer report, not independently re-tested in this audit.
- Run [48988391557](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/48988391557) is cited by PROGRESS.md for standalone YR ARM64 linking. YR is not yet proven playable.
- Independently inspected [run 49055853984](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/49055853984), arm64 job 150895626135: RA2 and YR partial objects pass, both report one initializer section deferred at the combined partial stage, one_game.cpp compiles, then final libra2yr-one.so link fails. Duplicate app::support_dir, hostos::settings_dir, app::game_write_dir, app::log_dir, atexit and many others; lld stops after its error limit. Four -Wundefined-internal warnings name the combined initializer boundaries. YR unit deferral reports **0 sections in 435 objects**; RA2 reports **270 in 444 objects**. These counts describe this run, not invariants for future code.
- Both Actions jobs were marked success because the combined step is allowed to fail. The APK job was not proof of a combined package. Combined log artifact ID 16652091655.
- At audited HEAD, symbol localization is proposed, not implemented. No combined device boot, YR skirmish, switch, or combined APK verified.

## 2. Findings register (prioritized)

C = directly observed source/log defect or gap; R = risk needing artifact/runtime verification. A fix already present at newer HEAD should be evidenced and tested, not duplicated.

| ID | Priority | Status | Evidence / required resolution |
|---|---|---|---|
| A01 | P0 | C | .github/workflows/android.yml:129–153 combined build is continue-on-error; APK depends on baseline arm64, not a successful combined build. Introduce required separate combined gate and artifact verification. |
| A02 | P0 | C | yr/combined.cmake:205–243; duplicate definitions from RA2/YR partial objects; no ELF symbol isolation. Final link must reject duplicate strong definitions. |
| A03 | P0 | C | one_game.cpp:349–353; four section boundary declarations inside anonymous namespace/function trigger undefined-internal warnings. Correct C linkage and actual retained linker boundaries. |
| A04 | P0 | C | yr/yr.cmake:293–309 calls deferral without --objcopy; default selector also needs verification against actual object paths. yr/glue/yr_host_glue.cpp:51–58 explicitly does not defer YR units. CI confirms zero. Fix standalone AND combined YR before treating a linked image as bootable. |
| A05 | P0 | C/R | combined.cmake:191–232 carries Mach-O alias lists but ELF branch applies only entry alias; standalone links use generated alias_defsym.txt (ra2/ra2.cmake:298, yr/yr.cmake:296). Audit whether actual address-name aliases bind to real definitions, rather than closure placeholders or another engine. |
| A06 | P0 | C | one_game.cpp:65–70,364–369 calls Apple __cxa_finalize_ranges in Android build. Design engine-scoped exit/destructor handling; no global finalize or no-op bypass. |
| A07 | P0 | C/R | engine_marker.c:11–14 has Mach-O section names; one_game.cpp:330–346 copies contiguous marker ranges. ELF function/data sections, NOBITS, TLS, COMDAT, RELRO and GC invalidate unproven order/coverage assumptions. Prove each mutable section's ownership/reset or use another validated reset design. |
| A08 | P0 | R | defer_initializers.py:40–55 only renames exact .init_array, returns success/no work without objcopy, ignores priority names and existing renamed lists. combined.cmake defers partial object after standalone PRE_LINK mutates shared objects. Verify two-phase init order, deterministic build graph, section type, relocation and no premature/double execution. |
| A09 | P0 | C/R | combined.cmake:25–37 shares Android host source in each engine; host_android.cpp:197–237 has one Java nativeFolderChosen JNI entry and pending_pick state. Localizing both copies could hide JNI export or dispatch to wrong engine. Provide a single process-wide bridge with active-engine routing and cancellation/generation protection. |
| A10 | P0 | C | one_game.cpp:85–95 uses HOME/Library/Application Support on all non-Windows systems, inconsistent with Android host_android.cpp:84–168. Route settings through the same Android storage service/explicit canonical path; verify persistence and import data isolation. |
| A11 | P0 | C/R | one_game.cpp:467–489 only finalizes normal exit explicitly on Windows; on swap it logs surviving threads then switches anyway. platform/sdl/main.cpp:284–302,691–721 and port/src/run_progress.cpp:320–344 expose cleanup protocol. Establish deterministic teardown on Android normal exit and swap; surviving callbacks or threads forbid reuse. |
| A12 | P0 | C | android/app/build.gradle:34–46 does not enable the combined CMake options, CMakeLists.txt:112–114 defaults OFF, and ra2/ra2.cmake:195 emits libmain.so while combined emits libra2yr-one.so. Explicit variant/target selection and correct APK payload are required. |
| A13 | P1 | R | platform/sdl/main.cpp:549–559,604–605; engine-specific saves already intended, but resume.pending and shared settings/import state may bleed across games. Audit RA2.INI vs RA2MD.INI, checkpoints, data roots, executable detection, mods and per-game configuration. |
| A14 | P1 | R | one_game.cpp:173–178 uses /proc/self/exe; Android app process executable is not APK library/data root. Eliminate reliance on desktop executable path for Android imports or resource lookup. |
| A15 | P1 | C/R | CI combined configure lacks ccache and Gradle parity flags. CI log final link uses -static-libstdc++ while Gradle passes c++_shared and 16 KB support. Ensure one toolchain/API/STL/flags policy; prove ABI and page alignment. |
| A16 | P1 | R | engine_api.h:13–35 promises renderer/audio/event-watch cleanup. Audit SDL window ownership, Java lifecycle, thread-local storage, crash handlers, JNI references, audio focus and asynchronous SAF callbacks. |
| A17 | P1 | R | generated closure functions/traps and zero-filled placeholders are not recovered implementations. Compare RA2/YR standalone and combined closure/alias reports, trace reached traps, resolve from source/evidence rather than fabricating behavior. |
| A18 | P1 | R | reported Allied MCV plays Grizzly Tank voice. Reproduce against same unmodified game assets, audit unit identity, rules/voice mapping, sound lookup and archive precedence separately; don't assume linked engines caused it. |
| A19 | P2 | C/R | desktop executable-based CTests in combined.cmake:284–295 cannot simply execute Android .so on host. Add target-aware tests; workflow PR path filter currently omits yr/** and android/**. Validate real tests ran, not skipped. |
| A20 | P2 | R | PROGRESS.md lags CI and proposal; artifact naming, source receipts and crash symbolization must distinguish RA2-only, YR-only and combined outputs. |

## 3. Ordered work packages and gates

### G0 — establish a reliable baseline and CI contract (A01,A15,A19,A20)

1. Pin the audited branch SHA and list relevant local/uncommitted changes. Preserve standalone RA2 as its own build/packaging lane. Add standalone YR and combined jobs or a correctly gated matrix; combined failure must fail its own required check, and combined APK may consume only a verified combined result.
2. Keep failure logs/artifacts via always(), not continue-on-error. Capture actual command exit status with pipefail, explicit target existence and nonzero test counts. Use unique artifact names and manifest including SHA, run ID, NDK/API/ABI, configuration, toolchain flags, symbol/build ID and SHA256. Expand PR path filters. Distinguish build, package, test and device receipts.
3. Use consistent NDK r27.2.12479018/API24/ARM64 and c++_shared/16 KB settings unless an evidence-based migration is needed; use compiler launchers for combined too. Cache compiler results with target/toolchain/config keys and generated input hashes, not mutable transformed objects indiscriminately. Compare cold/warm correctness. Keep diagnostics upload even if build fails.
4. Run existing host importer/touch/control tests and new fixtures below on CI. Fast preflight must catch ELF mistakes before a full 1400+ object build.

Gate: baseline RA2 lane passes, failed combined fixture actually fails required check, logs remain downloadable, artifacts cannot confuse RA2-only with combined.

### G1 — fix ELF initialization in standalone YR (A04,A08,A17)

- Build a small NDK ELF fixture with ordinary/priority constructors, data-dependent constructor, guard variable, relocation and destructor, plus a pre-renamed array. Inspect with llvm-readelf -SW/-rW/-dW and llvm-nm. Establish the exact required order using original data/port semantics, not assumptions about Mach-O names.
- Make YR PRE_LINK supply the correct NDK llvm-objcopy and explicit YR object filter; replace the Android glue's admitted missing initialization path with a validated deferred unit list invoked after original data is loaded and yr_construct_globals runs, matching intended upstream order.
- Distinguish early host/port initialization from late game-unit initialization. Preserve RA2's working late list. Correctly process priority sections and already transformed objects; preserve relocation/entry order, ensure no inappropriate constructor appears in the loader's DT_INIT_ARRAY, retain lists with explicit linker rules where necessary. Do not simply move every initializer earlier.
- Avoid in-place transformation of objects consumed by different targets or caching mutated objects: deterministic staged copies or explicit build outputs/dependencies. Scripts and alias files must invalidate affected outputs; verify clean and incremental builds agree. Error on missing tool/expected section rather than silently reporting zero.
- Test actual standalone YR library load/boot with user-owned data; capture initialization counts and stages with symbolized errors. If practical, provide a temporary internal YR-only test variant without replacing the RA2 baseline.

Gate: YR standalone strict link, expected post-data constructor list derived from object inventory, no premature game-unit constructors, real boot evidence (menu and skirmish before declaring standalone playable), RA2 baseline unchanged.

### G2 — strict combined ELF link and isolation (A02,A03,A05,A07,A08,A09,A17)

- Audit complete duplicate inventory using llvm-nm/readelf and full lld diagnostic output (-Wl,--error-limit=0). Restrict any existing within-engine duplicate allowance to understood, equivalent definitions; investigate conflicting data/functions, do not normalize cross-engine duplicates away.
- Generate partial objects with correct target, PIC and actual generated ELF address aliases (response files for both engines; check alias values/sections and closure provenance). Use deterministic per-engine symbol localization or namespace rewrite, preserving only intentional cross-object contracts. Verify llvm-objcopy --keep-global-symbol behavior on fixture before applying: undefined imports stay resolvable, entry aliases are relocatable and not absolute constants, weak/COMDAT/TLS ownership and local relocations remain correct. Audit runtime library/exception symbols and JNI bridge separately. Hidden visibility alone is not equivalent to STB_LOCAL.
- Define linker boundaries using file/namespace-scope extern "C" typed declarations, with explicit retained sections/KEEP and assertions where necessary. Check dynamic symbol table only exposes intended SDL/JNI/ABI exports and normal system dependencies; no unresolved non-system symbols, no unexpected text relocations.
- Replace Mach-O marker assumptions with an ELF-specific memory ownership contract (e.g. deterministic section grouping/linker script or explicit reset manifest). Audit every mutable .data/.bss sub-section, COMMON, alignment/padding, C++ guard variables, TLS, dynamically allocated state and GOT/RELRO. Never memcpy read-only pages, host data, shared SDL state or loader metadata. Produce map file and a machine-checkable ownership/range report proving disjoint writable ranges and coverage. Validate sentinel/guard mutation and restart tests, including separate RA2/YR globals with identical names.
- Link combined with strict undefined and duplicate checks, no final --allow-multiple-definition. Keep Android-specific implementation behind platform conditionals. Do not accidentally build Mach-O bundle targets with Android flags or add two libmain outputs.

Gate: strict combined ELF fixture and real library link, validated section/alias/relocation/exports report, all required entry/initializer boundaries defined, no unexplained duplicates, RA2 and YR state isolation verified by fixture.

### G3 — lifecycle, Android bridge and restart safety (A06,A07,A09,A10,A11,A14,A16)

- Implement engine-scoped teardown: track registrations for atexit, __cxa_atexit and relevant TLS destructors; preserve reverse registration order, exactly-once semantics and DSO/unload semantics. On Android do not call Apple's __cxa_finalize_ranges, global __cxa_finalize(nullptr), or a fake no-op. Validate any interception/wrapping design with C++ fixture and compiler-generated destructor calls. Process-wide host objects remain alive across switches.
- Make reset only after previous generation fully quiescent. Explicitly define transition order: stop new callbacks/work; run required game shutdown hooks while their needed resources remain alive; stop/join timer/socket/watchdog/game workers and audio/event callbacks; safely finalize appropriate engine registrations; reset only proven engine storage; restart early host and late original-data initialization in correct order. Derive actual dependency order from existing code, not blind reordering. On failed quiescence stop switching and report diagnostics; never proceed with unsafe memcpy.
- Confirm normal Android exit, Activity recreation, background/resume, low-memory/rotation policy, audio interruptions and forced termination. Close or transfer renderer/window resources under SDL thread requirements; restore crash/log callbacks, environment, signal handlers and settings without stale pointers. Track repeated starts and resources (RSS, thread count, handles).
- Centralize Android JNI and process-wide storage services outside isolated engines where appropriate. Export exactly one nativeFolderChosen, route pending request to correct engine/generation, synchronize callback and cancellation across Java/UI/worker/native threads, release JNI references and reject callbacks for retired engines. Validate picker success/cancel/failure and rotation during import.
- Use canonical Android settings/data directories consistent with existing app; no HOME/Library path. Keep app identity and existing data. Make launcher-selected game and in-menu toggle use one persisted source of truth. Preserve RA2 data if YR import fails. Avoid /proc/self/exe as data root. Check per-game checkpoints/save directories and shared settings atomicity.
- If exhaustive analysis shows same-library in-process reset cannot be made sound without unacceptable risk, document concrete evidence and propose an alternative (one APK with separately isolated engine DSOs or process-based switching) to owner; do not silently change requested architecture. Continue safe independent milestones while waiting for architectural approval.

Gate: lifecycle fixtures prove exactly-once cleanup and independent repeated engine restarts; no leaked callbacks or live threads when reset occurs; Android JNI export and correct generation routing tested; real-device startup/switch path reaches menu of both games.

### G4 — combined Android package and launcher (A09,A10,A12,A13,A15)

- Add explicit standalone and combined build variants/targets; only one intended libmain.so in each APK, with the combined library's actual SONAME and exported SDL_main as SDLActivity expects. Ensure packaging picks the combined target, not a file renamed after an unrelated build; retain required SDL3 and libc++_shared dependencies and one JNI bridge. Avoid duplicate libraries from Gradle building every target.
- Verify ZIP native entries, ELF class/machine, DT_NEEDED, undefined symbols, load segment alignment and APK zipalign for 16 KB devices, build ID and provenance. Archive exact unstripped matching binaries, SHA256 receipts and APK metadata. Test upgrade over existing debug app without clearing data, keep debug signing separate from release signing.
- Add launcher RA2/YR selector, availability indicators, correct required data files, per-game INI/save/mod/import settings, and fallback to available game on failed or cancelled setup. No proprietary data in APK. Preserve working RA2 touch configuration and logs.

Gate: combined APK demonstrably contains both engines, valid loadable ARM64 ELF, correct launch entry and dependency set, no stale standalone artifact, successful install/update without data loss on owner device.

### G5 — gameplay correctness and regressions (A13,A16,A17,A18,A19)

Run and record separate RA2-only, YR-only, combined RA2 and combined YR results. Host tests and synthetic ELF tests are not substitute for gameplay.

- Fresh launch each game; main menu, options, intro playback/skip, skirmish setup, at least 15 minutes of active skirmish each with AI, construction, combat, unit deployment, sidebar production and pathfinding; campaign first mission with meaningful play. Record exact game data version/hash without publishing copyrighted files.
- RA2→YR→RA2 and YR→RA2→YR, repeat at least 10 switches (or record actual count if blocked); check no stale settings/audio/input/save state, crash or growing unbounded RSS/thread count. Test normal exit, restart, background/resume, interruption during import and low-memory behavior.
- Save/load each game, save→load→save, checkpoint/resume per game, separate INI and saves, no cross-game listing, canceled/failed SAF import does not delete known-good data. Existing user saves are backed up before testing, never overwritten without permission.
- Audio: music, effects, distinct unit voices incl. Grizzly Tank vs Allied MCV. Compare same data/assets and vanilla rules in standalone and combined, inspect selected unit/type ID, VoiceSelect/VoiceMove/VoiceAttack/VoiceFeedback as applicable, sound lookup and MIX precedence; log expected/actual sample IDs. Fix only evidence-supported mapping or engine bug, then add regression.
- Touch: existing cursor/tap/double-tap/deploy, drag box, two-finger action/pan/pinch, sidebar, minimap, menu/keyboard, gestures after switching. Validate performance on POCO with repeatable scenario/settings, frame time/FPS/memory and thermal context; compare standalone RA2 baseline. Profile only after correctness.
- Resolve reached closure traps from upstream/recovered source and original data mapping, preserving diagnostics for unsupported paths. Do not claim full compatibility (mods, multiplayer, all campaigns) without separate validation.
- Run upstream non-Android regression suite in CI where supported, especially shared code changes. Port Android tests through actual target harness/ADB or a supported ARM64 environment; report SKIP with reason and evidence gaps explicitly.

Gate: both games independently playable within same verified combined Android APK, repeatable switching and safe data/lifecycle behavior, no known release-blocking crash or regressions; attach reproducible receipts. Mod/multiplayer compatibility remains separate unless demonstrated.

## 4. Evidence report template (PROGRESS.md)

For every work package: ID and status (open / in progress / passed / failed / blocked); source SHA and changed paths; exact CI run/job and artifact names; tool/ABI/config; test cases and counts including failures/skips; observed diagnostics; device/build ID if tested; remaining risks and next smallest action. A green job with a suppressed failed command does not count. Do not mark an entire gate passed on a compile-only result.

## 5. Source references

Pinned source:
- [combined.cmake](https://github.com/shietgrupe-cpu13/redalert2-modern/blob/73e66d6436f532b6865aa8c1f514b67369e804df/yr/combined.cmake)
- [one_game.cpp](https://github.com/shietgrupe-cpu13/redalert2-modern/blob/73e66d6436f532b6865aa8c1f514b67369e804df/yr/combined/one_game.cpp)
- [engine_marker.c](https://github.com/shietgrupe-cpu13/redalert2-modern/blob/73e66d6436f532b6865aa8c1f514b67369e804df/yr/combined/engine_marker.c)
- [defer_initializers.py](https://github.com/shietgrupe-cpu13/redalert2-modern/blob/73e66d6436f532b6865aa8c1f514b67369e804df/yr/tools/defer_initializers.py)
- yr/yr.cmake, yr/glue/yr_host_glue.cpp, ra2/ra2.cmake, ra2/glue/rb_host_glue.cpp, platform/sdl/main.cpp, platform/sdl/engine_api.h, platform/android/host_android.cpp, port/src/run_progress.cpp, port/src/kernel32.cpp, android/app/build.gradle, android/app/jni/CMakeLists.txt, CMakeLists.txt, .github/workflows/android.yml, PROGRESS.md, docs/ANDROID-PORT.md.
- [CI run 49055853984](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/49055853984).

Audit limitations: focused static review of the above files and one CI log, not exhaustive review of every generated or recovered unit, Java class, upstream dependency, current private reference repo, or device runtime. Risk entries are hypotheses to verify, not confirmed crashes. New commits may resolve findings; re-check HEAD before work.

---

## Status appendix (maintained by the implementation, 2026-12-13)

The findings above are the audit's snapshot and are kept unchanged. A06 is **reopened**
by a second audit at 0dca06b:

- start_linked(game) ran the engine's static initialisers before
  engine_teardown::enter(game), so their exit registrations were attributed to the
  host. Fixed: the engine's ownership scope now opens before its initialisers.
- Registration tracking is generation-aware (a number per engine start) and
  synchronized; inalize(engine, generation) runs exactly that generation's
  handlers, newest first, exactly once.
- A host registration whose real registrar is unreachable now returns failure
  (nonzero), never silent success.
- Still open: proving no surviving engine thread touches reset memory; an ABI-level
  fixture of the interposed __cxa_atexit (the host fixture calls the helpers
  directly); and the packaged libmain.so provenance check (libra2yr-one.so).