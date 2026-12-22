# Android upstream migration status

## Base and preservation

- Integration branch: `android-upstream-next`, based on Meastes `main` at `c9ec43deab254d09f83b7e1c6ef9b4c39238da8f` (2026-12-21).
- Preserved development branch: `android-port` at `b9f8e9191606dd646e3557d9515a0b91ffacfd47`; no changes were made there.
- The branch migration is in progress. No APK or gameplay compatibility is certified by this record.

## Exact fork / upstream comparison

Comparison was run against the immutable refs `v0.1.10-preview` (`c9ec43d`),
`fork/android-port` (`b9f8e91`), and the shared base returned by
`git merge-base` (`ec1e5b15`, lane P104). `android-upstream-next` is a merge
descendant of both parents (`f305ef1`), so the v0.1.10-preview history is in
the branch's ancestry.

| Tree delta from the shared base | Paths |
|---|---:|
| Meastes v0.1.10-preview changed | 845 |
| fork/android-port changed | 306 |
| changed by both branches | 41 |
| changed only by Meastes | 804 |
| changed only by the fork | 265 |
| integrated HEAD differs from v0.1.10-preview | 298 |

The 298 integrated-tree differences break down into 9 paths where the fork
retains native glue deleted by v0.1.10-preview, 24 shared paths with fork
changes, and 265 fork-only paths. Seven retained glue files remain referenced
by native fixup append rows or platform wiring: `beacon_native.inc`,
`mainopt_native.inc`, `map_zones_native.inc`, `mpgamemode_native.inc`,
`multiplayer_native.inc`, `uicmnds_native.inc`, and `wsproto_native.inc`.
`drive_native.inc` and `ship_native.inc` remain in the source tree but were
removed from the active YR append list after the pinned engine update restored
their locomotor methods and data tables in `drive.cpp` and `ship.cpp`. Their old
append rows produced duplicate definitions in Android builds. The 24 shared
paths are where merge compatibility needs review; their presence alone does
not prove both patches survived.

The engine snapshot migration is present: `vendor/ra2-decomp/PIN` in the
preview and integrated branch names the same Meastes pin
`3b739e32a621c535ecd3353657958deb3a0e8954`. The integrated YR build files
`yr/yr.cmake`, `yr/combined.cmake`, `yr/combined/one_game.cpp`, and
`yr/sdk/yr_prelude.h` are byte-identical to the preview. The mod-infrastructure
review found `platform/sdl/main.cpp`, `mod_import.cpp`, `mod_import.hpp`, and
`host.cpp` also byte-identical to the preview; `port_core.cpp` and `user32.cpp`
retain fork resource and Android adapters on top of the preview behavior.

No post-v0.1.10 Meastes `main` commit was available at fetch time:
`origin/main` and `v0.1.10-preview` both resolve to `c9ec43d`. Therefore this
comparison establishes parity with that preview only, not with future upstream
work. The complete Python preflight now passes on the integrated branch. Its
full YR generator emitted all 674 headers and 467 units (three intentionally
excluded units); the Ares overlap guard passed against the pinned local Ares
fixup file.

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
| YR source anchors | Mapped and full-generator verified; native build/runtime still pending | The initial scan had 94 unmatched rows among 473 rows with `old` anchors in `yr/fixups.json`. This pass moved 13 radiation anchors from the old `src/ramfile.cpp` location to upstream's split `src/radsite.cpp`; all 13 matched the current source. It removed obsolete edits where upstream now has corrected typed/renamed code, and refreshed still-needed anchors including `Main_Game`, CD override, zoom-aware sidebar coordinates, null-safe owner-draw art, and audio CRC logging. The fixup checker now applies the same VC6 `for`-initializer normalization as `yr_units.py`, removing false misses. The latest batch reanchored map zoom to upstream's `TacticalRect`, adapted sidebar draw offsets, and matched native-width audio overlays to the new `AudioAttribs`/`AudioServiceInfo` definitions. The old callback substitutions were removed because upstream now calls `MovieHandle::Waiting()` directly. Full generation passes: 674 headers / 467 units / 3 excluded units, with zero stale fixups. This proves source mapping and generation, not native link or runtime behavior. |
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
- PASS: refreshed sidebar/radar anchors against current `TacticalRect` fields, retained zoom-aware `Yr_Sidebar_X` behavior, and widened all three command button pointer walks to `intptr_t`. Focused `radar.cpp`, `tab.cpp`, and `wwmous.cpp` generation passed.
- PASS: aligned `yr/tools/check_fixups.py` with the generator's VC6 for-initializer normalization; the checker no longer marks the transformed TabClass pointer-loop fixup missing. Corrected unmatched count: 52.
- PASS: updated the CRC diagnostic seam to upstream's `Compute_Game_CRC` name, retained the post-compute log call, and reanchored owner-draw's NUL-safe string conversion and conditional backdrop paint. Added and passed `tests/yr_fixup_checker_test.py`. Corrected unmatched count: 45.
- PASS: moved three blitter anchors from the former `blowfish.cpp` unit to upstream `blit.cpp`, including pointer-width z/alpha offsets, the HD blit core seam, and the zero z-shape buffer size. Focused blit generation passed.
- PASS: removed nine MS animation/Rocket and three progress pointer-width edits already superseded by upstream's `Surface*`, `ConvertClass*`, and named progress fields. Focused progress generation passed; corrected unmatched count: 25.
- PASS: restored the Android launcher control-profile contract in the shared native enhancement adapter. `controls=mobile` and `controls=hybrid` are now accepted and mapped to the existing four-scheme engine contract; tap-again, double-tap type-select, and double-tap timing settings are read from the launcher's persisted `enh_*` settings. Added profile parsing and mouse-mode regression assertions. `tests/controls_rules_test.cpp`, `python3 -B tools/preflight.py --host`, `g++ -fsyntax-only platform/sdl/enhancements.cpp`, and `git diff --check` passed. Android packaging and runtime touch/gameplay remain unverified.
- PASS: wired Android launcher `holdms`, `touchslop`, and `camspeed` choices into `touch.cpp`; legacy `enh_holdtime` values migrate through the native reader, and unsupported slop/speed values log and fall back. `tests/touch_gestures_test.cpp` covers sensitivity threshold, scaled pan, and invalid-value masking. The focused touch test, enhancement translation-unit syntax check, full `python3 -B tools/preflight.py --host` suite, and `git diff --check` passed. No Android package or device runtime test yet.
- PASS: revalidated the last stale YR fixup batch against Meastes v0.1.10-preview: map view now wraps the current `TacticalRect` assignment, sidebar blits call the zoom-aware offset using the upstream geometry field, and audio adapters use the upstream typed service-info/audio layouts. Removed two callback fixups already implemented directly by upstream `MovieHandle::Waiting()`. `yr_units.py` generated 674 headers and 467 units with zero unmatched anchors; `tools/preflight.py --python --ares-fixups E:\RA2DEC\.reference\ra2yr-ares\fixups.json` and `tools/preflight.py --host` passed. The overlap guard remains 24 rows / 17 shared seams. Android ARM64/combined builds and gameplay have not yet been rerun on this branch.
- FAIL: Android workflow run [50876779601](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/50876779601) completed in about 50 seconds; both `arm64` and `combined` stopped in Python preflight before native configure/build because 94 old anchors were unmatched at the commit tested.
- FAIL: Android workflow run [50877566643](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/50877566643) also stopped at preflight (about 50 seconds). The current local full generator still fails on 7 unmatched rows, so no replacement Android run has been dispatched.
- BLOCKED LOCALLY: Gradle `assembleDebug` was attempted with the installed JDK 25 and failed in Gradle 8.12/Groovy with `Unsupported class file major version 69`. The workflow supplies JDK 17; no APK is claimed from the local attempt.
- NOT RUN: successful ARM64 package, mod startup, skirmish, gameplay, save/load.

## Next actions

1. Revalidate the remaining 7 unmatched YR anchors against the new pinned source in subsystem batches; change a row only when the new source proves the replacement site, and record rows whose behavior moved or disappeared.
2. Finish porting Java/native Android lifecycle and diagnostics against the current upstream launcher APIs; compile and run targeted host tests.
3. Run the focused Linux native checks and cached Android CI on this integration branch; inspect and fix failures.
4. Compare final Android feature inventory against `android-port`; only report a feature as integrated after link evidence, and only report runtime verification after a device test.
5. Audit the public build's object/dependency graph and release notices before any public APK.
