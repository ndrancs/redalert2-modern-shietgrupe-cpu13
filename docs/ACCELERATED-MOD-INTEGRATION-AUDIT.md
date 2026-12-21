# Accelerated native mod integration — source audit and execution roadmap

Audit baseline: android-port b8b774aad560, 2026-12-21. This is an owner-requested corrective roadmap, not evidence that the proposed changes have been implemented. Re-read the current branch and local work before acting. Preserve existing working code and pending changes.

## Executive finding

The YR engine is already reconstructed. Do not treat extension integration as a fresh decompilation project. Prioritize reusable upstream implementation, complete gameplay chains, and measured runtime compatibility rather than individual hook counters.

## 1. Verified source provenance

- [gibbo101/ra2-decomp](https://github.com/gibbo101/ra2-decomp): matching reconstruction of YR 1.001.
- [meastes/redalert2-decomp](https://github.com/meastes/redalert2-decomp): supplies the vendored reconstruction snapshots to [meastes/redalert2-modern](https://github.com/meastes/redalert2-modern).
- Our YR source is `vendor/ra2-decomp/`; the separate RA2 engine is `vendor/ra2-rebuild/`. Do not select RA2 headers by default for YR integrations.
- Our audited YR PIN: e6d7bf2bf5739863a9d14d08c6d606805f0934fc (December 2 UTC). This is the commit matching the last unmatched function.
- Meastes' audited YR PIN: 3b739e32a621c535ecd3353657958deb3a0e8954. Gibbo101 main at audit: 6236db836cbee4644ae41958874e352446216bad.
- At our existing pin upstream already reports all 19,353 functions matched or reconstructed: 19,347 byte-matched C++ functions and six reconstructed assembly routines. Later upstream work improves data/link fidelity; original executable reproduction still depends on original resources and metadata. Native ARM64 behavior must be verified independently.

Use the exact pinned upstream `data/manifest.csv`, `data/functions.csv`, `data/names.csv`, source annotations, headers and generated native units as primary evidence. IDA/Capstone are fallback tools for genuine semantic ambiguity, not routine prerequisites. Evaluate re-vendoring with upstream's update script and regression gates; do not overwrite vendor trees blindly.

## 2. Confirmed false blocker: DamageArea

`tools/phobos_census.py` uses name substrings in MISSING_ENGINE to classify Class E. At the audited revision all 21 Class E sites are DamageArea-family hooks. The classifier is not proof of missing functions.

Gibbo101's pinned manifest contains:

- Original entry 0x00489280, size 4710 bytes.
- Native source symbol: Explosion_Damage.
- Source: src/combat.cpp.
- The complete body exists in our vendor/ra2-decomp/src/combat.cpp.
- Phobos/YRpp name: MapClass::DamageArea.

Reclassify these sites only after checking address containment, exact native semantics, generated units and Ares ownership. This finding proves source availability, not that all 21 extension behaviors are implemented. Investigate the entire combat/detonation chain, including Phobos-specific helpers which may not correspond to original engine functions.

## 3. Correct the conversion infrastructure

Audit the existing mapper, census, INI/lifecycle/function converters, generated proposals and dependency reports before adding more isolated hooks.

- Resolve original addresses to containing reconstructed functions using the pinned manifest and verified source markers. Preserve duplicate site identities, data/vtable patches, aliases, ambiguities, and explicit confidence. Extend existing address-based tooling rather than duplicating it.
- Establish a canonical YRpp-to-native symbol/API alias registry. Replace name-only STOP rules with evidence-based missing/available/ambiguous classifications.
- Repair the YRpp survey: the audited submodule was empty, filename/prefix heuristics can misidentify string.h as stringid.h, and RA2 headers are preferred over YR. Fetch the exact reference revision; distinguish system headers from engine APIs; use compiler-validated signature and semantic probes.
- Investigate a small reusable native Phobos module prototype using upstream GPL-compatible logic, typed adapters, lifecycle containers and serialization. Measure whether reuse beats manual integration before expanding. Do not compile original x86 hooks or assume binary layout compatibility.
- Group hooks by engine function, subsystem and player-visible behavior. Preserve the hook inventory for evidence and collision auditing, not as a mandatory work sequence. Prefer one coherent shared seam over repetitive per-key bridges where semantics allow.

## 4. Complete tech tree and gameplay systems

The audited FactoryPlant integration changes Cost_Of/GetRefund, not complete build eligibility. The house-production report lists BuildLimitGroup, multiple-factory exclusion, power enhancement and academy behavior as models or partial work.

The audited parallel AI bridge discards the result of yr_ext_house_factory_claim; the clear seam executes before Exit_Object status handling. Investigate ownership, successful/failed deployment, cancellation, destruction and queue lifecycle; do not assume tracking enforces restrictions.

Prioritize end-to-end prerequisite parsing, generic and alternate prerequisites, ownership/country/side/theater restrictions, upgrades, build limits, factory eligibility, sidebar visibility, AI decisions, production, costs/refunds and save/load. Verify inherited Ares behavior first, avoid duplicate authorities, and connect existing models before creating more detached logic.

Then address combat/damage/warhead dispatch, firing sequences, shields/AttachEffect, superweapons, rendering/UI, asset inheritance and engine switching. Use dependency-aware scheduling rather than the lowest-effort hook count.

## 5. Upstream references and gameplay qualification

- https://github.com/lastowl/ra2yr-ares — native source fixups, ares_prereq.cpp, map_hooks.py, mod_ares_keys.py, mixtool.py, tests/run_keymod.py and tests/keymod/cases.
- https://github.com/lastowl/redalert2-modern — mod-support branch and engine integration.
- https://github.com/YuriPlanet/vera20k — feature-oriented development, prerequisite rules/oracle tests, headless scenarios and batched builds.
- https://github.com/Phobos-developers/Phobos and https://github.com/Phobos-developers/Antares — pinned extension behavior references.
- Existing yr/glue/yr_harness.cpp (2072 lines at audit), upstream played checks, and IronHarborMobile where relevant.

Adapt the methodology, not incompatible source. Lastowl's Ares/Antares BSD-4-Clause code must remain within the established separate personal-testing boundary; do not distribute combined binaries. Use independently authored tests/adapters or appropriately licensed material.

Replace final-device-only qualification as the default with early automated runtime tests. Extend the existing harness with actual CanBuild/eligibility probes (the audited harness did not expose Lastowl's canbuild order), queue tests, real scenario progression, expected outcomes and crash/stall rejection. Exercise extensions on/off and combined modes, compare against original Windows behavior or trusted upstream evidence where practical. Desktop/headless results are not Android validation.

Scan locally authorized mod INIs (including MIX-contained, mode/map overrides) for required keys and dependencies; prioritize Mental Omega, D-Day, Elaina, Rise of the East and Red Resurrection based on actual blockers. Use isolated test directories, deterministic seeds, bounded runtime and explicit assertions. Keep copyrighted game/mod files and restricted inputs private; audit existing E: drive and private resources before requesting duplicate uploads.

Retest device-reported tech-tree issues and startup crashes; capture persistent per-session diagnostics and runtime asset resolution. Do not claim a specific cause without reproduction.

## 6. Throughput and CI

Caching is mandatory. Latest audited workflow 50666812823 was green; reported cache hits were ARM64 86.25%, combined 90.65%, APK 91.77%, potentially cumulative. APK assembly 4m37s; full run about 11 minutes.

- Move ARM64 cache save after compilation; reset counters after restore for accurate per-run statistics.
- Avoid unchanged generated-file rewrites, repeated full builds on wave and merge commits, and duplicate native compilation during APK packaging where exact ABI, flags, source and capability provenance match.
- Use focused local/CI checks and coherent integration batches, then full regression gates and packaging at meaningful milestones. Preserve mandatory gates; missing required compiler/tests must fail rather than silently pass.
- Investigate isolated authorized caching for restricted builds without exposing private inputs or derived artifacts through public caches.
- Parallelize independent worktrees with clear seam ownership, a shared integration lead and bounded build concurrency. Maintain the single-watcher discipline where applicable. Do not trigger builds merely for progress documentation.

## 7. Evidence and acceptance criteria

Baseline: 2099 hook sites; 2014 mapped, 4 implemented, 7 integrated, 50 host-tested, 24 unsupported, zero gameplay-validated. These are tracker states, not the percentage of the game playable.

Maintain separate measures for mapping, parsing, integrated behavior, scenario passes, startup/skirmish/production/combat/save-load compatibility, Android device proof and actual development throughput. Unsupported/not-applicable classifications require documented impact; don't count them as implemented.

First milestone: evidence-based STOP re-audit and alias mapping, a working automated prerequisite/production scenario, and a measured upstream-code reuse prototype. Then expand coherent subsystem batches according to actual mod requirements. Target a measurable improvement over recent throughput (2–3x is an aspirational starting target, not a promise); measure completed gameplay behaviors and regression outcomes, not inflated hook counts.

Preserve native engine fidelity, deterministic behavior, save compatibility, existing controls and licensing boundaries. Revise conflicting roadmap clauses where justified; record decisions and results. Continue autonomously with parallel investigation and implementation, publish verified private personal-testing milestones, and escalate genuine blockers only.

## Audit limitations

Remote source, pinned manifests, selected implementation patches, upstream test code and CI logs were inspected. No engine was executed during this audit, no local unpushed work was inspected, and no speedup or device compatibility was demonstrated. Revalidate findings against the current head before implementation.

## Current-head validation and execution update (2026-12-21)

Revalidated against `android-port` after the B8 factory lifecycle merge and the
custom rename merge (`fb6cb51`), plus the green rename wave CI run `50716474684`.
The audit's central direction holds: native source availability is not behavior
compatibility; work is grouped by shared semantics; and automated assertions
must precede any gameplay claim.

Corrections and completed items:

- DamageArea is no longer a missing-engine-function STOP. The census requires
  exact address containment, mangled symbol and source evidence. The 21 sites
  remain unimplemented Class D behavior work. To prevent divergence, the census
  now calls the canonical manifest parser and address-containment mapper in
  `tools/phobos_map.py` instead of maintaining another implementation.
- `mod.ini [Renames]` now reaches `CCFileClass::Set_Name`, with host regressions
  for renamed names. This establishes adapter behavior only; it does not prove
  a real mod's bootstrap archive registration, CSF access or menu startup.
- `mod.ini [Strings]` now overrides native `StringTable::LoadString` at its
  verified entry. UTF-8 is validated and converted into stable host-side
  UTF-16 storage. This does not load additional CSF tables from MIX archives.
- Production lifecycle evidence now includes clearing parallel-factory claims
  when a building is destroyed. This closes stale pointer ownership, not the
  complete prerequisite/sidebar/AI/queue/save-load technology-tree chain.
- The ARM64 ccache restore counters and post-build save ordering are corrected.
  Continue measuring actual per-run hit rates; do not infer acceleration from
  restored cache size.

Revised work order: the bounded legacy MIX parser and malformed-input host
tests are implemented, and mod.ini strings now reach native label lookup. Next
add multi-archive precedence and loose-vs-MIX collision fixtures, then support
extra CSF tables from verified MIX entries and connect lookup results to engine
archive resolution. Extend the harness with deterministic engine scenario assertions once
a licensed runtime fixture is available; then integrate complete prerequisite
and production chains at verified shared seams. A local `gamemd.exe` without
MIX resources is not a runtime fixture. Keep desktop/headless and Android
results separate. Avoid adding speculative Can_Build fixups while the behavior
contract and actual scenario are unavailable.

Current state is 2,099 sites: 7 integrated, 50 host-tested, 24 unsupported,
2,014 remaining, 0 gameplay-validated. These tracker states do not estimate
playable capability. Private device/runtime validation remains required before
any state reaches gameplay-validated.

The bounded MIX reader passed host and sanitizer regression tests plus arm64,
combined and Ares+Phobos CI in run `50720687546`. It covers legacy unencrypted
archive structure, CRC name lookup, and malformed bounds. It does not yet prove
engine archive precedence or mod menu compatibility.

## Converter throughput and LastOwl inventory (2026-12-21)

Classes A-C were rechecked at B11. Their existing generated inventories contain
47 Class-A sites (15 proposals, 135 masked inputs), 132 Class-B sites (0
proposals, 312 masked reasons), and 223 Class-C sites (0 proposals, 296 masked
inputs). Treat the proposal count as a converter result, not implemented
behavior. Class-B destructor anchors had been stripped of `~`, causing the
generator to select a constructor header; the converter now retains and matches
the exact destructor signature. It also masks all 25 exact destructor candidates
because the proposed `YR_Ext_Lifecycle` host side-table bridge does not exist.
No destructor fixups are emitted until the actual per-type side-table cleanup
adapter is implemented and tested. A repeated I/O bottleneck was found: anchor resolution reread the
same pinned decompilation source files per candidate hook. A bounded process
cache now shares source paths and Latin-1 source text across the three
converters and function-region analysis. Converter reports remain byte-current;
all three converter `--check` commands and Python preflight pass after
regeneration. This removes repeated disk reads but retains exact token
matching semantics.

The checked `.reference/lastowl-mod-support` checkout is GPL-3.0-or-later at
`4629c9b` (`mod-support`). Its YR/RA2 alias tables and fixups are tied to that
checkout's engine sources; the similarly named tool inventory contains native
unit, link, data and alias tooling, not a verified bulk Ares/Phobos converter.
It is useful for methodology and cross-checks, not a direct implementation
source for this YR port. No source or data was copied. The BSD-4-Clause Ares
boundary remains unchanged.

The same pass found that Class-C conversion and Class-D ranking selected a
source file from `vendor/ra2-rebuild/symbols.tsv`, which describes the separate
RA2 executable, then used only a basename to search the YR tree. Replaced that
route with exact containing-function lookup in the pinned YR manifest and the
matching `// FUNCTION: GAMEMD` start marker in that manifest's exact source
path. If either piece is absent, the site remains masked/unmapped instead of
falling back to a nearest unrelated function or a hook-name guess. Generated
Class-C evidence is now 79/223 anchored, 241 masked inputs and zero Ares
collisions; the Class-D ranking is 520 functions with 130 unmapped sites.
These are mapping counts only, not implemented behavior. The regenerated top
impact ranking now places Aircraft `Do_MISSION_ATTACK` (35), `Fire_At` (28),
`Exit_Object` (18), Bullet `AI` (18), and `Detonate` (17) at the front, which
matches the YR source and the earlier audit's expected function groups.
