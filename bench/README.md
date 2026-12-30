# Android benchmarks

## Fixed YR skirmish

Select YR and a mod in the launcher, then exit the app. Use a connected, unlocked device that can stay in the foreground. Set ANDROID_SERIAL if multiple devices are connected. The script launches a match, watches the app-specific native log, stops the app after collection and removes its temporary launch file. It refuses to start over a running game.

```sh
python3 -B bench/device.py --map "Maps/Example/large.map" --opponents 7 --credits 50000 --side 0 --warmup 15 --seconds 420 --out /tmp/baseline
# Repeat on the other build with the same device, mod and settings.
python3 -B bench/device.py --map "Maps/Example/large.map" --opponents 7 --credits 50000 --side 0 --warmup 15 --seconds 420 --out /tmp/candidate --compare /tmp/baseline/summary.json
python3 -B bench/analyze.py --log /tmp/candidate/ra2-native.log --scene large --json /tmp/analysis.json
```

Use a real relative map path, a valid side index and enough player slots. The default is one medium AI. Each AI uses side 1. The runner fixes the setup but gameplay can vary between runs. For late-game drops, use a large match and run for at least as long as the reported slowdown. Repeat paired runs in alternating order. Check start and end temperatures, background activity and thermal status before interpreting deltas. A null thermal reading means unavailable.

B39 and later emit benchmark markers when performance logging and a benchmark duration are enabled. FPS covers every measured present interval. The 1% low is the reciprocal of the mean duration of the slowest 1% of frames, rounded up to a whole frame. The receipt includes p95 and worst frame times. A scene or resolution change invalidates the measurement. Each run stores the raw log, launch file and summary with APK, settings and scenario hashes. Comparison checks device, setup, resolution, duration, warm-up and starting thermal status. A failed run may retain diagnostics.

For B38 use `--legacy`. Only medians of the 240-frame HUD snapshots are available, with approximate warm-up in five-second steps. Windows can overlap. Comparisons use only metrics present on both builds. The log analyzer also shows the first and last 12 full snapshots for longer, single-resolution runs. A direct skirmish's exit dialog is excluded from an unmarked gameplay trend.

With Performance stats enabled the phase lines cover map loading, SHP and voxel fetches, RLE decoding, logic, rendering, texture upload and presentation. Times are inclusive. Do not add nested phases together. Each phase records calls, cumulative milliseconds and peak time. Only phases within the benchmark markers are counted in a marked summary. Inspect the raw log for startup phases before the warm-up finishes.

## Scripted Windows scenes

Pick the game-specific scene from `scenes.json`. The Windows harness runs the scene script and records the launch manifest, device monitors, native log and analysis in the output directory.

```powershell
.\bench\run.ps1 -Scene yr-skirmish-idle -Game yr
.\bench\run.ps1 -Scene yr-skirmish-pinch -Game yr -Seconds 300 -Tag after
```

Timed scenes require B39 or later and a completion marker. The zoomcheck scripts end themselves. Measurements of the overlay overhead and touch latency still require separate device tests.
