# Native mod compatibility

[The key matrix](mod-keys.csv) tracks the scope of individual Ares and Phobos options in the native engine. A family label identifies the feature being checked. The same option can appear in multiple implementations. Each row refers only to the behavior in its scope column.

- **supported** means a host test exercises that scope. The evidence column gives the test file stem under `tests/` before `_test.cpp`. Some scopes only cover parsing.
- **partial** identifies a native implementation with limits or without an end-to-end test. The evidence column gives the source file.
- **missing** marks a specific known gap.
- **unclassified** in the report means a key in one of the scanned extension families needs review. A key's absence from this table says nothing about its runtime behavior.

Host tests do not prove parity with a Windows mod. The Android APK uses native engine behavior. A requirement for Ares can still generate a warning.

## Audit unpacked mods

Run from the engine checkout with Python 3.

```sh
python3 -B tools/mod_compat.py /path/to/mod /path/to/another-mod > inventory.json
python3 -B tests/mod_compat_test.py
```

The tool reads loose INIs and standard rules and art INIs in readable, unencrypted MIX archives. It counts key occurrences before INI merges. Duplicates and inactive sections may contribute. Unclassified reporting covers SW, AttachEffect, Versus, Prerequisite, AutoDeath, Convert and InitialPayload keys. Numbered prerequisite lists and armor overrides are grouped. Review counts alongside the source INI before prioritizing changes.

The audit checks palette sizes, SHP frame tables and offsets, VXL layer tables, HVA matrices and potential VXL/HVA pairing issues. MIX indexes only contain IDs. Candidate names come from the mod's INI sections, image and icon references and loose art names. A matching ID is a lead. Packed or nested archives, base game files and arbitrary names may be absent from a scan. Companion files may come from another layer. The tool skips encrypted or malformed MIX indexes and identifies RFF files as opaque. No archive is unpacked or modified.

The host resolver test exercises loose overrides in mod, write and installation folders, case-insensitive filenames, selected MIX payloads and fallback handling for CnCNet settings. An opaque RFF filename only tests precedence. Rendering and actual playback need a device check.

## Check a skirmish

1. Open a mod and compare the same map under the shell's all-maps filter and its specific game mode. Check for same-named files in different folders, loose custom maps, and cooperative exclusions.
2. Launch from the shell. Compare the relative path in the direct launch log with the selected file. Verify the mode, included map code and explicitly forced lobby settings in the game mode log.
3. Repeat from the classic launcher. Both paths generate a private RA2MAP1 catalog. The engine checks the mod root, count and paths before using it. If the snapshot is missing or invalid the engine falls back to discovery.
4. Check prerequisite restrictions before and after capturing a factory. Test a superweapon against its house restrictions, a temporary effect through expiry, and a warhead against its target armor. Record the key, game mode, build and smallest reproducible difference for any discrepancy.

Use the [benchmark guide](../bench/README.md) for frame pacing and load-time diagnostics. Keep game assets, settings, device logs and local reports outside the public repository.
