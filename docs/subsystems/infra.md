# Infrastructure: the completion matrix and the ccache lanes

This note covers the two pieces of build/tracking infrastructure the Phobos +
Ares integration depends on:

1. the generated feature-completion matrix (`tools/phobos_completion_matrix.py`);
2. the ccache hit rate of `.github/workflows/android.yml`, with the measured
   history, the causes, and a ranked set of fixes plus the exact workflow diff.

Neither is an engine change. No local engine build was run for this note; the
numbers are from the repository's committed tracking data, the workflow itself
and the measurements already recorded in `PROGRESS.md`.

---

## A. The feature-completion matrix

### What it is

`docs/phobos-completion-matrix.{json,md}` is one matrix over the whole
extension surface. It is generated, never edited:

```
python -B tools/phobos_completion_matrix.py            # write both files
python -B tools/phobos_completion_matrix.py --check    # CI/local freshness gate
python -B tests/phobos_completion_matrix_test.py       # the generator's unit test
```

The `--check` form needs the pinned `.reference/Phobos` checkout (the same
read-only reference `phobos_map.py --scan` needs); without it the tree-derived
columns (INI keys, include dependencies, upstream tests) are empty. The unit
test uses a synthetic tree, so it runs everywhere.

### Inputs

| input | used for |
|---|---|
| `phobos/hooks.json` | every hook site (address, kind, name, file, line) |
| `phobos/hook-status.json` | per-site state, inherited by address and overridden field by field |
| `phobos/feature-status.json` | our feature rows: status, modules, inherited layer, seam owner, evidence, tests, limitations |
| `ares/families.json` | the Ares API families derived from `ares_hooks.h` |
| `ares/fixups-summary.json` | the Ares pin (the matrix records it; the row audit stays in `phobos_map`) |
| `.reference/Phobos` | INI read sites and field declarations, `#include` graph, upstream test files, submodule/link dependencies |

The parsing is `tools/phobos_map.py`'s: the generator imports `scan`,
`load_inventory`, `load_features`, `load_sidecar`, `merged`, `site_key`,
`module_of`, `feature_status_of`, `check_unsupported` and `cell`. It does not
re-implement the hook scanner, and it never writes `PHOBOS-HOOK-STATUS.md`, so
that generator's output and `--check` are unchanged.

### Entity model (one JSON object)

* `capabilities` - every Phobos hook family, every module a feature names with
  no hook family, and every Ares family (167 today). Each carries its hook and
  INI-key counts, the source families it includes, its matching feature rows,
  the derived status and the reason/impact of the chosen row.
* `hooks` - all 2,099 sites, with the same identity (`address|file|line|kind|name`)
  and address inheritance rule as `phobos_map`, plus the owning capability and
  state.
* `ini_keys` - the union, keyed by the exact INI string, of every literal key
  read by `.Read(..., "Key")` and every extension field declared as
  `Valueable<T>`, `Nullable<T>`, `ValueableVector<T>`, ... (2,603 today).
  Templates such as `Anchor.%s` are kept and flagged, not expanded.
* `dependencies` - the Phobos include roots (`src/Ext/Techno`, ...) with the
  capabilities that include them, plus the pinned tree's external build
  dependencies from `.gitmodules`/`Phobos.props` (YRpp, Syringe, `dbghelp`,
  `onecore`).
* `tests` - every host test a feature row names, with whether the file exists,
  plus upstream files whose name contains `test` (Phobos has essentially no
  test suite; the host evidence is ours).
* `features` - the 25 feature rows unchanged, so a consumer does not need to
  reopen `feature-status.json`.
* `summary` - entity counts and the exclusive hook/feature state counts.

### Status derivation

The ladder is `phobos_map`'s: `remaining < mapped < implemented < integrated <
host_tested < gameplay_validated`, or `unsupported` with a reason and an
owner-visible impact. A capability takes the most specific matching feature row,
chosen conservatively (ties take the worst state). A feature-only module with no
matching row is `remaining`. An INI key takes the worst status of the
capabilities it is read or declared in. No row is ever promoted: compilation is
not `integrated`, and `gameplay_validated` stays reserved for real device runs.

### Deliberate limits

* A declared field's C++ name is not always its INI key
  (`Bolt_Color[3]` is read as `Bolt.Color1..3`), so `ini_keys` records both and
  joins them only on an exact string - never by guessing.
* `%s`/`%d` keys are templates; the concrete names are built at load time.
* The Ares column is a family-level view of the 1,368-row tree; the per-row
  audit remains `docs/ares-row-audit.json` and `phobos_map`'s Ares section.
* CI cannot regenerate the tree-derived columns without the private reference
  checkout, so the committed matrix is checked locally (or by an agent with the
  reference) and the unit test is the CI gate.

The one-line wiring for the new test, next to the existing tracker test in the
`Host regression tests` step (the workflow is not edited here):

```diff
diff --git a/.github/workflows/android.yml b/.github/workflows/android.yml
index 464059b..1401467 100644
--- a/.github/workflows/android.yml
+++ b/.github/workflows/android.yml
@@ -292,24 +292,24 @@ jobs:
         run: |
           command -v ccache > /dev/null || sudo apt-get install -y ccache
           echo "CCACHE_DIR=$HOME/.cache/ccache" >> "$GITHUB_ENV"
-          # This lane's own cache (the measurement of a shared one: only 3.9%
-          # hits, since each configuration compiles a different object set).
-          # 2 GB each keeps three namespaces plus the toolchains and Gradle
-          # under the 10 GB repository quota; 5 GB each would not fit.
-          # The environment override survives the cache restore (a restored
-          # ccache.conf would otherwise set its own limit again). The compiler
-          # is checked by content, not mtime: the NDK is reinstalled on every
-          # runner, and an mtime check would invalidate every cached object.
-          echo "CCACHE_MAXSIZE=2G" >> "$GITHUB_ENV"
-          echo "CCACHE_COMPILERCHECK=content" >> "$GITHUB_ENV"
-          ccache --max-size=2G
+          # One controlled config, outside the restored cache directory: a
+          # restored ccache.conf must never override it. Paths are made
+          # workspace-relative so the apk and combined build directories hash
+          # alike, and objects are compressed to fit more of them in 2 GB.
+          printf '%s\n' \
+            'max_size = 2G' \
+            'compiler_check = content' \
+            "base_dir = $GITHUB_WORKSPACE" \
+            'hash_dir = false' \
+            'compression = true' > "$HOME/.cache/ccache-ci.conf"
+          echo "CCACHE_CONFIGPATH=$HOME/.cache/ccache-ci.conf" >> "$GITHUB_ENV"
       - name: Cache ccache
         id: ccache
         uses: actions/cache@v4
         with:
           path: ~/.cache/ccache
-          key: ccache-apk-${{ env.NDK_VERSION }}-${{ github.sha }}
-          restore-keys: ccache-apk-${{ env.NDK_VERSION }}-
+          key: ccache-combined-${{ env.NDK_VERSION }}-${{ github.sha }}-apk
+          restore-keys: ccache-combined-${{ env.NDK_VERSION }}-
       - name: assembleDebug
         run: |
           set -euo pipefail
@@ -570,18 +570,19 @@ jobs:
         run: |
           command -v ccache > /dev/null || sudo apt-get install -y ccache
           echo "CCACHE_DIR=$HOME/.cache/ccache" >> "$GITHUB_ENV"
-          # The environment override survives the cache restore (a restored
-          # ccache.conf would otherwise set its own limit again). The compiler
-          # is checked by content, not mtime: the NDK is reinstalled on every
-          # runner, and an mtime check would invalidate every cached object.
-          echo "CCACHE_MAXSIZE=2G" >> "$GITHUB_ENV"
-          echo "CCACHE_COMPILERCHECK=content" >> "$GITHUB_ENV"
-          ccache --max-size=2G
+          printf '%s\n' \
+            'max_size = 2G' \
+            'compiler_check = content' \
+            "base_dir = $GITHUB_WORKSPACE" \
+            'hash_dir = false' \
+            'compression = true' > "$HOME/.cache/ccache-ci.conf"
+          echo "CCACHE_CONFIGPATH=$HOME/.cache/ccache-ci.conf" >> "$GITHUB_ENV"
       - name: Cache ccache
-        uses: actions/cache@v4
+        # Restore only: the apk lane is the single writer of this namespace.
+        uses: actions/cache/restore@v4
         with:
           path: ~/.cache/ccache
-          key: ccache-combined-${{ env.NDK_VERSION }}-${{ github.sha }}
+          key: ccache-combined-${{ env.NDK_VERSION }}-${{ github.sha }}-combined
           restore-keys: ccache-combined-${{ env.NDK_VERSION }}-
       - name: Configure (YR + combined + one executable, arm64-v8a)
         run: |
@@ -590,10 +591,12 @@ jobs:
           export PATH="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin:$PATH"
           export RA2_LLVM_MINGW="$HOME/ra2-toolchains/$LLVM_MINGW"
           cmake -S . -B build/android-combined -G Ninja \
-            -DCMAKE_BUILD_TYPE=Release \
+            -DCMAKE_BUILD_TYPE=RelWithDebInfo \
             -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
             -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
             -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 \
+            -DANDROID_STL=c++_shared \
+            -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
             -DRA2_SDL_SOURCE="$HOME/ra2-toolchains/SDL3-$SDL_VERSION" \
             -DRA2_LLVM_MINGW="$RA2_LLVM_MINGW" \
             -DRA2_NATIVE_YR=ON -DRA2_NATIVE_COMBINED=ON -DRA2_NATIVE_ONE_EXECUTABLE=ON 2>&1 | tee combined-log.txt
```

---

## B. ccache hit rate

### The lanes as they are

| lane | what it compiles | build dir | cache prefix | build type | other flags |
|---|---|---|---|---|---|
| `arm64` | `ra2-native` (RA2 only) | `build/android` | `ccache-arm64-` | Release | - |
| `apk` | `ra2yr-one` through Gradle | `android/app/.cxx/...` | `ccache-apk-` | **RelWithDebInfo** | `ANDROID_STL=c++_shared`, flexible page sizes |
| `combined` | `ra2yr-one` | `build/android-combined` | `ccache-combined-` | **Release** | - |
| `ares-phobos` | Ares+Phobos `ra2yr-one` | `build/android-ares` | none (restricted) | Release | `RA2_YR_EXTENSION` |
| `ares-apk` | Ares+Phobos APK | Gradle | none (restricted) | debug | `extDir` |

Every public native lane currently restores and saves a namespace keyed
`ccache-<lane>-${{ env.NDK_VERSION }}-${{ github.sha }}` with a matching
`restore-keys` prefix, sets `CCACHE_COMPILERCHECK=content` and
`CCACHE_MAXSIZE=2G`, and prints `ccache --show-stats`. The two Ares lanes
deliberately keep no public ccache (PLAN2.md: Ares-derived objects are
restricted); the private lane has its own namespaced cache in
`packaging/private/ares-private.yml`.

### Measured history (from `PROGRESS.md` and the commits)

| run | arm64 | combined | apk | job wall time |
|---|---:|---:|---:|---|
| cold seed | 0% (0 hits / 510 misses) | - | - | - |
| one shared native cache | 2.6% | - | 3.9% | - |
| first per-config warm | 0% | 4.08% | 3.99% | - |
| after `compiler_check=content` | **16.6%** | **17.7%** | **19.9%** | 2m43s / 3m51s / 6m11s (from 3m46s / 5m17s / 10m23s) |

The cache ledger showed why growth had stalled earlier: three ~3.6 GiB
snapshots against a 10 GiB quota (the 2 GB limit was being reset by a restored
`ccache.conf`), and the Gradle cache evicted. After the limit was enforced the
per-configuration caches were only 0.1-0.2 GiB of their 2 GB, i.e. the cap is
not the current limiter.

### Why the hit rate is still low (ranked by evidence, not guesswork)

1. **`compiler_check` was mtime** - fixed. The NDK is reinstalled on every
   runner, so every object was invalidated each run; the flat 0/4.08/3.99%
   even after freeing quota proved it, and the jump to 16.6-19.9% after
   `content` confirms it. This was the dominant cause.
2. **The per-configuration split was decided on confounded data.** The
   2.6%/3.9% shared-cache measurement predates the `compiler_check` fix, so
   "each configuration compiles a different object set" was measured while
   *everything* was a miss. It has not been re-measured since.
3. **`apk` and `combined` compile the same target with different commands.**
   Both build `ra2yr-one`, but `apk` is RelWithDebInfo (Gradle sets it twice,
   `android/app/build.gradle`), links `c++_shared` and enables flexible page
   sizes; `combined` is Release with the default static STL and no page-size
   flag. Different options mean different ccache hashes even for identical
   sources - the duplication is complete, not partial.
4. **Absolute build paths enter the hash.** The three lanes use different
   build directories, and the `apk` lane compiles with `-g`
   (RelWithDebInfo), so ccache's default `hash_dir=true` also hashes the
   working directory. No `CCACHE_BASEDIR`, no `CCACHE_NOHASHDIR`, no
   `-ffile-prefix-map` is set.
5. **A restored `ccache.conf` can override settings the env does not pin.**
   `CCACHE_MAXSIZE`/`CCACHE_COMPILERCHECK` are exported, but `base_dir`,
   `hash_dir`, `compression`, `namespace`, `sloppiness` and `limit` are not, so
   whatever an old snapshot wrote applies.
6. **One cache generation per run.** The primary key contains
   `github.sha`, and `actions/cache` entries are immutable, so every run saves a
   new snapshot and the next run restores exactly one previous generation. A
   run cancelled by the `cancel-in-progress` concurrency group can skip the
   save, and the chain then falls back to an older commit. Within a lane this is
   inherent to `actions/cache` (a remote ccache store would avoid it).
7. **No compression.** Objects are stored uncompressed; `CCACHE_COMPRESS=true`
   fits substantially more in the same 2 GB.
8. **No machine-readable stats.** Only `ccache --show-stats` text is in the log;
   hit-rate tracking is manual.

Checked and *not* causes: no `__DATE__`/`__TIME__` is expanded in a compiled
translation unit (`VQA_DATE` exists in a vendored header but is unused); the
generated units and headers contain no timestamps or git stamps; the `#line`
paths are source-relative and the forced-include prelude paths are absolute but
inside the workspace (so `CCACHE_BASEDIR` normalises them); and the NDK path is
stable for a pinned `NDK_VERSION`.

### Ranked fixes

1. **Align `apk` and `combined`, then share one namespace.** Make the combined
   configure RelWithDebInfo with `ANDROID_STL=c++_shared` and
   `ANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON`, keep `apk` as the single writer and
   make `combined` restore-only under the same `ccache-combined-` prefix. This
   removes a complete duplicate compile of the same target; the `apk` lane is
   the slowest (6m11s) and benefits most.
2. **Re-measure a shared namespace after fix 1** (and for `arm64` separately)
   before keeping the per-configuration split. Keep `arm64` separate if it still
   does not share: it compiles the RA2-only library, not `ra2yr-one`.
3. **Normalise paths:** `CCACHE_BASEDIR=$GITHUB_WORKSPACE`,
   `CCACHE_NOHASHDIR=true`, and (for the RelWithDebInfo lane)
   `-ffile-prefix-map=$GITHUB_WORKSPACE=/src`.
4. **Stop restoring the ccache config:** point `CCACHE_CONFIGPATH` at a file
   outside `~/.cache/ccache` written by the workflow. No stale `namespace`,
   `limit`, `sloppiness` or `hash_dir` can come back from a snapshot.
5. **`CCACHE_COMPRESS=true`** to fit more objects in 2 GB.
6. **Record stats:** `ccache --print-stats` (ccache 4.x) or `--show-stats -v`
   into the uploaded log, so the next measurement is a diff, not a memory.

Expected effect, stated honestly: fix 1 can at best remove the duplicate
compile between two lanes, and fix 3 raises cross-directory reuse; the warm
ceiling is still bounded by one-generation caches and a branch that changes
every push, so expect tens of percent, not near-100%. The next run's
`ccache --show-stats` is the measurement.

### Recommended workflow diff

Applies to `.github/workflows/android.yml` (not edited here). The same
`ccache` environment block replaces the `CCACHE_MAXSIZE`/`CCACHE_COMPILERCHECK`
lines in the `arm64` step too (keeping its key); the `combined` and `apk` steps
are the high-value pair.

```diff
diff --git a/.github/workflows/android.yml b/.github/workflows/android.yml
index 464059b..1401467 100644
--- a/.github/workflows/android.yml
+++ b/.github/workflows/android.yml
@@ -292,24 +292,24 @@ jobs:
         run: |
           command -v ccache > /dev/null || sudo apt-get install -y ccache
           echo "CCACHE_DIR=$HOME/.cache/ccache" >> "$GITHUB_ENV"
-          # This lane's own cache (the measurement of a shared one: only 3.9%
-          # hits, since each configuration compiles a different object set).
-          # 2 GB each keeps three namespaces plus the toolchains and Gradle
-          # under the 10 GB repository quota; 5 GB each would not fit.
-          # The environment override survives the cache restore (a restored
-          # ccache.conf would otherwise set its own limit again). The compiler
-          # is checked by content, not mtime: the NDK is reinstalled on every
-          # runner, and an mtime check would invalidate every cached object.
-          echo "CCACHE_MAXSIZE=2G" >> "$GITHUB_ENV"
-          echo "CCACHE_COMPILERCHECK=content" >> "$GITHUB_ENV"
-          ccache --max-size=2G
+          # One controlled config, outside the restored cache directory: a
+          # restored ccache.conf must never override it. Paths are made
+          # workspace-relative so the apk and combined build directories hash
+          # alike, and objects are compressed to fit more of them in 2 GB.
+          printf '%s\n' \
+            'max_size = 2G' \
+            'compiler_check = content' \
+            "base_dir = $GITHUB_WORKSPACE" \
+            'hash_dir = false' \
+            'compression = true' > "$HOME/.cache/ccache-ci.conf"
+          echo "CCACHE_CONFIGPATH=$HOME/.cache/ccache-ci.conf" >> "$GITHUB_ENV"
       - name: Cache ccache
         id: ccache
         uses: actions/cache@v4
         with:
           path: ~/.cache/ccache
-          key: ccache-apk-${{ env.NDK_VERSION }}-${{ github.sha }}
-          restore-keys: ccache-apk-${{ env.NDK_VERSION }}-
+          key: ccache-combined-${{ env.NDK_VERSION }}-${{ github.sha }}-apk
+          restore-keys: ccache-combined-${{ env.NDK_VERSION }}-
       - name: assembleDebug
         run: |
           set -euo pipefail
@@ -570,18 +570,19 @@ jobs:
         run: |
           command -v ccache > /dev/null || sudo apt-get install -y ccache
           echo "CCACHE_DIR=$HOME/.cache/ccache" >> "$GITHUB_ENV"
-          # The environment override survives the cache restore (a restored
-          # ccache.conf would otherwise set its own limit again). The compiler
-          # is checked by content, not mtime: the NDK is reinstalled on every
-          # runner, and an mtime check would invalidate every cached object.
-          echo "CCACHE_MAXSIZE=2G" >> "$GITHUB_ENV"
-          echo "CCACHE_COMPILERCHECK=content" >> "$GITHUB_ENV"
-          ccache --max-size=2G
+          printf '%s\n' \
+            'max_size = 2G' \
+            'compiler_check = content' \
+            "base_dir = $GITHUB_WORKSPACE" \
+            'hash_dir = false' \
+            'compression = true' > "$HOME/.cache/ccache-ci.conf"
+          echo "CCACHE_CONFIGPATH=$HOME/.cache/ccache-ci.conf" >> "$GITHUB_ENV"
       - name: Cache ccache
-        uses: actions/cache@v4
+        # Restore only: the apk lane is the single writer of this namespace.
+        uses: actions/cache/restore@v4
         with:
           path: ~/.cache/ccache
-          key: ccache-combined-${{ env.NDK_VERSION }}-${{ github.sha }}
+          key: ccache-combined-${{ env.NDK_VERSION }}-${{ github.sha }}-combined
           restore-keys: ccache-combined-${{ env.NDK_VERSION }}-
       - name: Configure (YR + combined + one executable, arm64-v8a)
         run: |
@@ -590,10 +591,12 @@ jobs:
           export PATH="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin:$PATH"
           export RA2_LLVM_MINGW="$HOME/ra2-toolchains/$LLVM_MINGW"
           cmake -S . -B build/android-combined -G Ninja \
-            -DCMAKE_BUILD_TYPE=Release \
+            -DCMAKE_BUILD_TYPE=RelWithDebInfo \
             -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
             -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
             -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 \
+            -DANDROID_STL=c++_shared \
+            -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
             -DRA2_SDL_SOURCE="$HOME/ra2-toolchains/SDL3-$SDL_VERSION" \
             -DRA2_LLVM_MINGW="$RA2_LLVM_MINGW" \
             -DRA2_NATIVE_YR=ON -DRA2_NATIVE_COMBINED=ON -DRA2_NATIVE_ONE_EXECUTABLE=ON 2>&1 | tee combined-log.txt
```

The `arm64` lane keeps `ccache-arm64-`: it builds `ra2-native` (RA2 only), not
the combined target. If fix 2 shows it shares the common host/port objects, it
can join the same prefix later.
