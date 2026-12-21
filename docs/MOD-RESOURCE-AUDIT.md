# MOD-RESOURCE-AUDIT: mod asset inheritance, MIX archives and remapping

Scope: PLANTOMODS.md M3 "Asset inheritance / archive precedence" (and the mod
resource parts of "Import"). Base commit `48acdc1`, branch `agent/mod-resources`,
worktree `mod-resources`, 2026-12-16.

The initial document described an audit plus one host test. Follow-up work has
since integrated `[Renames]` into host path resolution and the engine's
`CCFileClass::Set_Name` boundary. No authorized Mental Omega or D-Day fixture
was run; this remains no compatibility claim for either mod.

## 1. What was read

| File | Role |
| --- | --- |
| `port/src/port_core.cpp` | the resolver: `host_path`, `host_path_write`, `overlay_path`, `layer_dirs`, the case-folded directory cache |
| `port/include/ra2port/win32_port.hpp` | the resolver's contract |
| `port/src/kernel32.cpp` (`FindFirstFileA`, `find_next`) | the merged directory listing built on `layer_dirs` |
| `platform/sdl/main.cpp` | mod discovery/validation and `set_mod_dir`/`set_write_dir` at start-up |
| `platform/sdl/mod_import.cpp`, `mod_catalog.hpp`, `mod_archive.hpp`, `mod_extract.hpp` | mod import, manifest, nested root, per-game selection and layer refusal |
| `vendor/ra2-decomp/src/init.cpp` (`Init_Bootstrap_Mixfiles`, `Init_Secondary_Mixfiles`) | MIX registration order |
| `vendor/ra2-decomp/src/mixfile.cpp` (`MixFileClass`, `Offset`) | MIX entry lookup order |
| `tests/mod_archive_test.cpp`, `mod_catalog_test.cpp`, `mod_extract_test.cpp`, `mod_import_fs_test.cpp` | the existing host tests |
| `E:\RA2DEC\.reference\lastowl-mod-support` (read only) | the GPL-3.0-or-later mod-infrastructure reference |

## 2. The resolver as implemented

All paths are host paths; the game path is a DOS-style relative path.

| Fact | Evidence |
| --- | --- |
| Read order for a file: the mod folder's twin, then the write folder's twin, then the installation's file | `port_core.cpp` `host_path` 354-382 (mod block first, write block second) |
| The mod twin counts only for a regular file (`S_ISREG`); a mod folder does not replace a folder path | `port_core.cpp` 364 |
| The write twin counts when the entry exists (a folder twin wins for a folder path too) | `port_core.cpp` 371-382 |
| The installation path is resolved first, component by component, keeping the disk spelling | `port_core.cpp` 338-353 |
| Directory listing order is mod, write, installation; missing twins are skipped; exact duplicates dropped | `port_core.cpp` `layer_dirs` 291-312 |
| Listings are case-folded and cached; re-read after 2 s, on mtime change, or after the port resolved a write | `port_core.cpp` 190-245 |
| A miss reports 2 (last component) or 3 (a folder on the way); a hit clears it | `port_core.cpp` 246-249, 347-349, `host_path_missing` 317 |
| Writes: a path under the mod keeps its relative part in the write folder; missing parents are created there | `port_core.cpp` `overlay_path` 392-408, `host_path_write` 410-434 |
| An absolute host path that exists is returned as-is, bypassing the layers | `port_core.cpp` 331-337 |

`FindFirstFileA` walks `layer_dirs` in order and keeps the first spelling of
each case-folded name (`kernel32.cpp` 427-457, `find_next` 93-128). A file name
present in the mod therefore hides the installation's entry of the same name
from every directory enumeration, while a name only the mod has is added.

## 3. The MIX registration path

`Init_Bootstrap_Mixfiles` (`init.cpp` 2088-2143):

1. for index 99 down to 0, `EXPANDMD%02d.MIX` if `RawFileClass(name).Is_Available()`
   (through `host_path`), each `MFCD` appended to `ExpandMix`;
2. then `RA2MD.MIX`, `RA2.MIX`, `CACHEMD.MIX`, `CACHE.MIX`, `LOCALMD.MIX`, `LOCAL.MIX`.

`MixFileClass`'s constructor appends itself to the static `List`
(`mixfile.cpp` 112) and `MixFileClass::Offset` searches `List.First()` forward
and returns the first archive that has the entry (`mixfile.cpp` 289-330).
Consequently:

- archive precedence is construction order, so `EXPANDMD99.MIX` is searched
  before `EXPANDMD01.MIX`, and every `EXPANDMD##.MIX` before `RA2MD.MIX` and
  `RA2.MIX`;
- because the listing is merged and de-duplicated, a mod's `expandmd01.mix`
  replaces (does not stack behind) the installation's `expandmd01.mix`;
- `MAPSMD*.MIX`/`MAPS*.MIX` map archives are opened by wildcard from the same
  merged listing (`init.cpp` 2205-2246), so a mod's map MIX is listed too.

**Initial finding:** only `EXPANDMD##.MIX` is opened by the base engine.
A mod whose assets live in `EXPANDMO##.MIX` (Mental Omega's layout) gets those
archives loaded only if something renames or registers them. The Ares reference
notes (`E:\RA2DEC\.reference\ra2yr-ares\docs\porting-notes.md` 83-97) record
exactly this: MO's `cncnet5mo.dll` renames `RULESMD.INI` to `RULESMO.INI`,
`EXPANDMD##.MIX` to `EXPANDMO##.MIX` and others, and Ares loads extra CSF
string tables from `EXPANDMO97.MIX`. The initial tree had no rename mechanism,
so this was a real gap. Follow-up work now applies the active mod's rename
table to host paths and filenames passed to `CCFileClass::Set_Name`; actual
game loading still needs a fixture.

## 4. The new host test

`tests/mod_asset_precedence_test.cpp` compiles `port/src/port_core.cpp` itself
(verified: it compiles cleanly on Linux with only `os::monotonic_ns` and
`progress_count` stubbed, since a plain Linux host has no `os_<platform>.cpp`).
It builds a scratch tree with an installation, a mod folder and a write folder,
then checks the resolver:

- reads: mod > write > installation for loose files, including a deep path and
  a mod file in a folder the installation lacks;
- MIX archive files: three structurally valid synthetic unencrypted MIX
  archives named `expandmd01.mix` in all three layers (the mod's is
  `EXPANDMD01.MIX` on disk): the mod's bytes are what the engine would open;
  `expandmd02.mix` resolves to the write folder, `expandmd03.mix` to the
  installation, a mod-only `expandmo97.mix` to the mod;
- case-insensitive lookup at every layer and every path component;
- missing results: 2 for a missing file, 3 for a missing folder, 0 after a hit,
  and the returned path keeps the game's spelling below the miss;
- `layer_dirs` order and composition for the root, a three-layer folder, a
  mod+installation folder, an installation-only folder, a write-only folder, a
  mod-only folder and a folder outside the layers;
- the merged listing (the `find_next` rule emulated over `layer_dirs`): one
  entry per folded name, the mod's spelling winning over the write folder's and
  the installation's;
- the write overlay: a write over a mod file goes to the write folder, parents
  are created there, the read afterwards sees the write, and the mod folder is
  never written.

Run (WSL Ubuntu-24.04, g++ 13.3):

```
g++ -std=c++17 -Wall -Wextra -I port/include -I port/src \
    tests/mod_asset_precedence_test.cpp port/src/port_core.cpp \
    -o /tmp/mod_asset_precedence_test
/tmp/mod_asset_precedence_test
```

Output (also run three times under `-fsanitize=address,undefined`, no report):

```
mod asset precedence: all checks passed
```

### What this test does not cover

- The MIX reader (`MixFileClass`) and entry lookup inside an archive: game code
  in the VC6 dialect, not host-usable. The host test covers rename decisions
  and the adapter boundary, but does not exercise actual archive entry search.
- `FindFirstFileA`/`find_next` themselves: `kernel32.cpp` is not linked by the
  test; the merge rule is read from it and emulated over `layer_dirs`.
- CSF string tables, map discovery/listing, SHP/VXL/HVA/audio/theater loading,
  archive remaps, RA2-vs-YR resource isolation, engine teardown when switching
  mods. All of these need the engine or a played fixture.

## 5. M3 requirement audit

Requirement (PLANTOMODS M3, asset inheritance) | Current evidence | Gap
--- | --- | ---
Mods are overlays; original assets are not duplicated | `set_mod_dir` is a read layer; installation stays read-only; writes go to the write folder (`main.cpp` 622/678, `port_core.cpp`) | none for the resolver; engine-level MIX lookup untested
Mod loose files | proved by `tests/mod_asset_precedence_test.cpp` | none
Mod MIX entries | the mod's MIX *file* is the one opened (proved); entries are found because `Offset` searches the archive list | entry precedence inside archives not proved; no test
Mod MIX remaps | `[Renames]` maps host paths and filenames passed to `CCFileClass::Set_Name` | adapter implemented; bootstrap and entry search remain runtime-unverified
Base loose files / MIX | proved for loose and for the archive file | entry lookup untested
User writes ahead of base, behind mod | proved (`rules.ini`, `art.ini`, writes read back) | per-game/per-mod write isolation only exercised through `main.cpp` paths, not a test
Deterministic ordering | mod > write > installation proved at resolver level; archive order documented from `init.cpp`/`mixfile.cpp` | no engine-level test of `MixFileClass::List` order
Case-insensitive names | proved for the host resolver; MIX names are upper-cased before CRC in `mixfile.cpp` | no MIX fixture with mixed-case entry names
RA2 vs YR variants | catalog has `Game=`, per-game selection keys, per-game write dir (`/YR`), combined app runs one engine | no resource-level isolation test; no RA2/YR fixture
`rules.ini`/`art.ini`/`ai.ini` | loose overlay proved generically (`rules.ini`, `ART.INI`); engine reads them by name | no test that a mod MIX INI beats a base loose INI or vice versa (engine search order)
Map packs | merged listing includes mod-only maps (`maps/b.map`); `MAPS*.MIX` opened from merged listing | no map-discovery test; no pack gatherer/unpacker (Lastowl has `gather_map_pack`); no mod map list test
CSF strings | bounded CSF parsing/merge is host-tested; numbered loose tables are read by the importer and archive tables through `CCFileClass` after expansion MIX registration; `mod.ini [Strings]` stays final and falls back to the engine table for absent labels | YR runtime compile/gameplay and MO CSF results still need verification
SHP/VXL/HVA, audio, theater | the same loose/MIX mechanism applies | no per-type fixtures or tests
Custom MIX names | a mod-only `expandmo97.mix` resolves; wildcard MIX listing merges | the base engine never opens `EXPANDMO##.MIX`; custom names are not registered
Archive remaps (`[Sources]`) | `wave/class-d-mod-sources` loads the bounded `SourceTable` from mod.ini and applies its ordered preferences in `MixFileClass::Offset`, logging an unavailable archive before normal-list fallback | per-mod engine fixture and asset precedence are not yet verified
Nested lookup and original asset fallback | resolver falls back to the installation (proved); `mod_root_of` resolves nested imports | no engine-level nested-MIX test
Synthetic same-name collisions loose/MIX | loose collisions proved; MIX file collision proved | no loose-vs-MIX-entry collision test
Mod-only and base-only assets | proved at resolver level | engine-level untested
Missing required files | `host_path_missing` 2/3 proved; catalog refuses a chosen mod that is gone (`main.cpp` 599-602) | no diagnostics for missing assets at engine level
Corrupt MIX | `mod_extract_test.cpp` covers corrupt ZIP entries; MIX corruption not handled by us | no corrupt-MIX fixture or clear error
Map discovery, localized names | none | missing
Multiple mods with the same filename | one mod is active per run; catalog has stable identities | no switching test
Switch back to vanilla | setting is per game and can be empty; `main.cpp` refuses rather than silently falls back | no engine teardown/restart test
Per game + stable mod ID writes, resume marker | `main.cpp` 668-680, 724-750 uses the mod identity; checkpoint marker per profile | flush/release/restart on switch untested
Streaming import (ZIP/RAR), SAF selection | bounded streaming ZIP import with staging/atomic rename (`mod_import.cpp`, `mod_extract.cpp`); RAR/7z rejected with a message | no RAR; no SAF picker in this path; Lastowl uses libarchive

## 6. Lastowl mod-support study (GPL-3.0-or-later)

The reference tree is licensed GPL-3.0-or-later (`LICENSE`), the same license
family as this project, so its mechanisms can be adopted with the SPDX notice
and attribution. PLANTOMODS asks to review the exact pinned revision and
license before reuse; this audit only names mechanisms.

Worth adopting, in order of value for MO/D-Day:

1. **`[Renames]`** (`mod_import.hpp` 24-25, `port_core.cpp` `set_mod_renames`,
   `yr/fixups.json` applies it in `CCFileClass`). This is the mechanism that
   makes MO's archives load (`EXPANDMD##`→`EXPANDMO##`, `RULESMD`→`RULESMO`),
   and applying it in `CCFileClass` covers names inside MIX archives too.
2. **CSF string tables** (`[Strings]` in mod.ini plus Ares's CSF loader; its
   notes cite `Misc/CSFLoader.cpp` and `Expand_MIX_Reorg`). MO's 8,275 labels
   live in `stringtable0*.csf` inside `EXPANDMO97.MIX`.
3. **`[Sources]`** (`mod_import.hpp` 26-29): pins a file to a named archive; the
   escape hatch when two MIX files carry the same entry.
4. **`gather_map_pack`** (`mod_import.hpp` 14-19): unpacks map archives (ZIP,
   including Westwood self-extracting packs read as ZIP, never run) and moves
   `.mmx/.yro/.mpr/.yrm/.map` to the top of the pack, because the game lists maps
   only at the top of a folder.
5. **Game-mode merge** (`port/src/mod_game_mode.cpp`): merges the CnCNet
   client's map code, global code and lobby options into `spawnmap.ini`
   (handles `[GameModeIncludes]`, `[ReplaceMap<Objects>]`, forced options). This
   is the M3/M4 game-mode work for mods that ship a client.
6. **Skip-startup and Ares detection** (`skips_startup`, `needs_ares`): small,
   useful for a mod's menu behavior and for honest capability reporting.
7. **libarchive-based streaming import** (M3 Import): replaces the zlib-only
   reader and adds RAR; requires its own license/pin review.

The follow-up rename adapter is independently authored against verified local
signatures. No Ares source or YRpp header was copied. Other mechanisms in this
historical study remain proposals until implemented and tested.

## 7. Integration requirements (for the owners of shared code)

IR-1. Implemented at the adapter level. `mod.ini [Renames]` feeds exact-token,
case-insensitive mappings; the host resolver maps external names and the
verified `CCFileClass::Set_Name` adapter maps engine filenames, including MIX
entry names. Host tests cover the mapping and adapter boundary. Runtime
validation must still show bootstrap opening the intended archive and finding
an internal entry; this is not yet a Mental Omega compatibility claim.

IR-2. Make bootstrap MIX registration follow IR-1 (or explicitly open
`EXPANDMO##.MIX`): `Init_Bootstrap_Mixfiles` must register exactly one archive
per logical name, in a documented order, and never both the base and the mod
copy. Keep `MixFileClass::List` order deterministic and covered by a test.

IR-3. Implemented in `wave/class-d-mod-sources`: apply the mod's ordered
`[Sources]` archive preference at `MixFileClass::Offset` before the normal
archive-list walk. If an archive is not registered, log it and keep the normal
walk as fallback. Per-mod engine fixtures still need to verify actual entry
precedence and menu assets.

IR-4. Partly implemented. `mod.ini [Strings]` now overrides the verified
`StringTable::LoadString` call using a generation-scoped host side table with
stable UTF-16 storage; malformed UTF-8 is rejected and logged. The existing
bounded CSF parser remains host-tested, but automatic loading of additional CSF
files from mod folders and MIX archives, precedence between those tables, and
corrupt-file runtime diagnostics remain open.

IR-5. Map discovery: merged listing of `maps/` and `MAPS*.MIX` across layers,
map pack gathering for archives, and a test with two mods and the base.

IR-6. Game-mode overlay merge (mod.ini `[Game Modes]` and a CnCNet client's
files) writing `spawnmap.ini` through `host_path_write`; Lastowl's
`mod_game_mode.cpp` is a working GPL reference.

IR-7. CI: add the new host tests next to the existing `mod_*` g++ steps in
`.github/workflows/android.yml`:
`g++ -std=c++17 -Wall -Wextra -I port/include -I port/src tests/mod_asset_precedence_test.cpp port/src/port_core.cpp`
and `g++ -std=c++17 -Wall -Wextra -I port/include tests/mod_resources_test.cpp port/src/mod_resources.cpp`.

IR-8. Implemented as a bounded host reader for legacy unencrypted MIX files:
open, CRC lookup by ID/name, and reject truncated tables, payloads and
out-of-range entries. Host regressions cover known filename CRC, ordering,
lookup and malformed input. The seam does not yet parse encrypted MIX files or
exercise `MixFileClass` precedence across archives, CSF loading, or
loose-vs-MIX collisions; those still need engine adapters and fixtures.

IR-9. On mod switch or restart, flush saves, close archives, clear
`MixFileClass::List`/`ExpandMix`/the directory cache and release the old mod
path; prove with a repeated-switch test that nothing leaks and a stale archive
cannot serve a new mod's asset.

IR-10. Keep RA2 and YR resource sets separate: a YR mod must never be registered
by the RA2 engine even when the file names collide. Add a fixture per game.

## 8. Mental Omega / D-Day status

No authorized copy was run. The only statements in this document about MO are
from the read-only Ares reference notes (renames, CSF in `EXPANDMO97.MIX`), not
from a run. D-Day has not been studied beyond the catalog requirements it would
share (Ares/Phobos, game modes, map packs). Claiming compatibility needs an
authorized fixture at an exact revision, a capability matrix, and a private
played run per PLANTOMODS M4/M6; none of that exists in this branch.

## 9. Reproduce

```
# the resolver test (WSL Ubuntu-24.04)
g++ -std=c++17 -Wall -Wextra -I port/include -I port/src \
    tests/mod_asset_precedence_test.cpp port/src/port_core.cpp \
    -o /tmp/mod_asset_precedence_test && /tmp/mod_asset_precedence_test
```

Existing related host tests: `tests/mod_catalog_test.cpp`,
`tests/mod_archive_test.cpp`, `tests/mod_extract_test.cpp`,
`tests/mod_import_fs_test.cpp` (the CI commands are in
`.github/workflows/android.yml`).

## 10. The mod resource core (this branch)

New pure code, `port/include/ra2port/mod_resources.hpp` and
`port/src/mod_resources.cpp`, host-tested by `tests/mod_resources_test.cpp`.
It is the host-testable half of IR-1, IR-3 and IR-4; the engine call sites are
still the integration request in section 11.

- **`RenameTable` ([Renames]).** Case-insensitive `from=to`. Only plain file
  names: no separator, drive, NUL, control character, `.`/`..`, at most 260
  bytes. The first entry for a `from` name wins, so the mod root's mod.ini is
  read before the game root's. Bounded to 256 entries. `apply` follows chains
  up to 8 hops; a cycle or an over-long chain is not applied at all (the name
  comes back unchanged). `add_renames_ini` reads the `[Renames]` section.
- **`SourceTable` ([Sources]).** `file=archive[,archive...]`. Preference order
  kept, duplicates (any case) dropped, at most 64 archives per file and 4096
  entries. `archives` returns the order; `order` drops archives an availability
  predicate rejects and reports `"<archive> (missing)"` for the caller to log.
- **`StringTable` ([Strings], CSF).** Case-insensitive labels, an override
  replaces the text in place, bounded to 65536 entries, 1 MiB a text and 16 MiB
  in all. `apply` is all-or-nothing. `add_strings_ini` reads `[Strings]`.
  `parse_csf` is a bounded CSF v3 reader (` LBL`, ` RTS`/`WRTS`, the `~unit`
  XOR, UTF-16 to UTF-8, the first value of a label, extra ASCII values skipped)
  that refuses a truncated, malformed or over-long file with a reason.
  Precedence it enables: base CSF, then the mod's CSF (`apply`), then
  `[Strings]` last.

Run (WSL Ubuntu-24.04, g++ 13.3; also clean under ASan/UBSan):

```
g++ -std=c++17 -Wall -Wextra -I port/include \
    tests/mod_resources_test.cpp port/src/mod_resources.cpp \
    -o /tmp/mod_resources_test && /tmp/mod_resources_test
mod resources: all checks passed
```

Not covered by it: there is no engine call site yet, no MIX entry reader, and
the CSF reader is the port's own, not the engine's `StringTable` (the adapter
is part of section 11).

## 11. Integration request: exact fixups for IR-1, IR-2 and IR-4

Anchors are in this worktree at `f0d5bc3`; RA2 and YR have separate copies of
several of these files.

### IR-1: [Renames] on the names the engine asks for

- **Load the table** where the mod is chosen, next to `set_mod_dir`
  (`platform/sdl/main.cpp:622` for the app, `:791` for `--mod`/debug): parse the
  mod root's `mod.ini` first, then the game root's, and hand it to the port
  (e.g. `ra2port::set_mod_renames(RenameTable)`), never from a game path.
- **Apply it in `RawFileClass::Set_Name`** (YR `vendor/ra2-decomp/src/rawfile.cpp:47`,
  RA2 `vendor/ra2-rebuild/src/rawfile.cpp:170`): split the path at its last
  separator, rename only the base name, keep the directory part. This is the
  one funnel every `RawFileClass`, `CDFileClass` and `CCFileClass` name passes
  through.
- **Why there, not only in `CCFileClass`:** `Init_Bootstrap_Mixfiles` tests
  availability with a bare `RawFileClass` before constructing the `MFCD`
  (YR `vendor/ra2-decomp/src/init.cpp:2100`, RA2 `vendor/ra2-rebuild/src/init.cpp:2569`),
  and `CCFileClass::Open` looks the entry up with `MFCD::Offset(File_Name())`
  (YR `vendor/ra2-decomp/src/ccfile.cpp:176`, RA2 `vendor/ra2-rebuild/src/ccfile.cpp:455`).
  A `CCFileClass`-only hook misses the bootstrap check: a mod that ships only
  `EXPANDMO01.MIX` while the base has no `EXPANDMD01.MIX` would never open it.
- **Writes:** `Set_Name` also serves write-opened files. Either accept and
  document that writes follow the rename, or apply the rename only when the
  object is opened for reading (`rights & WRITE == 0`) and keep the read-side
  MIX lookup in `CCFileClass::Open` on the renamed name. The owner should
  choose; the second option is safer for saved games and INI writes.

### IR-2: bootstrap MIX registration order

- **Keep the descending loop**: YR `vendor/ra2-decomp/src/init.cpp:2098`
  (`for (index = 99; index >= 0; index--)`, `EXPANDMD%02d.MIX` at 2099,
  `ExpandMix.Add` at 2103), RA2 `vendor/ra2-rebuild/src/init.cpp:2566`
  (`EXPAND%02d.MIX` at 2568). Construction order is lookup order:
  `MixFileClass`'s constructor appends to `List` (`vendor/ra2-decomp/src/mixfile.cpp:112`)
  and `MixFileClass::Offset` searches from `List.First()` (`:307-327`). Higher
  index = higher priority. Do not sort ascending and do not register both
  spellings of one archive.
- After IR-1 the same loop opens `EXPANDMO##.MIX`. Emit one private log line
  per archive with the requested and the resolved name (`mix: EXPANDMD01.MIX
  -> EXPANDMO01.MIX`) so a failure names the archive.
- **[Sources] belongs in `MixFileClass::Offset`** (`mixfile.cpp:289`): for the
  requested base name, try the archives `SourceTable::order` returns (when they
  are registered) before the normal `List` walk, deduplicated, and log the
  skipped missing names. This is the deterministic override that does not
  depend on index numbers.
- The tables, `List` and `ExpandMix` are per-run: clear them when the mod
  changes (IR-9 of section 7).

### IR-4: CSF override

- **Base load:** YR `StringTable::LoadFile`
  (`vendor/ra2-decomp/src/uicmnds2.cpp:121`, called from `startup.cpp:761` with
  `ra2md.str`; it appends `.csf` at `:133-137`) and RA2
  (`vendor/ra2-rebuild/src/strtable.cpp:254`, `startup.cpp:938` with `ra2.str`).
- **Mod load, after IR-2** (MO's `stringtable0*.csf` live in
  `EXPANDMO97.MIX`, so the archive must be registered first): open the mod's
  CSF files through `CCFileClass` from the merged layers, `modres::parse_csf`
  them, merge base then mod, and apply `mod.ini [Strings]` last.
- **Resolve at `StringTable::LoadString`** (YR
  `vendor/ra2-decomp/src/uicmnds2.cpp:327`, RA2
  `vendor/ra2-rebuild/src/strtable.cpp:749`): consult the override table
  (UTF-8 to wide) and fall back to the engine's own table. This covers every
  caller, keeps the original table intact, and makes teardown a `clear()`.
- **Failure policy:** a corrupt CSF is logged and skipped, never fatal; the
  core's bounds (64 MiB file, 65536 labels, 262144 values, 1 MiB a text,
  16 MiB total) are the refusal reasons.

### Summary

| IR | Call site | Why |
| --- | --- | --- |
| IR-1 | `RawFileClass::Set_Name` (YR rawfile.cpp:47, RA2 rawfile.cpp:170) | covers bootstrap availability, MIX lookup and raw open |
| IR-1 | table load beside `set_mod_dir` (main.cpp:622/791) | one owner, no game path |
| IR-2 | `Init_Bootstrap_Mixfiles` loop order (YR init.cpp:2098, RA2 init.cpp:2566) | `MixFileClass::List` order is construction order |
| IR-3 | `MixFileClass::Offset` (mixfile.cpp:289) | archive choice for one entry |
| IR-4 | `StringTable::LoadFile` (YR uicmnds2.cpp:121, RA2 strtable.cpp:254) and `LoadString` (YR :327, RA2 :749) | load after the MIX, resolve without mutating the table |
