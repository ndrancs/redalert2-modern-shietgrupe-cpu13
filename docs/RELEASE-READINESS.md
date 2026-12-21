# Android public release readiness

Audit date: 2026-12-22
Branch: `android-port`
Purpose: record what can be shipped publicly, the evidence for compatibility claims, and what is still required.

## Decision

The standard Android build can be published as an explicitly labelled **Phobos-only community test prerelease**. It is not a release-ready claim of broad Phobos mod compatibility. The separately configured Ares+Phobos build must remain private. Do not publish an APK containing the pinned `lastowl/ra2yr-ares` implementation unless the licensing conflict is resolved in writing and the combined distribution is reviewed.

No retail game files or mod assets belong in the repository or APK. Players provide their own Yuri's Revenge installation and mod files.

## B13 community test scope

The intended B13 artifact is built from the public `android-port` branch with
`RA2_PHOBOS=true` and `RA2_ARES=false`. It includes the launcher path that lets
same-game Ares-marked mods start as explicit compatibility experiments, plus
recent prerequisite, mod resource and command-rail changes. A warning or a
successful launch is not support for the missing Ares behaviors.

The default menu and sound paths are part of the reconstructed game engine;
custom mod menu themes, colors, settings and sounds have not been validated as
a complete subsystem. Ares-specific menu behavior is not implemented by the
Phobos-only APK. Mental Omega has not been shown to start a skirmish or reach
gameplay in this build.

## Compatibility supported by current evidence

These are bounded capabilities, not a claim that a named large mod works end to end:

- Android packages the reconstructed native RA2/Yuri's Revenge engine for arm64. The standard Gradle variants define `RA2_PHOBOS=true` and do not define Ares.
- Mod discovery/import infrastructure supports isolated mod folders, archive extraction and user-selected game resources. The legacy MIX reader has host and sanitizer coverage for archive structure, CRC lookup and malformed bounds.
- The port has verified native seams for `mod.ini [Renames]` file-name resolution and `[Strings]` label overrides. Numbered loose and archive-resident CSF layers are now wired into the YR path, but this batch still needs Android/native runtime validation before those layers count as supported compatibility.
- Phobos inventory reports currently distinguish 2,099 hook sites as 4 implemented, 7 integrated, 55 host-tested, 24 unsupported and 2,009 mapped; 0 are gameplay-validated. Mapping and host tests do not count as functioning game behavior.
- Feature-specific subsystem notes and the generated [Phobos completion matrix](phobos-completion-matrix.md) are the source of detail. The matrix is conservative and does not certify a complete family from one implemented seam.

## Known limits and validation gaps

- No licensed game-data scenario was available during this audit. Therefore this change set provides no new real-mod startup, menu, skirmish, tech-tree, campaign, save/load or Android-device proof.
- The existing `mission_soak.py` can run deterministic bounded campaign missions when supplied with the user's game files. New declarative assertions can reject missing outcomes, but a no-data run is a skip, not a pass.
- `mission_soak.py --assertions` now supports allowlisted fields and typed operators; its offline contract tests are part of Python preflight. It still needs user-supplied fixtures and actual scenario manifests before any gameplay claim.
- Main-menu behavior for arbitrary mods, complete prerequisites/build eligibility, custom assets and broad Phobos key coverage remain unverified. Track them by subsystem and scenario, not by hook count.
- A public test prerelease still needs a reproducible APK receipt, source revision, applicable notices, and a public corresponding-source link. Device and real-mod tests are required before upgrading compatibility claims or calling it a stable release.

## Licensing and provenance

### Engine and Android build

The repository is GPL-3.0-or-later. Vendored engine trees carry their own notices and provenance as described in `THIRD_PARTY.md`; files with Electronic Arts material also carry the upstream GPL section 7 terms. Android packaging must continue to omit all original game executables, MIX archives, maps, movies, tables, saves and third-party mod assets.

### Phobos

The read-only Phobos checkout is pinned at `6878a4949cc54e19cf998b7b7656091779485d0f` and its `LICENSE.md` is GPL-3.0. Reuse or adaptation of its code is compatible with this repository's GPL licensing, subject to preserving copyright/SPDX notices, marking modifications, providing the corresponding source and build scripts, and including the GPL text and third-party notices with the distributed APK. No YRpp headers may be copied into this repository, and saved engine-class layouts must not be changed. The pin and file-level provenance should be recorded for every reused module.

### Ares

The read-only Ares tree is pinned at `2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295`, licensed BSD-4-Clause. Its own README says the advertising clause is generally held incompatible with this repository's GPL-3.0 and instructs users not to distribute combined binaries. No separate written permission overriding that restriction was found in the checked checkout. Keep Ares-derived source and combined outputs outside public source releases, public caches, public workflow artifacts and public APKs. Ares behavior can be independently implemented from documented behavior, with clean-room provenance and tests; do not copy its source or headers.

### LastOwl and VERA20K

The pinned `.reference/lastowl-mod-support` checkout is GPL-3.0-or-later at `4629c9b763d0946bbc82379a8c2836af9d8d6e0a`. Its engine aliases and fixups target its own YR/RA2 trees, so use it as an architectural and testing reference unless a specific source module is independently shown to be compatible with our engine and adapted with recorded provenance. No code is imported from it by this audit.

VERA20K is an independent GPLv3 engine with Electronic Arts section 7 terms where applicable. Its subsystem crate boundaries, architecture guards, modular extension interfaces, headless scenario tests and explicit distinction between build success and play-test success are useful design references. It is not a drop-in engine or source dependency for this C++ port. No VERA20K source is copied here.

## Required public APK gates

1. Build from a clean, identified public `android-port` commit with Phobos-only capability flags; confirm the APK contains no Ares objects, private artifacts, game files or mod assets.
2. Publish the complete corresponding source/build scripts and exact upstream pins, plus GPL and all applicable third-party notices in the APK and release page.
3. Run the fast Python, host and sanitizer regressions; use cached CI for Android/combined engine builds. Do not expose restricted sources or derived objects through public caches.
4. Test install/upgrade on Android, then run user-supplied mod fixtures for bootstrap, menu, skirmish startup, tech-tree production, combat and save/load. Record device, game/mod versions, scenarios, outcomes and logs; mark only the tested subsystem as gameplay-validated.
5. Audit the exact APK and source disclosure before release. If any Ares-derived code is present, stop public publication until the license issue is resolved.

## Testing performed for this update

- `python -B tools/preflight.py --python --ares-fixups .reference/ra2yr-ares/fixups.json`: passed, including Ares overlap, generated inventory and mission assertion contracts.
- WSL `python3 -B tools/preflight.py --host --san`: passed, including isolated CSF discovery, CSF parsing/merge, mod.ini precedence, UTF-16 adapter, and ASan/UBSan regressions.
- `mission_soak.py --help`: confirms the new assertion interface. Real gameplay was not run because no user game data was supplied.
- The YR `Init_Expansion_Files` fixup generated successfully and the Ares overlap checker passed. The native Android YR compile and device runtime are still pending CI.\n
