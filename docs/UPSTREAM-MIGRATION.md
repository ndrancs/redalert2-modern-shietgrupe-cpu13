# Android upstream migration status

## Base and preservation

- Integration branch: `android-upstream-next`, based on Meastes `main` at `c9ec43deab254d09f83b7e1c6ef9b4c39238da8f` (2026-12-21).
- Preserved development branch: `android-port` at `b9f8e9191606dd646e3557d9515a0b91ffacfd47`; no changes were made there.
- The branch migration is in progress. No APK or gameplay compatibility is certified by this record.

## Status definitions

- **Mapped**: a source location has a current, exact or regex anchor in the pinned engine.
- **Implemented**: native behavior exists in source and has a focused regression test.
- **Integrated**: the implementation is linked into the intended Android engine/app build.
- **Runtime-verified**: the resulting Android app exercised the behavior with authorized game/mod files. Compilation, mapping, or host tests do not meet this bar.

## Current work

| Area | State | Evidence / remaining work |
|---|---|---|
| Upstream engine and decompilation | Imported on this branch | New vendor pin is `3b739e32a621c535ecd3353657958deb3a0e8954` (upstream decomp commit `e0e2c5e2f72d5d064ffb2826141d48b7ea29ce3f`), versus Android-port's older `e6d7bf2` / `a753f4f` pin. |
| SDL launcher, touch, and mod path | Upstream side retained for the seven conflicting SDL files | Current upstream already includes Android in-place game discovery, mobile touch defaults, touch/profile safeguards, launcher profiles, command rail and threaded/staged mod import. Android app wiring and all links still require native/CI verification. |
| Android CMake wiring | Implemented in `CMakeLists.txt` | Started from upstream CMake, retained Linux, sanitizer, and lifetime-DSE fixes, and added Android SDL shared-library, host, command-rail, mod-extract, zlib and engine-dialect wiring. CMake target/source names were statically checked; no full Android configure yet. |
| Resource adapters | Implemented; focused host-tested | `port/src/port_core.cpp` now composes Android map-pack/startup/source behavior with upstream `mod_resources` tables and validation. `tests/mod_resources_test.cpp` passed with g++ on Windows. Full file-precedence test is POSIX-only and was not run on this host. |
| YR source anchors | Revalidation in progress | The initial scan had 94 unmatched rows among 473 rows with `old` anchors in `yr/fixups.json`. This pass moved 13 radiation anchors from the old `src/ramfile.cpp` location to upstream's split `src/radsite.cpp`; all 13 matched the current source. It removed 17 obsolete edits where upstream already has the corrected typed/renamed code (TargetTracker cleanup, radar refresh names, pointer-safe dialog fields, etc.), and refreshed two still-needed anchors (`Main_Game` exception wrapper and CD override check). Four focused unit generations passed. 63 unmatched rows remain across other units. No stale mapping is counted as integrated. The Ares fixup overlap check independently passes: 24 external rows owned by 17 shared seams at pin `2bbe99de`. |
| Ares-derived implementation | Private / unresolved | Do not copy Ares source or headers. Current branch only carries independently authored extension glue and external fixup wiring; public-distribution review remains required. |
| LastOwl provenance | Studied as reference | Local LastOwl checkout `4629c9b763d0946bbc82379a8c2836af9d8d6e0a` is GPL-3.0-or-later. Its scripted native input, replay assertions, and separated extension build are useful test/architecture patterns. No LastOwl files were copied in this migration. |
| Runtime | Not verified | No Android APK has been built from this branch and no mod/gameplay test has run against it. |

## Verification log

- PASS: `g++ -std=c++17 -Wall -Wextra -I port/include tests/mod_resources_test.cpp port/src/mod_resources.cpp -o build-output/upstream-next-mod-resources.exe` and executable: `mod resources: all checks passed`.
- PASS: `python3 -B yr/tools/check_fixup_overlap.py E:\RA2DEC\.reference\ra2yr-ares\fixups.json` (24 rows / 17 seams).
- PASS: `python3 -B yr/tools/yr_units.py --only unit.cpp --out build-output/yr-unit-revalidation`; emitted the updated YR unit and checked all 10 unit-local anchor rows. The focused mode explicitly leaves wildcard and header coverage to the full pass.
- PASS: `python3 -B tools/preflight.py --host`; the full host suite passed on Windows. POSIX-only mod path and string tests were skipped by their declared platform gates.
- PASS: refreshed `PHOBOS-HOOK-STATUS.md` from the merged inventory and verified `python3 -B tools/phobos_map.py --check`; mapper regression suite passed (16 tests). Current report explicitly counts 4 implemented, 7 integrated, 55 host-tested, 0 gameplay-validated, 58 unresolved by tool, and 2,009 remaining.
- PASS: refreshed the Phobos completion matrix and ran its four regression tests; Phobos census checks and three converter regression suites passed.
- PASS: moved 13 RadSite source anchors to the updated split unit; `python3 -B yr/tools/yr_units.py --only radsite.cpp --out build-output/yr-radsite-revalidation` emitted the unit successfully, `tests/yr_radsite_test.cpp` passed within `tools/preflight.py --host`, and the Ares overlap check still passed.
- PASS: four more focused generators (`map.cpp`, `worlddom.cpp`, `init.cpp`, `startup.cpp`) emitted cleanly after removing edits superseded by upstream and updating the two still-needed anchors. Remaining full-pass misses: 63.
- FAIL: Android workflow run [50876779601](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/50876779601) completed in about 50 seconds; both `arm64` and `combined` stopped in Python preflight before native configure/build because 94 old anchors were unmatched at the commit tested. It has been fixed in the current unpushed source batch; rerun is pending.
- FAIL: follow-up Android workflow run [50877566643](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/50877566643) also stopped at preflight (about 50 seconds); that run contained the 13 RadSite relocations but preceded this batch of 17 upstream-superseded edits. Re-run after the present batch is committed.
- BLOCKED LOCALLY: Gradle `assembleDebug` was attempted with the installed JDK 25 and failed in Gradle 8.12/Groovy with `Unsupported class file major version 69`. The workflow supplies JDK 17; no APK is claimed from the local attempt.
- NOT RUN: successful ARM64 package, mod startup, skirmish, gameplay, save/load.

## Next actions

1. Revalidate the remaining 63 unmatched YR anchors against the new pinned source in subsystem batches; change a row only when the new source proves the replacement site, and record rows whose behavior moved or disappeared.
2. Finish porting Java/native Android lifecycle and diagnostics against the current upstream launcher APIs; compile and run targeted host tests.
3. Run the focused Linux native checks and cached Android CI on this integration branch; inspect and fix failures.
4. Compare final Android feature inventory against `android-port`; only report a feature as integrated after link evidence, and only report runtime verification after a device test.
5. Audit the public build's object/dependency graph and release notices before any public APK.
