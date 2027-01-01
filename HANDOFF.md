# RA2Modern handoff

Updated 2027-01-01 UTC. Checkout: `/tmp/ra2modern-mod-compat`, branch `codex/mod-compatibility`. Remote target: `shietgrupe-cpu13/redalert2-modern:android-upstream-next`.

## Goal and current device

Continue improving Phobos/Ares compatibility and Android FPS without changing gameplay cadence or dropping unit behavior. Stress target is 5,000 active units; do not promise smooth 60 FPS at that population. Connected device: Xiaomi `2412DPC0AG`, Mali-G720 MC7, GLES 3.2, 1220x2712, ADB serial `emulator-5554`. The user mentioned a Galaxy F22/Mali-G52; that is not the device currently connected. Benchmarks must use the modified shell route.

Ares is not available in these APKs. The private build workflow currently builds Phobos only.

## Current code and installed APK

Current pushed engine HEAD: `7db7027f` (`fix(bench): allow slow mod startup before profiling`), branch `codex/mod-compatibility`. The latest Actions run is [53017800475](https://github.com/shietgrupe-cpu13/redalert2-modern/actions/runs/53017800475); arm64, combined, and APK jobs succeeded. Its Phobos APK is installed, versionCode 45 / versionName `0.1.11-android B45`, SHA-256 `ad11241bd905b070d7ff2aac8b08ba08363597008fdb4c266f330860c04e2af6`. APK: `/tmp/ra2-latest-apk/RA2Native-phobos-7db7027fcbed.apk`. The public GitHub latest release remains B37; this newer B45 comes from the Actions candidate artifact. The APK version code was not incremented, so future update/install checks must compare SHA and engine commit too.

B45 was built by public Actions run `52952683510` from source `ed33f3f604e8e24bb4e457f880b837f632f1167b`. Its Android debug-signed native library uses CMake Release optimization (`-O3`). The matching private receipt verified the APK hash. B45 is a small but repeatable improvement so far; more sampling is needed before calling it material.

The `-O3` setting is in `android/app/build.gradle`. An LTO experiment using `CMAKE_INTERPROCEDURAL_OPTIMIZATION=ON` failed at link time because LLVM found conflicting `wchar_size` module flags across engine object groups. It was reverted in commit `9d2b71ba`. Do not force `-fshort-wchar` globally; that could change ABI compatibility.

## 5k benchmark results

Scenario is `Maps/Yuri's Revenge/RiseoftheEast/2p_acrossf.map`, 2,500 per side, fixed seed, modified shell route, 800x600, thermal status 0. On this map 18 loaded unit IDs cannot be placed; the harness repeats placeable types to reach 2,500 per side. It exercises 1,657 distinct placed types out of 1,675 loaded. Keep the skipped-type list in benchmark records.

| Build | Runs | Mean FPS | Mean low-1% | Notes |
|---|---:|---:|---:|---|
| B43 | 2 | 7.486 | 3.405 | APK SHA `83d95180...` |
| B44 / `c4f30f1` | 1 exact-source run | 7.554 | 3.215 | p95 173.720 ms; APK SHA `5c8c9fc2...` |
| B45 / `-O3` | 2 | 7.780 | 3.413 | 7.767 and 7.793 FPS; p95 172.175 and 169.142 ms |

B45 averaged about +3.9% FPS versus the B43 controls and +3.0% versus the exact-source B44 run. B45 started at 39.6 C and 40.3 C; B44 started at 41.0 C. Keep the claim modest because this is a small sample and temperatures differ. Logic objects dominate: B45 spent about 35.9 seconds in `logic_objects` over 459 calls during the 60-second measurement; render spent 18.6 seconds.

A later valid 40-second B45 run (10-second warmup) completed with 9.394 FPS, low-1% 3.307, p95 145.842 ms, worst frame 492.988 ms, 376 frames, 373 logic calls, 22.620 seconds in `logic_objects`, and 12.752 seconds in `render`. It reached 2,500 units per side and included 1,657 distinct placed types. Do not compare it directly with 60-second runs; duration and measured phase mix differ. The latest phone log at `/tmp/ra2-current-logs/ra2-native.log` matches this completed run and has no native crash marker. RSS peaked at 1,002 MB during the spawn phase and ended at 921 MB. Thermal status was 0 before/after; current CPU/GPU readings were about 50 C, so this run does not indicate thermal throttling.

## PGO work in progress

Web research points to Clang Profile-Guided Optimization as the next compiler experiment: it uses a representative runtime profile for inlining and code layout. Android apps must explicitly call the profile write function because app termination does not run `atexit` handlers. Sources: [Android NDK PGO](https://developer.android.com/ndk/guides/pgo), [Simpleperf](https://developer.android.com/ndk/guides/simpleperf).

Commits `095aec0c` through `9b6f7534` add opt-in instrumentation and profile-use CMake modes. PGO generation is controlled by the `pgo_generate` input to `.github/workflows/android-phobos-private.yml`; generated builds get a `-pgo` APK suffix. `bench/device.py --pgo` passes a private app-files profile path, and `host.cpp` writes the profile after the benchmark finishes.

Instrumented APK: `/tmp/ra2-pgo-instrumented/RA2Native-phobos-9b6f75340759-pgo.apk`, SHA-256 `e6bb02f0f75b70c0d2f3a530bad51403438b03f0cd70fbd6b1da71f73e6071c4`, source `9b6f75340759ffa2c2165c7690fd81296977097c`, Actions run `52958759874`. It compiled, passed APK verification, and was delivered successfully. It is not installed now; normal B45 was restored.

The instrumented PGO APK repeatedly exited with SIGSEGV/status 139 before a valid profile was written. The cause is unresolved; no PGO profile exists. Normal B45 was restored. PGO is not the current FPS baseline.

For later PGO work:

1. Install the verified instrumented APK, run the same command with `--pgo`, and check for `pgo: profile_write=0` plus a new `ra2-pgo-*.profraw` under `/data/user/0/io.github.ra2native.RA2/files/`.
2. Pull that file with `adb exec-out run-as io.github.ra2native.RA2 cat files/<profile> > /tmp/ra2-pgo.profraw`.
3. Merge with `llvm-profdata` from NDK 27.2.12479018 (the local `llvm-profdata` is LLVM 21.1.8, while this NDK uses an older Clang; prefer the matching NDK tool or verify compatibility explicitly).
4. Extend the private workflow to accept the profile-use input, build a normal optimized APK, install it, and run at least two matched unprofiled 5k battles.
5. Keep PGO only if the mean gain survives repeated runs and low-1%/p95 do not regress. Do not use instrumented FPS as the production comparison.

## Renderer and profiling status

- Android `platform/sdl/host.cpp` requests SDL's `opengles2` renderer. The game paints its frame in software and presents it as one streaming texture; it is not a GPU scene of per-unit meshes. Current measured `upload` + `present` is about 1 second per minute, much less than object logic and software rendering.
- The current renderer is GLES2 path even though this connected device advertises GLES 3.2. Do not add Vulkan/instancing/shader settings as FPS fixes without a replacement renderer and matched measurements.
- CI run `53012493023` rebuilt the B45 source and uploaded `RA2Native-phobos-symbols-ed33f3f604e8e24bb4e457f880b837f632f1167b`. The unstripped library build ID matches the original B45 APK (`5544031101778312abbf1a740cac66ea67e4b73d`). Artifact is downloaded at `/tmp/ra2-profile-build/symbols/build/intermediates/cxx/Release/5s3r6f4l/obj/arm64-v8a/libmain.so`.
- `bench/device.py` compares new session marker values and slices the log at that marker because Android can deny log deletion and the engine may truncate it. Startup timeout is configurable with `--startup-timeout` (default 600 s). The valid profile at `/tmp/ra2-profile-build/ra2-5k-awake-report.txt` has 10,584 samples, zero lost, and was captured only after both 2,500-unit rosters were confirmed and battle had started. Its top self samples are voxel rendering 9.71%, `TechnoClass::Detach` 6.00%, regular A* 4.73%, auto-targeting 4.41%, and transparent SHP blitting 3.98%. Its call graph puts `LogicClass::AI()` at 60.41% children; hunt/target scans dominate the logic branch, with repeated `Can_Fire`, visibility, height, and map queries below `CanAutoTargetObject`. These are profile weights, not percentages of total frame time.

## Other relevant changes

- `vendor/ra2-decomp/src/techno.cpp`: auto-target checks now test for empty occupancy before the map-zone lookup and reuse `Combat_Damage()` once per occupied-cell check.
- `port/src/yr_ext_host.cpp` and `yr/glue/yr_ext_save.hpp`: O(1) extension techno-type lookup with deterministic save ordering.
- Earlier B41 fixes preserve Mental Omega forced skirmish game modes and explicit zero-AI selection; still needs a live Mental Omega lobby reproduction.
- `bench/device.py` accepts `--target all` or 1..5000 per side. Use the full shell-catalog map path above; the shorter engine-only path without `RiseoftheEast` is absent from the shell catalog.
- Current unbuilt work caches center coordinates in the profiled `CanAutoTargetObject` path and adds the Ares `General.EngineerAlwaysCaptureTech=no` tech-building threshold behavior. It does not implement Ares `EngineerDamage` or its menu checkbox; those limits are recorded in the generated feature matrix.

## Next work

1. Investigate hunt auto-targeting cost without changing AI cadence. `CanAutoTargetObject` and `Can_Fire` account for much of `LogicClass::AI`; audit repeated map/height/visibility/weapon checks and mod callbacks before designing caches. Any cache needs explicit invalidation for movement, cloak, mind control, veterancy, weapon disable, bridge state, and house/alliance changes.
2. Investigate object detach cost and worst-frame causes separately. `TechnoClass::Detach` plus tracker removal is 8.66% combined self samples; determine whether this is target churn, tracker cleanup, or scenario transition before changing lifetime behavior. Correlate long frames against unit death/weapon effects with per-frame diagnostics.
3. Investigate the 9.71% voxel raster cost and 3.98% transparent SHP blit cost in the software renderer. Do not assume GPU instancing, shader precompile, or Vulkan will help: the current game rasterizes software frames and the texture upload/present phases are small.
4. Use Android GPU Inspector system profiling on Mali to capture GPU busy/frequency and CPU scheduling before changing SDL/GLES. The profile is CPU-dominated, but AGI data can establish whether a separate GPU limit exists at another resolution/device.
5. Revisit PGO only after isolating the instrumented-startup SIGSEGV. Slow save loading remains unverified; capture a real load session with phase timing if pursuing it.
