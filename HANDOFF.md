# RA2Modern handoff

Updated 2026-12-31 UTC. Checkout: `/tmp/ra2modern-mod-compat`, branch `codex/mod-compatibility`. Remote target: `shietgrupe-cpu13/redalert2-modern:android-upstream-next`.

## Goal and current device

Continue improving Phobos/Ares compatibility and Android FPS without changing gameplay cadence or dropping unit behavior. Stress target is 5,000 active units; do not promise smooth 60 FPS at that population. The phone is `2412DPC0AG` (1220x2712), ADB serial `emulator-5554`. Benchmarks must use the modified shell path and keep the game in the foreground.

Ares is not available in these APKs. The private build workflow currently builds Phobos only.

## Current code and installed APK

Current pushed HEAD: `4c32e76e` (`fix(bench): reject stale native benchmark receipts`). Normal B45 is installed, versionCode 45, SHA-256 `59b6a01ee7025e48072b4f1287fe16c9413f0e928204a0c3068b1e5aa0857f37`, from `/tmp/ra2-b45-download/RA2Native-phobos-ed33f3f604e8.apk`.

B45 was built by public Actions run `52952683510` from source `ed33f3f604e8e24bb4e457f880b837f632f1167b`. Its Android debug-signed native library uses CMake Release optimization (`-O3`). The matching private receipt verified the APK hash. B45 is a small but repeatable improvement so far; more sampling is needed before calling it material.

The `-O3` setting is in `android/app/build.gradle`. An LTO experiment using `CMAKE_INTERPROCEDURAL_OPTIMIZATION=ON` failed at link time because LLVM found conflicting `wchar_size` module flags across engine object groups. It was reverted in commit `9d2b71ba`. Do not force `-fshort-wchar` globally; that could change ABI compatibility.

## 5k benchmark results

Scenario is `Maps/Yuri's Revenge/RiseoftheEast/2p_acrossf.map`, 2,500 per side, fixed seed, modified shell route, 800x600, 15-second warmup, 60-second measured battle, thermal status 0. On this map 18 loaded unit IDs cannot be placed; the harness repeats placeable types to reach 2,500 per side. It still exercises 1,657 distinct placed types out of 1,675 loaded. Keep the skipped-type list in benchmark records.

| Build | Runs | Mean FPS | Mean low-1% | Notes |
|---|---:|---:|---:|---|
| B43 | 2 | 7.486 | 3.405 | APK SHA `83d95180...` |
| B44 / `c4f30f1` | 1 exact-source run | 7.554 | 3.215 | p95 173.720 ms; APK SHA `5c8c9fc2...` |
| B45 / `-O3` | 2 | 7.780 | 3.413 | 7.767 and 7.793 FPS; p95 172.175 and 169.142 ms |

B45 averaged about +3.9% FPS versus the B43 controls and +3.0% versus the exact-source B44 run. B45 started at 39.6 C and 40.3 C; B44 started at 41.0 C. Keep the claim modest because this is a small sample and temperatures differ. Logic objects dominate: B45 spent about 35.9 seconds in `logic_objects` over 459 calls during the 60-second measurement; render spent 18.6 seconds.

## PGO work in progress

Web research points to Clang Profile-Guided Optimization as the next compiler experiment: it uses a representative runtime profile for inlining and code layout. Android apps must explicitly call the profile write function because app termination does not run `atexit` handlers. Sources: [Android NDK PGO](https://developer.android.com/ndk/guides/pgo), [Simpleperf](https://developer.android.com/ndk/guides/simpleperf).

Commits `095aec0c` through `9b6f7534` add opt-in instrumentation and profile-use CMake modes. PGO generation is controlled by the `pgo_generate` input to `.github/workflows/android-phobos-private.yml`; generated builds get a `-pgo` APK suffix. `bench/device.py --pgo` passes a private app-files profile path, and `host.cpp` writes the profile after the benchmark finishes.

Instrumented APK: `/tmp/ra2-pgo-instrumented/RA2Native-phobos-9b6f75340759-pgo.apk`, SHA-256 `e6bb02f0f75b70c0d2f3a530bad51403438b03f0cd70fbd6b1da71f73e6071c4`, source `9b6f75340759ffa2c2165c7690fd81296977097c`, Actions run `52958759874`. It compiled, passed APK verification, and was delivered successfully. It is not installed now; normal B45 was restored.

The profile has not been collected yet. The phone became locked during the PGO run, so that run only returned an old `bench: DONE` line. Commit `4c32e76e` fixes the harness to require a new native session and reject an exited process; do not use the stale PGO summary. The current asynchronous user request asks them to unlock the phone and keep it awake for about two minutes.

Once unlocked:

1. Install the verified instrumented APK, run the same command with `--pgo`, and check for `pgo: profile_write=0` plus a new `ra2-pgo-*.profraw` under `/data/user/0/io.github.ra2native.RA2/files/`.
2. Pull that file with `adb exec-out run-as io.github.ra2native.RA2 cat files/<profile> > /tmp/ra2-pgo.profraw`.
3. Merge with `llvm-profdata` from NDK 27.2.12479018 (the local `llvm-profdata` is LLVM 21.1.8, while this NDK uses an older Clang; prefer the matching NDK tool or verify compatibility explicitly).
4. Extend the private workflow to accept the profile-use input, build a normal optimized APK, install it, and run at least two matched unprofiled 5k battles.
5. Keep PGO only if the mean gain survives repeated runs and low-1%/p95 do not regress. Do not use instrumented FPS as the production comparison.

## Other relevant changes

- `vendor/ra2-decomp/src/techno.cpp`: auto-target checks now test for empty occupancy before the map-zone lookup and reuse `Combat_Damage()` once per occupied-cell check.
- `port/src/yr_ext_host.cpp` and `yr/glue/yr_ext_save.hpp`: O(1) extension techno-type lookup with deterministic save ordering.
- Earlier B41 fixes preserve Mental Omega forced skirmish game modes and explicit zero-AI selection; still needs a live Mental Omega lobby reproduction.
- `bench/device.py` accepts `--target all` or 1..5000 per side and rejects stale log results using a session count. Use the full shell-catalog map path above; the shorter engine-only path without `RiseoftheEast` is absent from the shell catalog.

## Next work

1. Finish PGO collection/use and compare against B45.
2. Use PGO function counts and phase metrics to pick another targeted hot path. Object simulation is the main limit; rendering-only changes cannot remove that bottleneck.
3. Keep unit behavior, deterministic saves, tech-tree rules, and AI cadence intact. Avoid skipping simulation ticks to inflate FPS.
4. Slow save loading remains unverified; capture a real load session with phase timing if continuing that issue.
