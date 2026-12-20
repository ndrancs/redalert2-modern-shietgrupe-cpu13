# The Ares+Phobos APK lane

Status: wiring only. No Ares APK was built by this change; the local checks are
Gradle configuration checks (section 6). The full assemble needs the NDK, SDL3
and the Ares tree, and is meant to run in the private lane (section 4).

## 1. What this lane is

The standard `apk` job builds a Phobos-only combined APK (`RA2Native-phobos-<sha>.apk`).
The `ares-phobos` job builds the combined Ares+Phobos native library with
`-DRA2_YR_EXTENSION`, but packages nothing. This lane adds a real Gradle variant
that packages that same combined `ra2yr-one` library as an installable APK.

The Ares tree is BSD-4-Clause and is never merged into this GPL repository. It
is an external tree given to CMake through `RA2_YR_EXTENSION`; the APK that
links it is personal-use only and is delivered only to the private
`shietgrupe-cpu13/RA2ModernFiles` repository (PLAN2.md, PLANTOMODS.md M5).

## 2. The variant

`android/app/build.gradle` adds one build type:

```
aresDebug        # initWith debug
```

so the task is exactly:

```bash
cd android
./gradlew assembleAresDebug -PsdlSource=<SDL3 source> -PextDir=<ra2yr-ares>
```

Why a build type and not a product flavor: a flavor would rename every existing
variant (`assembleDebug` becomes `assembleStandardDebug`) and move the standard
APK to a different output directory. The build type leaves `debug` and
`release` exactly as they are - same task names, same output paths, same
`BuildConfig` - which is the "standard variant unchanged" requirement.

`aresDebug` inherits from `debug`, so it keeps:

- `applicationId io.github.ra2native.RA2` (no suffix): it upgrades the installed
  app in place instead of installing beside it;
- `versionCode 4` and `versionName 0.1.4-android B4` (the owner's bump policy
  is shared by every variant; each organized B release increments both);
- the checked-in debug keystore (the installed app's signer,
  SHA-256 `f511ff32e75cf345a415254a1a4596f04693ce438f143c696698a15ce1219e6a`),
  so `adb install -r` accepts it and imported game files survive;
- the arm64-v8a ABI, minSdk 24, targetSdk 35 and the 16 KB page-size ELF
  segments.

### One extension input

`extDir` (`-PextDir` or `RA2_EXT_DIR`) stays the single extension input. It is
forwarded to CMake as `-DRA2_YR_EXTENSION` for the native `ra2yr-one` target and
to the launcher's `BuildConfig` (`RA2_ARES`, `RA2_BUILD_MODE`), so the advertised
layers cannot diverge from the linked ones (PLANTOMODS M0.1). No second
"Ares directory" property exists.

Guards added:

- an explicit Ares task without `extDir` fails at configuration time with a
  clear message instead of packaging a Phobos-only library under an Ares name;
- the `aresDebug` variant is disabled when `extDir` is absent, so a plain
  `./gradlew assemble` never creates an Ares-named APK from a Phobos-only build.

`jni/CMakeLists.txt` needs no change: the app's `defaultConfig` already passes
`RA2_NATIVE_YR/COMBINED/ONE_EXECUTABLE`, targets `ra2yr-one`, and forwards the
extension.

## 3. APK naming

The Ares variant's APK file is named by the mode it really is:

```
RA2Native-ares-phobos-<sha>.apk
```

`<sha>` is `-PbuildSha` (the reviewed engine commit; CI passes it), else
`GITHUB_SHA`, else `local`. The mode string in `BuildConfig` stays
`ares_phobos` (the native capability contract); the file name maps `_` to `-`,
matching the release-asset spelling. Standard variants keep AGP's names
(`app-debug.apk`, `app-release-unsigned.apk`).

The public `apk` upload step was aligned to the same spelling
(`label=${mode//_/-}`); for the standard Phobos build nothing changes.

## 4. Private delivery

The Ares APK is compiled and delivered only inside the private repository. The
draft workflow is `packaging/private/ares-private.yml`.

**Where it lives:** `shietgrupe-cpu13/RA2ModernFiles` ->
`.github/workflows/ares-private.yml` (copy the draft there). It is not added to
`.github/workflows/` of this public repository and never runs there.

**Why there:** the Ares-linked objects, logs and ccache are restricted. A
private repository makes the Actions logs and the cache service private by
repository visibility, so nothing restricted becomes public. The public engine
source is still checked out from `shietgrupe-cpu13/redalert2-modern` at the
reviewed commit.

**Triggers:** `workflow_dispatch` only - no `pull_request`, no
`pull_request_target`, so a fork never gets the secret. Inputs are the full
40-hex `engine_sha` (the reviewed commit) and `ares_revision` (default
`2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295`); both are validated and the checkout
is verified against them.

**Pins used:** engine commit (input), Ares `2bbe99d...` (input), Phobos
`6878a4949cc54e19cf998b7b7656091779485d0f` (in the engine tree), SDL 3.4.2
(`ef39a2e3...`), llvm-mingw `20261020`, NDK `27.2.12479018`.

**Secrets needed in RA2ModernFiles:**

| Secret | Needed | Use |
|---|---|---|
| `RA2_PRIVATE_TOKEN` | yes | fine-grained PAT, Contents read/write on RA2ModernFiles only: the write sentinel, the APK upload and the read-back |
| `CCACHE_S3_*` (or similar) | no | only if the private ccache is moved from `actions/cache` to a private object store; the draft uses `actions/cache`, which needs no secret |
| `RA2_KEYSTORE_*` | no | the lane signs with the checked-in debug key that the installed app already uses; introducing a release signer would break `install -r` until an owner-approved migration |

**Caches:** ccache lives in `~/.cache/ccache-ares`, namespaced
(`CCACHE_NAMESPACE=ra2modernfiles-ares-private`) and keyed
`ares-ccache-<ndk>-<engine sha>-<ares sha>-<run id>` with restore prefixes. The
cache service is scoped to the private repository. The toolchain cache holds
only public SDL3/llvm-mingw tarballs.

**No artifacts:** the workflow has no `upload-artifact` step at all - no raw
log, no `.so`, no APK. The only output is the APK and its receipt in the private
release.

**Delivery:** before publishing, the workflow proves write access with a
harmless unique sentinel in `ci/` (write, read back, delete, verify 404), the
same check as `mod-inputs.yml`. It then uploads to the `nightly` release and
downloads the asset again; delivery is claimed only when the read-back SHA-256
equals the built one.

**Receipt** (`<apk>.receipt.txt`, uploaded next to the APK):

```
mode ares_phobos
engine_commit <40-hex>
ares_revision <40-hex>
phobos_revision 6878a...
sdl 3.4.2 sha256 ef39...
ndk 27.2.12479018
package io.github.ra2native.RA2
version_code 4
version_name 0.1.4-android B4
apk RA2Native-ares-phobos-<sha>.apk
sha256 <APK SHA-256>
signer_sha256 <APK signer cert SHA-256>
workflow_commit <RA2ModernFiles commit>
run <run id>
```

**APK gates before delivery:** the file name matches the mode and commit; the
packaged `BuildConfig` says `RA2_ARES=true`, `RA2_PHOBOS=true`,
`RA2_BUILD_MODE="ares_phobos"` and the expected application id; the
`libmain.so` extracted from the APK carries both game names; the CMake
`build.ninja` has `RA2_CAP_ARES=1` and `RA2_CAP_PHOBOS=1`; `zipalign -c -P 16 4`
passes; and the signer fingerprint equals the installed app's signer.

## 5. Licensing boundary

The Ares tree is fetched at an exact revision and built as an external tree. No
Ares source is copied into this repository, no Ares binary is shared, and the
APK is not distributed - it stays in private storage for personal testing until
the owner resolves the Ares licensing. The public source remains GPL-compatible
and self-contained.

## 6. Local verification actually run

Windows, JDK 17 (`E:\Android\jdk-17`), `ANDROID_HOME=E:\Android\Sdk`,
SDL3 at `E:\RA2DEC\toolchains\SDL3`, Ares tree at
`E:\Temp\ra2yr-ares-2bbe99d`, all Gradle runs `--offline`:

| Command | Result |
|---|---|
| `gradlew :app:tasks --all -PextDir=<ares>` | lists `assembleAresDebug`, `generateAresDebugBuildConfig`, `externalNativeBuildAresDebug`, ... |
| `gradlew :app:generateAresDebugBuildConfig -PextDir=<ares> -PbuildSha=2bbe99de90dd` | BUILD SUCCESSFUL; `RA2_ARES=true`, `RA2_PHOBOS=true`, `RA2_BUILD_MODE="ares_phobos"` |
| `gradlew :app:generateAresDebugBuildConfig` (no `extDir`) | fails with the configuration guard ("The Ares+Phobos variant needs the Ares extension tree...") |
| `gradlew :app:tasks --all` (no `extDir`) | no `aresDebug` tasks (variant disabled) |
| `gradlew :app:generateDebugBuildConfig` | BUILD SUCCESSFUL; standard `RA2_ARES=false`, `RA2_BUILD_MODE="phobos"` |
| init-script listing of variant outputs | `debug -> app-debug.apk`, `release -> app-release-unsigned.apk`, `aresDebug -> RA2Native-ares-phobos-2bbe99de90dd.apk` |
| YAML parse + `bash -n` on every `run:` block of the private workflow | ok |
| CMake configure (same inputs as the variant: NDK 27.2, SDL3, `-DRA2_YR_EXTENSION=E:\Temp\ra2yr-ares-2bbe99d`, combined/one-executable) | exit 0 after 273 s; `CMakeCache.txt` has `RA2_YR_EXTENSION:PATH=E:/Temp/ra2yr-ares-2bbe99d`; `build.ninja` carries `RA2_CAP_ARES=1 -DRA2_CAP_PHOBOS=1 -DRA2_HAVE_ARES=1`; the target is `ra2yr-one` -> `libmain.so` |

The configure was run directly with `cmake -S . -B %TEMP%\ra2-ares-config-check -G Ninja`
(Android toolchain file, `ANDROID_ABI=arm64-v8a`, `ANDROID_PLATFORM=android-24`,
`RA2_NATIVE_YR/COMBINED/ONE_EXECUTABLE=ON`), not through `assembleAresDebug`.

Not run: `assembleAresDebug` (a full native build - no `libmain.so` exists, only
build files) and any device install. **No APK was built or claimed.**

## 7. Integration requirements for the lead

Shared files changed in this branch:

- `android/app/build.gradle` - the `aresDebug` build type, the guard, the
  variant enable rule and the APK naming.
- `.github/workflows/android.yml` - one naming line in the private upload step
  (`label=${mode//_/-}`); standard Phobos behaviour is unchanged.
- `packaging/private/ares-private.yml` - new draft, to be copied to
  `RA2ModernFiles:.github/workflows/ares-private.yml`.
- `docs/ARES-APK-LANE.md` - this document.

No change to `android/app/jni/CMakeLists.txt`, `android/settings.gradle` or the
native CMake targets is needed. After merging, the private workflow must be
dispatched with an engine SHA that contains the merge; `RA2_PRIVATE_TOKEN` must
exist in RA2ModernFiles.
