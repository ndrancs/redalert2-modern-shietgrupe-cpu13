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
| YR source anchors | Revalidation required | New pin has 94 unmatched rows among 473 rows with `old` anchors in `yr/fixups.json`. Four `UnitClass` harvester-rate anchors were moved from `Animation` methods to current `UnitClass` wrappers, verified by the source diff and focused generation. The full generator still stops on other misses. No stale mapping is counted as integrated. The Ares fixup overlap check independently passes: 24 external rows owned by 17 shared seams at pin `2bbe99de`. |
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
- FAIL, expected migration blocker: `python3 -B tools/preflight.py --python --ares-fixups E:\RA2DEC\.reference\ra2yr-ares\fixups.json`; updated vendor source still has 94 unmatched old YR anchors.
- NOT RUN: native Android CMake/Gradle build, ARM64 package, CI, mod startup, skirmish, gameplay, save/load.

## Next actions

1. Revalidate the unmatched YR anchors against the new pinned source in subsystem batches; change a row only when the new source proves the replacement site, and record rows whose behavior moved or disappeared.
2. Finish porting Java/native Android lifecycle and diagnostics against the current upstream launcher APIs; compile and run targeted host tests.
3. Run the focused Linux native checks and cached Android CI on this integration branch; inspect and fix failures.
4. Compare final Android feature inventory against `android-port`; only report a feature as integrated after link evidence, and only report runtime verification after a device test.
5. Audit the public build's object/dependency graph and release notices before any public APK.
