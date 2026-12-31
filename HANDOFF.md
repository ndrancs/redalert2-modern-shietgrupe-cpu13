# RA2Modern handoff

Updated 2026-12-31 UTC. Checkout: `/tmp/ra2modern-mod-compat`, branch `codex/mod-compatibility`. Remote: `shietgrupe-cpu13/redalert2-modern`, target `android-upstream-next`.

## Current goal and limits

The owner wants broader Phobos/Ares compatibility and Android FPS improvements, with a stress target of 5,000 active units. Never promise slowdown-free 5,000-unit battles: the engine runs object AI serially, and the device profile shows that work dominates. Ares APK workflow jobs are skipped; builds are Phobos-only. Do not describe these APKs as Ares-enabled.

The current measured device is `2412DPC0AG`, screen 1220x2712. Use the modified shell route in `bench/device.py` (LauncherActivity -> ModShellActivity lobby -> RA2Activity). Device is connected over ADB as `emulator-5554`.

## Current pushed code / build

Latest pushed commit: `667cd5ba perf: hash per-techno extension type state`, pushed to `android-upstream-next`. Public Actions run `52933343588` succeeded and produced B43 (`versionCode=43`). B43 includes the per-techno extension type-state hash table and the benchmark runner's numeric target support up to 5,000 units per side. B43 is installed on the device and force-stopped after the benchmark.

Native and combined jobs passed on the prior B42 run `52929819768`. Full host regression tests passed after the latest hash-map change, including `yr_ext_save_test`; `python3 -B tests/mod_compat_test.py` passed (7 tests). `tools/preflight.py --host` passed before the benchmark-target parser change. Rerun `python3 -B tools/preflight.py --python` after edits as needed.

B43 artifact SHA-256: `83d95180aacbacdbbe23c0153adc3c5f323721e7a2158baf732c68c6b538dab2`. B42 artifact SHA-256: `3ade6a7f703d66b0928aa73735b7cc4a00809755bd2eeb69f6126abde84ce306`. B41 artifact SHA-256: `993553b2600f2abdfa4c88aef7b6dae0b5444bbb82920e1e71a25ece1846dd0c`.

## Device evidence

Scenario: Rise of the East `Maps/Yuri's Revenge/2p_acrossf.map`, deterministic sides, target 2,500 each, 5,000 total. 36 unit IDs per side were unplaceable on this map; the harness repeated spawnable types and still reached 2,500 each. The 18 IDs are `ATHENAD`, `ATHENAD_E`, `BBUSD`, `BBUSDAI`, `DMAGTNK`, `DMAGTNK_E`, `DMAGTNK_E2`, `JNAUTD`, `JNAUTD_E`, `JNAUTD_E2`, `LOCOMOTIVE`, `NUKCAND`, `NUKCAND_E`, `NUKCAND_E2`, `REPTNKD`, `REPTNKD_E`, `REPTNKD_E2`, `TRAINCAR`.

Matched B41/B42 run: 15 s warmup, 60 s measured after spawn/attack setup, same device/settings/map/target. Both completed without crash or thermal throttle:

| Build | Avg FPS | Low 1% | p95 frame | Worst frame | RSS | Temp |
|---|---:|---:|---:|---:|---:|---:|
| B41 | 9.185 | 4.027 | 144.978 ms | 467.440 ms | ~890 MB | 36.8 C, thermal 0 |
| B42 | 9.100 | 4.043 | 144.053 ms | 475.095 ms | ~950 MB | 36.1 -> 36.6 C, thermal 0 |
| B43 | 9.162 | 4.025 | 149.247 ms | 466.105 ms | ~870 MB | normal, no thermal throttle |

This is effectively the same result; replacing per-object `snprintf` crash-note formatting is not a measurable speedup. B43's unordered-map change is also within normal run variance so far; the small FPS delta does not establish a gain. Keep crash breadcrumbs and the expected O(1) map lookup unless later evidence identifies a regression.

The first B43 attempt reported B41's old metrics because `bench/device.py` reused a native log whose first line had not changed. That result is invalid. The fresh B43 log was collected after removing the old log and analyzed with `device.summary`; its run is `/tmp/ra2-shell-bench/b43-rote-2500x2-fixedlog-60s/summary.json`. `bench/device.py` now removes the stale native log before starting; this local change is not yet pushed. Rerun the host Python preflight after committing it.

B42 phase profile at 5,000 units: `logic_objects` 36,382 ms of 36,476 ms total logic over 542 calls; render 17,914 ms. This leaves room for targeted improvement, but confirms the dominant cost is per-object simulation. Earlier 1,675 per side / 3,350 total run (B40, 120 seconds) averaged 7.717 FPS, with FPS trend 15.15 first windows to 4.95 last windows and RSS ~831 MB. Avoid comparing runs of different duration, warmup, battle phase, or population as an A/B.

B42's 1,000-per-side 10-second run was incomplete because map placement stopped at 988 each; it did not crash. A 20-second 5,000-total run including spawn-up averaged 14.486 FPS and is not a steady-battle comparison. The 60-second warmed result is the useful 5k baseline.

## Latest code changes

- `port/src/port_core.cpp`: bounded-copy crash-note formatter removes printf format parsing from the per-object logic hot path. A test covers normal notes, empty detail, and truncation.
- `port/src/yr_ext_host.cpp` and `yr/glue/yr_ext_save.hpp`: `techno_types` is an `unordered_map` because `yr_ext_techno_ai` looks up the object's current type every simulation tick. Save snapshot records are separately sorted by stable object ID, so stream ordering remains deterministic.
- `bench/device.py`: `--target` now accepts `all` or 1..5000 per side; test is in `tests/mod_compat_test.py`.
- Prior B41 fixes: direct skirmish applies mod `ForcedSpawnIniOptions.GameMode` (Mental Omega Unholy Alliance requests 4), and explicit `ai_count=0` keeps all AI slots empty. These have host/build coverage but no confirmed Mental Omega lobby reproduction yet.

## Next steps

1. Commit and push the local benchmark stale-log fix and this handoff update. B43 APK is already installed and verified.
2. The valid same-route B43 result is `/tmp/ra2-shell-bench/b43-rote-2500x2-fixedlog-60s/summary.json`; B42 baseline is `/tmp/ra2-shell-bench/b42-rote-2500x2-60s/summary.json`. The unordered-map change is not a material FPS win so far.
3. Profile more narrowly before adding behavior-changing AI throttling. The next likely areas are per-object extension hooks and rendering; do not skip simulation ticks without a separate compatibility mode and deterministic test plan.
4. To diagnose reported slow save loading, capture a real save-load session with phase timing. The phone log checked so far has no save-load timing, so the cause remains unverified.

## Relevant files

- Stress runner: `bench/device.py`
- Phase metrics: `bench/metrics.py`
- Extension per-object hooks: `yr/glue/yr_ext_engine.cpp`, `port/src/yr_ext_host.cpp`
- Device runs: `/tmp/ra2-shell-bench/b42-rote-2500x2-60s/`, `/tmp/ra2-shell-bench/b41-rote-2500x2-60s/`
- Current B43 APK: `/tmp/ra2-b43-artifacts/RA2Native-phobos-667cd5ba7675.apk`
