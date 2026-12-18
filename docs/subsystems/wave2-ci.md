# Wave 2 CI: preflight, ccache, completion matrix and an independent model review

Scope: `tools/preflight.py`, the host-test/ccache lanes of
`.github/workflows/android.yml`, `tools/phobos_completion_matrix.py`, and a
spot-check of the last merged subsystem models (`yr/glue/yr_aiext.hpp`,
`yr_anim_ext.hpp`, `yr_swtype.hpp`, `yr_house.hpp`, `yr_sidebar_ui.hpp`).

No NDK/Android build was run (hard rule). The checks that were run are host
`g++` (msys2 UCRT, Windows) and the fast Python scripts; their output is in
section F. Upstream facts were read from the pinned
`.reference/Phobos` (`6878a49`) and `vendor/ra2-decomp`.

---

## A. `tools/preflight.py` against `.github/workflows/android.yml`

Line numbers are the workflow (and preflight) as committed at `999805b`.

### A1. The host manifest is complete except one test - and that one aborts the stage

| fact | evidence |
|---|---|
| the repository has 36 `tests/*_test.cpp` | `tests/` listing |
| the workflow runs 34 of them | `android.yml:77-166` |
| the manifest lists 34, exempts `engine_teardown_test` | `preflight.py:35-78` |
| `tests/yr_radsite_test.cpp` is in **none** of the three | `grep radsite .github/` = 0 hits; not in `TESTS`/`EXEMPT` |

`check_manifest()` (`preflight.py:109-114`) refuses any test file that is not
listed, so `preflight.py --host` currently fails before compiling anything:

```
preflight: test(s) not in the manifest: yr_radsite_test (add them or EXEMPT them)
```

The test is real and passes host `g++` (section F). It was delivered by the
RadSite batch and is referenced by `phobos/feature-status.json`,
`PHOBOS-HOOK-STATUS.md` and the completion matrix, but no CI lane runs it.
`docs/RADSITE-INTEGRATION.md:210` and `docs/PHOBOS-GAMEPLAY-TRIAGE.md:674`
already record this as a pending manifest edit.

`engine_teardown_test` is exempt with the comment "their own runners", but no
runner exists (`grep` over `*.py/*.yml/*.sh/*.ps1` finds only the `EXEMPT`
line) and it is an ordinary host test: it compiles and passes with
`g++ -std=c++17 -Wall -Wextra` (section F). The exemption is stale.

### A2. Flags are identical per test, but the link order is not

For the 34 shared tests, every `-I`, `-D` and source list in the manifest
matches the workflow command. The one difference is where the link flag sits:

* workflow: `... tests/mod_extract_test.cpp platform/sdl/mod_extract.cpp -DRA2_MODS_ZLIB=1 -lz` (`android.yml:96-97`; same at `99-100`)
* preflight: `... -DRA2_MODS_ZLIB=1 -lz -o exe tests/mod_extract_test.cpp platform/sdl/mod_extract.cpp` (`preflight.py:43-46, 136-138`)

`-lz` before the objects is not portable: with a linker that defaults to
`--as-needed` (or the GNU ld on Windows) it fails:

```
undefined reference to `deflateInit2_'
undefined reference to `inflate'
collect2.exe: error: ld returned 1 exit status
```

It happened here on msys2 `g++` 14.2. Moving `-lz` after the objects makes
`mod_extract_test` pass. This is a latent failure on any local Windows run of
the "shared" preflight, and it is exactly the kind of drift the manifest is
supposed to prevent.

### A3. The `--san` stage is not the workflow's sanitizer set

The workflow's ASan/UBSan list (`android.yml:183-192`) is the 20 `yr_*` tests
plus the separately built `yr_ext_host_test`. Preflight's `--san` selects every
`yr_*` test **and `capabilities_test`** (`preflight.py:131`). `capabilities_test`
is not sanitized in CI. Extra coverage is harmless, but it is a discrepancy:
either add it to the workflow loop or drop it from preflight.

Also `yr_radsite_test` is missing from both sanitizer sets, like the host set.

### A4. The workflow does not use the manifest at all

`preflight.py`'s docstring (`14-16`) says "the workflow calls this script
instead of repeating the commands", but the workflow only calls `--python`
(`android.yml:76`, `510`, `614`). The 90-line host step and the sanitizer step
are still hand-maintained duplicates, which is how A1 and A2 happened. The
manifest is the single source of truth only if CI actually runs it.

### Proposed `tools/preflight.py` diff (not applied: hard limit)

```diff
--- a/tools/preflight.py
+++ b/tools/preflight.py
@@ -33,7 +33,7 @@
-# name -> flags, extra sources, modes to build, arguments to run with.
+# name -> flags, extra sources, link libraries, modes to build, arguments to run with.
 # Mirrors the previous workflow step exactly (see docs/BATCH2-PLAN.md history).
 TESTS = [
@@ -42,7 +42,8 @@
-    dict(name='mod_extract_test', flags=['-I', 'platform/sdl', '-I', 'tests', '-DRA2_MODS_ZLIB=1', '-lz'],
+    dict(name='mod_extract_test', flags=['-I', 'platform/sdl', '-I', 'tests', '-DRA2_MODS_ZLIB=1'],
+         libs=['-lz'],
          sources=['platform/sdl/mod_extract.cpp']),
-    dict(name='mod_import_fs_test', flags=['-I', 'platform/sdl', '-I', 'tests', '-I', 'port/include', '-DRA2_MODS_ZLIB=1', '-lz'],
+    dict(name='mod_import_fs_test', flags=['-I', 'platform/sdl', '-I', 'tests', '-I', 'port/include', '-DRA2_MODS_ZLIB=1'],
+         libs=['-lz'],
          sources=['platform/sdl/mod_import.cpp', 'platform/sdl/mod_extract.cpp', 'port/src/mod_resources.cpp']),
@@ -72,7 +72,9 @@
     dict(name='yr_tooltip_text_test'),
     dict(name='yr_aiext_test'),
+    dict(name='yr_radsite_test'),
+    dict(name='engine_teardown_test'),
 ]
 
-# The tests that are not part of this script's scope (their own runners).
-EXEMPT = {'engine_teardown_test'}
+# No test is exempt: every tests/*_test.cpp is in the manifest above.
+EXEMPT = set()
@@ -133,7 +138,8 @@
-                argv += ['-o', str(exe), 'tests/%s.cpp' % name] + entry.get('sources', [])
+                argv += ['-o', str(exe), 'tests/%s.cpp' % name] + entry.get('sources', []) \
+                    + entry.get('libs', [])
@@ -93,7 +99,9 @@
     for name in JSON_MANIFESTS:
-        if (ROOT / name).exists():
-            json.loads((ROOT / name).read_text(encoding='utf-8'))
+        if not (ROOT / name).exists():
+            raise SystemExit('preflight: missing %s' % name)
+        json.loads((ROOT / name).read_text(encoding='utf-8'))
@@ -105,6 +113,8 @@
     if (ROOT / 'tests/phobos_completion_matrix_test.py').exists():
         run([sys.executable, '-B', 'tests/phobos_completion_matrix_test.py'])
+    if (ROOT / '.reference/Phobos').is_dir():
+        run([sys.executable, '-B', 'tools/phobos_completion_matrix.py', '--check'])
```

(The `yr_radsite_test` line goes in the manifest in the same position as the
sanitizer list would suggest; `EXEMPT` then keeps only truly external tests -
today that is none.)

### Proposed `.github/workflows/android.yml` diff (not applied: hard limit)

Replace the duplicated host block with the manifest, and the sanitizer block
with `--san`:

```diff
@@ -75,90 +75,6 @@
       - name: Preflight (fixups, tracker, matrix)
         run: python3 -B tools/preflight.py --python
-      - name: Host regression tests (importer, touch gestures, control schemes, command rail)
-        run: |
-          g++ -std=c++17 -Wall -Wextra -o "$RUNNER_TEMP/import_support_test" tests/import_support_test.cpp
-          ... (the 88 duplicated lines 79-166)
+      - name: Host regression tests (every test in tools/preflight.py's manifest)
+        run: python3 -B tools/preflight.py --host
@@ -179,15 +95,8 @@
       - name: Extension tests under ASan and UBSan
-        run: |
-          set -euo pipefail
-          for t in yr_ext_test ... yr_aiext_test; do
-            g++ -std=c++17 -g -fsanitize=address,undefined -fno-omit-frame-pointer -o "$RUNNER_TEMP/${t}_san" "tests/$t.cpp"
-            "$RUNNER_TEMP/${t}_san"
-          done
-          g++ ... yr_ext_host_test ...
+        run: python3 -B tools/preflight.py --san
```

The Java `ModsCatalogTest` step (`android.yml:170-177`) stays: it is not a C++
host test.

---

## B. ccache lanes

### B1. State as committed

| lane | key | writer | config source | main flags |
|---|---|---|---|---|
| `arm64` (`194-210`) | `ccache-arm64-$NDK-$sha` | yes | env vars + restored `ccache.conf` | Release, `ra2-native` |
| `apk` (`313-334`) | `ccache-combined-$NDK-$sha-apk` | yes (only) | `$RUNNER_TEMP/ccache-ci.conf` | RelWithDebInfo, `c++_shared`, flexible pages |
| `combined` (`594-611`) | `ccache-combined-$NDK-$sha-combined` | no (`actions/cache/restore`) | same config file | now the same as `apk` (`621-630`) |
| `ares-phobos` / `ares-apk` | none | - | - | correct: Ares-derived objects must not enter a public cache |
| private `ares-private.yml` | `ares-ccache-...-$run_id` | yes | env + `--set-config` | separate `CCACHE_DIR`/namespace |

### B2. What is right (verified)

* The `apk`/`combined` alignment is complete in the workflow and
  `android/app/build.gradle`: `RelWithDebInfo` (`build.gradle:70,93`),
  `ANDROID_STL=c++_shared` (`65`), `ANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON`
  (`69`), same `ra2yr-one` target (`74`). The object sets are now the same
  target with the same documented flags.
* The config lives outside the restored directory (`$RUNNER_TEMP`), so a
  restored `ccache.conf` cannot override it; `base_dir`/`hash_dir`/
  `compression` are pinned explicitly.
* `combined` is restore-only, so there is exactly one writer per namespace.

### B3. Findings

1. **`arm64` still has the old, overridable config** (`194-204`): only
   `CCACHE_MAXSIZE`/`CCACHE_COMPILERCHECK` are exported and
   `ccache --max-size=2G` writes into the cache that is then restored
   (`205-210`). Every other setting (`base_dir`, `hash_dir`, `compression`,
   `namespace`, `limit`, `sloppiness`) comes from whatever snapshot was
   restored. This is precisely the failure the other lanes just fixed; the
   arm64 lane was left behind.
2. **`hash_dir = false` with `-g` is unsound without a prefix map.** ccache's
   documentation warns that `hash_dir=false` can return wrong results when the
   compiler embeds the working directory (debug info). Both aligned lanes now
   build RelWithDebInfo (`-g`) in different build directories, and the
   `combined` lane uploads unstripped `.so` files for symbolication
   (`android.yml:660-678`). Either add
   `-ffile-prefix-map=$GITHUB_WORKSPACE=/src` / `-fdebug-prefix-map=...` to
   both lanes, or keep `hash_dir = true` in the RelWithDebInfo lanes. The
   former is the better fix (it also makes the artifacts reproducible).
3. **No machine-readable statistics and no proof of the effective config.**
   Only `ccache --show-stats` text is logged (`239-241`, `356-358`, `639-641`);
   the next measurement is again manual. Add `ccache --show-config` (proves
   which config won) and `ccache --print-stats`.
4. **The private lane repeats the restored-config bug**:
   `packages/private/ares-private.yml:148-157` runs `ccache --set-config=compression=true`
   *before* the cache is restored (`161-168`), so the snapshot's
   `ccache.conf` can undo it; `hash_dir` is not pinned either. The draft is
   private, but it should use the same `CCACHE_CONFIGPATH` file.
5. **The `-apk`/`-combined` key suffixes are noise.** `combined` never saves, so
   its exact key can never match; the suffixes only make the namespace names
   asymmetric. A single `ccache-combined-$NDK-$sha` key with the same
   `restore-keys` prefix is enough. Low priority.
6. **The `apk` cache saves whatever the failed job produced.** The `actions/cache`
   post step runs after a failed build too, so a failed `assembleDebug` can
   still save its objects. ccache entries are content-addressed, so this is
   harmless, but the runbook should not read a "saved" cache as "the lane
   succeeded".
7. The per-configuration split was decided on a measurement taken before
   `compiler_check=content`; the 2.6%/3.9% shared-cache number in
   `docs/subsystems/infra.md` is confounded and should be re-measured now that
   the flags are aligned.

### B4. What can be measured from the repository

No CI logs are available locally, so the hit rate cannot be measured. What is
checkable statically is what is above: the target and the documented flags are
now identical (`build.gradle` vs `android.yml:621-630`), the namespace has one
writer, and the remaining configuration drift is arm64 and the private lane.

### B5. `docs/subsystems/infra.md` is stale

Section B still describes the pre-fix lanes ("Every public native lane ...
sets `CCACHE_COMPILERCHECK=content` and `CCACHE_MAXSIZE=2G`", `combined`
Release) and its "Recommended workflow diff" is already applied (with one
change: the config is in `$RUNNER_TEMP`, not `$HOME/.cache`). Proposed edits:

* the lane table: `combined` is RelWithDebInfo, restore-only, prefix
  `ccache-combined-`; `apk` is the single writer;
* the paragraph at `202-208`: replace with the config-file description;
* the measured-history table: keep, but label it pre-alignment;
* "Ranked fixes" 1/3/4/5: mark 1 and 4 done, 3 partially (base_dir/hash_dir
  done, prefix-map not), 5 done;
* add the `hash_dir = false` + `-g` caveat and the arm64 lane.

---

## C. The completion matrix generator

### C1. A real bug: upstream test existence was checked in the wrong tree (fixed)

`tools/phobos_completion_matrix.py:313-317` recorded
`'exists': os.path.exists(path)` for `tests` rows. Upstream rows are paths
relative to the pinned Phobos tree (`src/...`), so they always read as missing
even when the file exists. Evidence from the committed matrix: both
`src/Locomotion/TestLocomotionClass.{cpp,h}` were `exists: no` while they are
present in `.reference/Phobos`. Fixed by resolving `upstream` rows under
`args.phobos`, with a regression assertion added to
`tests/phobos_completion_matrix_test.py` (a test-named file in the synthetic
tree must be `exists: true`).

### C2. The committed matrix was stale (regenerated)

`phobos/feature-status.json` has 26 feature rows; the committed matrix said 25.
Regenerating with the pinned tree (`--phobos .reference/Phobos`) changed
exactly the expected entries:

* the `AI/scripting extensions (script ranges, waypoint names, variables, team type)`
  feature row appears (integrated);
* `tests/yr_aiext_test.cpp` appears;
* `src/Ext/Scenario`, `src/Ext/Script`, `src/Ext/TAction`, `src/Ext/TEvent`,
  `src/Ext/Team` move from `remaining` to `integrated` (the new row matches
  them);
* the two upstream Locomotion rows become `exists: yes` (C1).

`python -B tools/phobos_completion_matrix.py --check` now passes. Before this,
the repo's only "freshness gate" was the unit test, which uses a synthetic
tree and never looked at the committed output - which is why it passed while
the matrix was stale. The preflight proposal in A adds the real `--check`
whenever the reference checkout is present.

### C3. Remaining issues (proposed, not applied)

1. **Dependency owners are raw module ids, not capabilities.**
   `build()` (`291-295`) does `if user in capabilities: capabilities[user]['dependencies'].add(root)`.
   `parse_dependencies` returns `phobos_map.module_of(file)` values, which for
   files outside a hook family are file ids. In the committed matrix 65
   `used_by` entries are not capabilities (e.g.
   `src/Ext/SWType -> src/Misc/PhobosToolTip.h`,
   `src/Ext/Techno -> src/Commands/NextIdleHarvester.cpp`), so those includes
   are dropped from the capability rows while the dependency table shows ids
   that do not exist as capabilities. Fix:

   ```diff
   -        for user in users:
   -            if user in capabilities:
   -                capabilities[user]['dependencies'].add(root)
   +        for user in users:
   +            owner = resolve_capability(user, capabilities)
   +            if owner:
   +                capabilities[owner]['dependencies'].add(root)
   ```
   (and optionally keep the raw file list in the dependency row).
2. **"Most specific matching feature row" is not what the code does.**
   `feature_status_of` (`phobos_map.py:494-498`) sorts by
   `(state rank, name)` only; specificity is decided before the call by
   `capability_matches`, which treats every matching module prefix equally.
   A specific `integrated` row therefore loses to a broad `remaining` row.
   There are 0 instances of a different winner today, so it is latent, but the
   docstring and `infra.md` promise specificity. Either implement specificity
   in the matrix tool (sort matches by matched-prefix length before calling
   `feature_status_of`) or correct the wording.
3. **Upstream "test" rows are a name heuristic.** Any upstream file whose
   basename contains `test` is listed as a test (it currently lists
   `TestLocomotionClass.h`, a class header). The docstring in the matrix is
   honest ("files whose name contains test"), but the `kind: upstream` label
   overstates it. Rename the kind to `upstream-candidate` or require a
   `tests/` directory or `*_test.cpp`/`test_*.cpp` name.
4. `inputs.phobos` records the invocation path, so `--check` is only
   reproducible when the default `.reference/Phobos` path is used. Low
   priority; either drop the path from the JSON or compare only the content
   in `--check`.

---

## D. Independent spot-check of the merged models

Checked line by line against the pinned tree. Verified correct (constants and
semantics):

* `yr_aiext.hpp` - script ranges and `PhobosScripts` values
  (`Ext/Script/Body.h:9-147`), `Mission` numbers (`vendor/ra2-decomp/include/mission.hh`
  - attack 1, move 2, qmove 3, hunt 15, patrol 25, attack-move 29),
  `PhobosTriggerEvent` 500-535/600-606 (`Ext/TEvent/Body.h:10-57`), flags/
  persistable/INI type 43 (`Ext/TEvent/Hooks.cpp:31-64`), and the local/global
  set-or-cleared event sets (`Ext/Trigger/Hooks.cpp:5-27`).
* `yr_anim_ext.hpp` - TranslucencyLevel clamp (`Utilities/Constructs.h:459`),
  keyframe `Get`/`Read` (`TemplateDef.h:2374-2569`), the DrawIt translucency
  branches (`Ext/Anim/Hooks.cpp:573-631`), AltPalette scheme
  (`636-655`), damage step (`40-97`), destroy-anim index
  (`Ext/AnimType/Body.cpp:8-39`), HideIfNoOre (`Ext/Anim/Hooks.cpp:26-31`),
  tiled interval/center (`431-461`), ChangeAnimType (`Ext/Anim/Body.cpp:198-243`).
* `yr_swtype.hpp` - defaults against `Ext/SWType/Body.h:128-216`, weighted
  choice (`Utilities/GeneralUtils.cpp:108-124`), rolls (`SWHelpers.cpp:6-41`),
  inhibitor/designator (`46-172`), launch site (`174-210`), availability
  (`212-284`), EMPulse (`286-348`), message colour (`350-380`), LimboKill
  (`FireSuperWeapon.cpp:205-263`), SW.Next (`305-348`), SW.Link (`408-469`),
  ShowTimer sort (`Ext/SWType/Hooks.cpp:35-52`), UseWeeds
  (`Hooks.cpp:109-214`).
* `yr_house.hpp` - factory plants (`Ext/House/Body.cpp:560-609`), academies
  (`Ext/BuildingType/Body.cpp:542-608`), power enhancers and health scaling
  (`Ext/BuildingType/Power.cpp:10-112`), grinding
  (`Ext/Building/Body.cpp:228-262`), adjacency (`Ext/BuildingType/Hooks.cpp:236-273`).
* `yr_sidebar_ui.hpp` - counter base X/Y 50/50/-70/2 and the default
  thresholds 0.99/0.5 and 0.75/1.0 (`Misc/Hooks.UI.cpp:101-185`,
  `Phobos.INI.cpp:15-29`), pause-menu centring (`Ext/Sidebar/Hooks.cpp:83-98`),
  column capacity and priority comparator (`SWSidebarClass.cpp:11-26,182-194`).

### Findings

| # | file | finding | severity |
|---|---|---|---|
| D1 | `yr_house.hpp` | `build_limit_result` models only the second half of `BuildLimitGroupUpgradeCheck`. Upstream's first half (`Ext/House/Body.cpp:923-1003`) returns `TemporarilyUnbuildable` unconditionally for the single-limit case once `sum >= limit + 1 - factor`; the port's `any_queued` exemption (`yr_house.hpp:390-396`) mirrors a block upstream never reaches. Either align it or state the deviation. | medium |
| D2 | `yr_swtype.hpp` | `TabIndex` is not validated to 0..3 as Phobos does (`Ext/SWType/Body.cpp:286`, `IntValidCheck`); the model accepts any int. | low |
| D3 | `yr_swtype.hpp` | `UseWeeds.Amount` defaults to the sentinel `-1` (upstream: `RulesClass::Instance->WeedCapacity`, `Body.h:195`), and `use_weeds_tick` silently disables UseWeeds for `<= 0` (`820-838`). An unresolved sentinel turns the feature off instead of using the rules value. | low |
| D4 | `yr_swtype.hpp` | `Message.Color` is `ValueableIdx<ColorScheme>` upstream (a name resolved to an index) but only numerically parsed here (`338-339`); the raw string is kept, so the host can resolve it, but `message_color_scheme` is `-1` for a named scheme. | low |
| D5 | `yr_aiext.hpp` | `script_requires_target_reachability` treats the whole 10050-10099 range as reachability-relevant; upstream lists six specific move actions (`Ext/Script/Body.cpp:80-86`). Conservative, not unsafe. | low |
| D6 | `yr_aiext.hpp` | Upstream returns `true` for an invalid or empty script (`Body.cpp:31-33`); the vector-based port returns `false` for an empty vector. If the host can pass an empty script, it must special-case it. | low |
| D7 | `yr_sidebar_ui.hpp` | `producing_progress_frame` returns `-1` for `frames == 1`, but upstream would draw frame 0 (`Ext/Sidebar/Hooks.cpp:64-66`). Change the guard to `frames <= 0`. | low |

No wrong Phobos constant was found in the five files.

---

## E. Prioritized list

1. **Add `yr_radsite_test` to the host manifest and to CI** - it currently
   never runs, and it makes `preflight.py --host` abort. (`preflight.py`,
   `android.yml`; hard limit, diffs above.)
2. **Fix the `-lz` link order in preflight** - demonstrated link failure on a
   local Windows run.
3. **Make CI actually call `preflight.py --host` / `--san`** - remove the
   duplicated host block so the manifest is authoritative; this is what
   allowed 1 and 2 to drift.
4. **Regenerate the completion matrix and run `--check` in preflight when the
   reference exists** - done for the matrix; the `--check` wiring is proposed.
5. **Bring the `arm64` ccache lane onto the controlled config file** and
   decide `hash_dir=false` vs a prefix map for the RelWithDebInfo lanes.
6. **Fix the matrix dependency-owner resolution** and the specificity wording
   (C3.1/C3.2).
7. **Update `docs/subsystems/infra.md`** to the post-alignment state.
8. **Model fixes**: D1 (build-limit semantics) first, then D2/D3/D4/D7 and the
   D5/D6 documentation.

---

## F. Check output (host g++ 14.2 msys2 UCRT / Python 3.15)

```
python -B tools/phobos_map.py --check          -> PHOBOS-HOOK-STATUS.md is up to date (0)
python -B tests/phobos_map_test.py             -> OK, 16 tests (0)
python -B tests/phobos_completion_matrix_test.py -> OK, 4 tests (0)
python -B tools/preflight.py --python          -> preflight: ok (0)
                                                 yr_units: 662 headers, 435 units (3 left out)
                                                 overlap skipped (no --ares-fixups)
python -B tools/preflight.py --host            -> FAIL: test(s) not in the manifest: yr_radsite_test (1)
python -B tools/phobos_completion_matrix.py    -> 167 capabilities, 2099 hooks, 2603 INI keys, 26 features (0)
python -B tools/phobos_completion_matrix.py --check -> the completion matrix is up to date (0)
g++ mod_extract_test.cpp mod_extract.cpp -lz -o ...  -> undefined reference to `deflateInit2_` ... (1)
g++ (with -lz after the objects)                     -> mod_extract_test passes
g++ tests/yr_radsite_test.cpp                        -> passes
g++ tests/engine_teardown_test.cpp                   -> "engine teardown: all checks passed"
preflight --host (yr_* subset, -lz moved)            -> all pass, including yr_radsite_test
```

`mod_import_fs_test` cannot be built on Windows (`sys/statvfs.h`, `symlink`):
that is a POSIX-only test and is expected to pass only on the Linux CI runner.
