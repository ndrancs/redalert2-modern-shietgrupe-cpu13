# Ares revision upgrade audit

Audit of the Ares extension pin `47510c339c3d24c777838f235f917b23cb718d34` ->
`2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295` (`ra2yr-ares`, separate BSD-4-Clause tree).
Worktree: `ares-upgrade` (branch `agent/ares-upgrade`, from `48acdc1`). No shared file and
no pin in the main tree was changed by this audit. `docs/ares-upgrade-delta.json` is the
machine-readable companion of this report; `docs/ares-row-audit.json` classifies all 1,368
rows (section 10).

Update: the lead has since applied the candidate pin (independently verified: 1,368 rows and
the LF SHA-256 `18d49ca0...`) in the dependency files; this worktree still holds the old pin in
`yr/ext_overlap.json`, and the classification run used a temp copy pinned to the candidate.

**Result: no blocking seam conflict.** All 12 pinned seam indices hold byte-identical rows at
the same index in the candidate, and no new or changed row edits a seam's source line. The
candidate pin must be updated in `yr/ext_overlap.json` (revision and LF-normalized SHA-256)
before an Ares build will generate; the exact values and patch are in section 6.

This audit establishes source-level overlap and pin safety only. It does **not** claim any Ares
feature works: an upstream row compiling in the Ares tree says nothing about our port.

## 1. Candidate fetch and upstream HEAD

Commands (PowerShell, temp clone outside both trees):

```powershell
git init C:\Users\justi\AppData\Local\Temp\opencode\ares-candidate
git -C C:\Users\justi\AppData\Local\Temp\opencode\ares-candidate remote add origin https://github.com/lastowl/ra2yr-ares
git -C C:\Users\justi\AppData\Local\Temp\opencode\ares-candidate fetch --depth 1 origin 2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295
git -C C:\Users\justi\AppData\Local\Temp\opencode\ares-candidate checkout FETCH_HEAD
git -C C:\Users\justi\AppData\Local\Temp\opencode\ares-candidate rev-parse HEAD
# -> 2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295 ("Built-in Ares strings: GUI:PlayMission and the rest of Ares's ares.csf")
git -C ... ls-remote origin HEAD refs/heads/*
# -> 2bbe99de...  HEAD
# -> 2bbe99de...  refs/heads/main
```

The old revision was fetched into the same clone (`fetch --depth 1 origin 47510c33...`) so the
two could be diffed. **Upstream default branch HEAD is the candidate itself** (`main` =
`2bbe99d`), so no newer revision exists at audit time; nothing newer was used.

## 2. `fixups.json` delta

Row counts, exactly as expected:

| | rows |
|---|---:|
| old pin `47510c3` | 1,190 |
| candidate `2bbe99d` | 1,368 |
| inserted rows | 178 |
| removed rows | 0 |
| in-place changed rows | 9 |

`1,190 + 178 = 1,368`: every difference is an insertion or an in-place edit, never a deletion,
so indices up to the seams cannot shrink. The 9 changed rows keep their old indices.

Added rows by file (rows touched by the 9 changed rows in parentheses):

| file | + | file | + |
|---|---:|---|---:|
| src/techno.cpp | 22 (4 changed) | src/super.cpp | 7 |
| src/building.cpp | 18 | src/init.cpp | 7 |
| src/unit.cpp | 17 | src/hover.cpp | 7 |
| src/house.cpp | 12 | src/infantry.cpp | 6 (1 changed) |
| src/sidebar.cpp | 9 (4 changed) | src/aircraft.cpp | 6 |
| src/combat.cpp | 5 | src/slavemanager.cpp | 6 |
| src/objtype.cpp | 6 | src/ownrdraw.cpp | 6 |
| src/parasite.cpp | 5 | src/temporal.cpp | 4 |
| src/tunnel.cpp | 4 | src/queue.cpp | 4 |
| src/techtype.cpp | 3 | src/blight.cpp | 3 |
| src/multiplayer.cpp | 3 | src/object.cpp | 2 |
| src/cell.cpp | 2 | src/jumpjet.cpp | 2 |
| src/houstype.cpp | 1 | src/rules.cpp | 1 |
| src/wave.cpp | 1 | src/ccini.cpp | 1 |
| src/droppod.cpp | 1 | src/teleport.cpp | 1 |
| src/tactical.cpp | 1 | src/ebolt.cpp | 1 |
| src/display.cpp | 1 | src/overtype.cpp | 1 |
| src/event.cpp | 1 | src/mouse.cpp | 1 |

The 9 changed rows:

| index (old -> new) | file | change |
|---|---|---|
| 89 -> 89 | src/sidebar.cpp | cameo block gains `ConvertClass * cameo_convert = NULL;` |
| 90 -> 90 | src/sidebar.cpp | reads `ares::techno_cameo_palette(obj)` |
| 91 -> 91 | src/sidebar.cpp | reads `ares::super_cameo_palette(...)` |
| 92 -> 92 | src/sidebar.cpp | SHP drawn through `cameo_convert` when set |
| 285 -> 285 | src/techno.cpp | `ares::wave_created(Wave, weapon)` -> `(Wave, weapon, this)` |
| 286 -> 286 | src/techno.cpp | same wave signature |
| 423 -> 423 | src/infantry.cpp | `why` text only (rubble part now ares_urban.cpp) |
| 545 -> 545 | src/techno.cpp | same wave signature |
| 841 -> 841 | src/techno.cpp | destructor removal chain gains `urban_building_removed`, `gunner_techno_removed`, `bugfix2_techno_removed` |

## 3. Shared seam verification

Every row listed in `yr/ext_overlap.json` was compared at the **same index** in the candidate
(`file`, `old`, `new`, `regex`, `append`, `why` all equal). All 12 indices pass:

| index | file | owner | enclosing function (this decomp) | unchanged |
|---:|---|---|---|---|
| 32 | src/combat.cpp | YR_Ext_Warhead_Multiplier | `int Modify_Damage` | yes |
| 33 | src/techno.cpp | YR_Ext_Warhead_Multiplier | `TechnoClass::What_Weapon_Should_I_Use` (Ares: SelectWeapon) | yes |
| 34 | src/techno.cpp | YR_Ext_Warhead_PassiveAcquire | `TechnoClass::CanAutoTargetObject` | yes |
| 35 | src/techno.cpp | YR_Ext_Warhead_ForceFire | `TechnoClass::Can_Fire` | yes |
| 36 | src/techno.cpp | YR_Ext_Warhead_Retaliate | `TechnoClass::Is_Allowed_To_Retaliate` | yes |
| 37, 38 | src/techno.cpp | YR_Ext_Warhead_Multiplier | `TechnoClass::Target_Threat` | yes |
| 160 | src/techno.cpp | YR_Ext_Techno_AI_Tick | `TechnoClass::AI` start (attach update) | yes |
| 210 | src/techno.cpp | YR_Ext_Techno_AI_Tick | `TechnoClass::AI` start (amphibious convert) | yes |
| 472 | src/techno.cpp | YR_Ext_Techno_AI_Tick | `TechnoClass::AI` (chains passenger turret) | yes |
| 513 | src/techno.cpp | YR_Ext_Techno_AI_Tick | `TechnoClass::AI` (chains techno art) | yes |
| 924 | src/xsurface.cpp | port's unconditional DSurface::Lock guard | `XSurface::Draw_Ellipse` | yes |

Rows 472 and 513 are chain rows whose `old` is the line the previous row inserted; because
160/210/472/513 are all unchanged and in the same order, the chain still produces
`convert -> passenger turret -> techno art -> attach`, with the Phobos tick between the
conversion group and the attach update, exactly as `yr/glue/yr_ext_seam.cpp` expects.

## 4. Additional overlap audit

Method: for each added/changed row, compare its `old` block against every seam row's `old`
line by line (same file required), then locate the row's enclosing function in
`vendor/ra2-decomp/src` and compare it with the seam's enclosing function.

- **Exact source-line overlaps: none.** No added or changed row edits a line any seam owns.
- **Chained onto our inserted lines: none.** No added/changed row has `old` containing
  `ares::attach_update`, `ares::convert_amphibious`, `ares::passenger_turret`,
  `ares::technoart_update`, `ARES_MODIFIER`, `ares::verses` or `ares::armor_`.
- **Same function region, no line overlap:**
  - new[1206] `TechnoClass::AI` - self-heal step (`SelfHealing.Amount`), shares AI with 160/210.
  - new[1279] `TechnoClass::AI` - damage spark particle systems, shares AI with 160/210.
  - new[1284] `TechnoClass::AI` - the game's spark list only when Ares is off, shares AI with 160/210.
  - new[1208] `TechnoClass::AI` by its `why` (Update_Veterancy; the row chains onto an earlier
    Ares line, so its base-source function cannot be located directly).
  - new[1212] `TechnoClass::CanAutoTargetObject` by its `why` (CivilianEnemy/AutoRepel), the
    same function as seam[34]; again a chained row.
  These are later in `AI` or elsewhere in `CanAutoTargetObject`; they cannot displace or
  rewrite the seam lines.
- **DSurface lock guard:** the candidate's row[924] is identical to the pin's. No xsurface.cpp
  row was added. Two added rows mention DSurface elsewhere (`ownrdraw.cpp` clips
  `ODFillRectTrans` with `ares::clip_fill`, `techno.cpp` extra info text) - different
  functions, no interaction with `Draw_Ellipse`.
- **Semantics our seams depend on:** `ares_armor.cpp` (`verses`, `armor_*`), `ares_attach.cpp`
  (`attach_update`) and `ares_capture.cpp` (`passenger_turret`) are unchanged between the
  revisions. `ares_convert.cpp` only gains `convert_to_named`; `convert_amphibious` is
  unchanged. `ares_technoart.cpp` only appends an `operator_update` call to
  `technoart_update`. `ARES_MODIFIER` and `struct Verses` are unchanged.

## 5. `ares_hooks.h` and implementation behaviour changes

`src/ares_hooks.h` changes by +191/-1 lines. The **only deleted declaration** is:

```cpp
-void wave_created(WaveClass *wave, WeaponTypeClass const *weapon);
+void wave_created(WaveClass *wave, WeaponTypeClass const *weapon, TechnoClass const *firer = nullptr);
```

The default argument makes existing calls source-compatible, and `yr/glue/yr_ext_seam.cpp`
does not call `wave_created` (it calls `verses`, `convert_amphibious`, `passenger_turret`,
`technoart_update`, `attach_update`). Their declarations are unchanged.

Additive header changes relevant to the port (not conflicts): cameo palette accessors
(`techno_cameo_palette`, `super_cameo_palette`, `cameo_read_super`), spy helpers,
`super_set_on_hold`, `spotlight_flags`, `start_unit_cost`, `start_types_count`/`start_type`,
`temporal_abduct`, `wave_ambient_damage`, `convert_to_named`, plus the cameo-list block.
Implementation changes around our seams:

| file | seam | change | conflict |
|---|---|---|---|
| src/ares_armor.cpp | verses / armor_* | file unchanged | no |
| src/ares_attach.cpp | attach_update | file unchanged | no |
| src/ares_capture.cpp | passenger_turret | file unchanged | no |
| src/ares_convert.cpp | convert_amphibious | function unchanged; adds `convert_to_named` | no |
| src/ares_technoart.cpp | technoart_update | appends `operator_update` after the existing powered/jammer work | no |

One behavioural note outside the seams: `wave_created` now receives the firing techno, so
wave colour / reverse-against behaviour can use it. Our glue never calls it; the Ares rows that
do were updated in place (indices 285, 286, 545).

## 6. Pin hashes and proposed `yr/ext_overlap.json` update

LF-normalized SHA-256 (the same normalization as `yr_units.fixups_digest`):

| | SHA-256 |
|---|---|
| old pin | `4d6608a7101d3beec886a63e5632aa997bd9d077e2a4db214edb4363884618d1` |
| candidate | `18d49ca0e51622fbf2e5890f345419bc78d08e0e4906ba3dc15a572f7dfaabfb` |

The pin differs, so the current `yr/ext_overlap.json` correctly refuses the candidate. Proposed
values (rows list unchanged - all 8 entries / 12 indices were verified identical):

```diff
--- a/yr/ext_overlap.json
+++ b/yr/ext_overlap.json
@@ -1,8 +1,8 @@
 {
  "about": "...",
  "extension": "ra2yr-ares",
- "revision": "47510c339c3d24c777838f235f917b23cb718d34",
- "fixups_sha256": "4d6608a7101d3beec886a63e5632aa997bd9d077e2a4db214edb4363884618d1",
+ "revision": "2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295",
+ "fixups_sha256": "18d49ca0e51622fbf2e5890f345419bc78d08e0e4906ba3dc15a572f7dfaabfb",
  "rows": [
   {
    "indices": [160, 210, 472, 513],
```

The lead owns dependency pins; this is a proposal only. Every other file that mentions the old
revision (section 7) needs a matching update, and `ares/fixups-summary.json` /
`PHOBOS-HOOK-STATUS.md` need regeneration, not just a string replacement.

## 7. Repository references to the old revision

`grep` for `47510c339c3d24c777838f235f917b23cb718d34` in the worktree returns 7 matches in 6
files:

| file | line | what |
|---|---:|---|
| `yr/ext_overlap.json` | 4 | `revision` (the live pin) |
| `.github/workflows/android.yml` | 386 | `ARES_REVISION` env |
| `ares/fixups-summary.json` | 3 | `revision` (also `fixups_sha256`, `total`, per-file counts) |
| `phobos/feature-status.json` | 4 | `ares_revision` |
| `PHOBOS-HOOK-STATUS.md` | 147 | revision and fixups SHA-256 |
| `PLANTOMODS.md` | 22 | history table row (historical; add a new row rather than rewrite) |
| `PLANTOMODS.md` | 166 | link to the pinned extension configuration (update if it must point at the pin) |

## 8. Methodology and documented-key inventory

Lastowl's method (`docs/porting-notes.md`, `tools/map_hooks.py`): Ares is a Syringe DLL that
patches `gamemd.exe` through `DEFINE_HOOK(address, name, size)`. The port has no executable at
run time, so `map_hooks.py` maps each hook address to the decompiled function containing it
(functions carry their original `GAMEMD 0x...` address), and each hook is re-done as a plain C++
call at the matching point, behind `if (ares::enabled)`, so a game without Ares is unchanged.
Areas are ported in the order a large mod needs them, tested with Ares off and on. Duplicate
source locations between extension systems are owned once by a shared seam
(`yr/ext_overlap.json`), and the external row is dropped only when the external file matches
the pin by revision and hash.

Documented-key inventory in the candidate: `tests/keymod/doc_keys.csv` has **319 documented
Ares keys** with section/default/doc page; `tests/keymod/doc_status.csv` records 270 read
(`read=yes`), 23 composed, 15 vanilla, 7 unread and 4 aliases. The largest sections are
SuperWeapon (116), BuildingType (38), Weapon (28), UISettings (25), TechnoType (20), Country
(16), Warhead (14), Unit (14). The `Warhead.Versus.*` family is in this inventory and is
exactly what our `YR_Ext_Warhead_*` seams read through `ares::verses`.

PR 24 (`meastes/redalert2-modern`): reachable. It added the mods screen, mod import, game modes
and a `RA2_YR_EXTENSION` build option. The maintainer **declined the engine-extension/Ares
option** (and `RA2_HAVE_ARES`) for upstream, on licence and maintenance grounds, so the Ares
port remains a separate repository built in by the user. The Ares extension contract is
`extension.cmake` (`docs/extensions.md`: `RA2_EXT_FIXUPS`, `RA2_EXT_APPENDS`, `RA2_EXT_SOURCES`,
`RA2_EXT_INCLUDE_DIRS`, `RA2_EXT_DEFINITIONS`). The candidate's `docs/porting-notes.md` change is
4 lines about built-in Ares strings only.

## 9. `check_fixup_overlap.py` runs

Against the **current** `yr/ext_overlap.json`:

```text
$ python yr\tools\check_fixup_overlap.py C:\Users\justi\AppData\Local\Temp\opencode\ares-candidate\fixups.json
yr_units: no extra fixups file matches ra2yr-ares 47510c339c3d24c777838f235f917b23cb718d34 (yr/ext_overlap.json); review the shared seams before using another extension revision
[exit 1]
```

The failure is exactly the expected pin mismatch (the hash comparison), not an index or file error.

Against the **proposed** pin, in a temp copy of `yr/tools` + `yr/ext_overlap.json` (no shared
file edited):

```text
$ python <temp>\yr\tools\check_fixup_overlap.py C:\Users\justi\AppData\Local\Temp\opencode\ares-candidate\fixups.json
fixup overlap: 12 external row(s) owned by 8 shared seam(s), pin 2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295
[exit 0]
```

## Integration requirements for the lead

1. **`yr/ext_overlap.json`**: set `revision` to `2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295` and
   `fixups_sha256` to `18d49ca0e51622fbf2e5890f345419bc78d08e0e4906ba3dc15a572f7dfaabfb`.
   Keep `rows` unchanged.
2. **`ares/fixups-summary.json`**: regenerate with `tools/phobos_map.py --ares-tree`; it needs
   `revision`, `fixups_sha256`, `total` 1,368 and the new per-file counts (e.g. techno.cpp
   151 -> 173, building.cpp 124 -> 142, unit.cpp 62 -> 79, house.cpp 70 -> 82, aircraft.cpp
   24 -> 30, sidebar.cpp 12 -> 21).
3. **`phobos/feature-status.json`**: `ares_revision` -> the candidate.
4. **`PHOBOS-HOOK-STATUS.md`**: regenerate (revision and SHA-256 line).
5. **`.github/workflows/android.yml`**: `ARES_REVISION` -> the candidate.
6. **`PLANTOMODS.md`**: add a new history row (leave the old row as history); update the pinned
   link only if it is meant to track the live pin.
7. **No change is required in `yr/glue/yr_ext_seam.cpp`** for this upgrade: the seam APIs are
   unchanged, `verses`/armor/attach/passenger-turret are untouched, `convert_amphibious` is
   untouched and `technoart_update` only gained an additive operator update. The seam chain at
   `TechnoClass::AI` start is unaffected.
8. Re-run `python yr/tools/check_fixup_overlap.py <ares>/fixups.json` after the pin update
   (expect the section 9 pass line) and then a full Ares build plus the port's tests; a
   generation/build run is the real proof that all 1,368 rows still match the decomp source.
9. Keep the Ares tree separate: never merge the BSD-4-Clause sources into the GPL-3.0 engine.

## 10. Full-row classification of all 1,368 rows

Machine-readable: `docs/ares-row-audit.json` (one entry per index with `file`, `class`,
`note` and, for the seams, `seam_owner`).

Method:

- Every row was applied, in file order, to the `vendor/ra2-decomp` tree through the real
  `yr_units.load_fixups` / `apply_fixups` path (our `yr/fixups.json` first; the 12 seam rows
  superseded under the candidate pin), and each row's hit count was recorded.
- Every `ares::` symbol named by a row was checked against the pinned tree's declarations
  (`ares_hooks.h`, `ares_cameolist.h`) and definitions (`src/*.cpp`; `extension.cmake` globs
  every one of the 92 sources into the build).
- The 12 seam rows were checked one by one against `yr/glue/yr_ext_seam.cpp`.
- All 1,368 rows were searched for source-line overlap with the seams and for same-anchor
  chaining with our non-seam rows.

Counts:

| class | rows |
|---|---:|
| inherited | 1,356 |
| seam-owned | 12 |
| missing-integration | 0 |
| behavioural-failure | 0 |

Applicability evidence: **1,368 of 1,368 anchors matched** (0 rows matched nothing). 19 regex
rows matched mechanically more than once (e.g. weapon/turret arrays, rules buffers, cameo
lists); they are the only multi-hit rows.

Grouping for review:

- 105 source files. 1,367 distinct `(file, old, new)` anchors and 1,365 distinct `(old, new)`
  patterns - almost every row is unique.
- 14 same-anchor groups where several rows insert different calls at one anchor (deliberate
  chaining, e.g. the `TechnoClass` destructor group rows 163/211/481/909, `SuperClass::Launch`
  104/627, the weapon load/save/remove groups). Each replacement keeps the anchor as a prefix,
  so every row applies and the order is the file's order.
- One identical duplicate pair: `src/parasite.cpp` rows 652 and 1270 both insert
  `#include "ares_hooks.h"` before the same marker. Both apply, producing a duplicate include
  of a guarded header (harmless, noted in the JSON).
- The only `(old, new)` pattern repeated across files is the `House->Can_Build` check in
  `aircraft.cpp`, `infantry.cpp` and `unit.cpp` (3 rows).

The 12 seam rows, checked individually:

| index | owner | what our seam does | verdict |
|---:|---|---|---|
| 32 | YR_Ext_Warhead_Multiplier | `YR_Ext_Warhead_Multiplier` -> `ares::verses(...).value` when Ares is on (`yr_ext_seam.cpp:66`) | preserved |
| 33 | YR_Ext_Warhead_Multiplier | same accessor for both SelectWeapon reads (`:66`) | preserved |
| 34 | YR_Ext_Warhead_PassiveAcquire | `ares::verses(...).passive_acquire` (`:94`) | preserved |
| 35 | YR_Ext_Warhead_ForceFire | `ares::verses(...).force_fire` (`:78`) | preserved |
| 36 | YR_Ext_Warhead_Retaliate | `ares::verses(...).retaliate` (`:86`) | preserved |
| 37, 38 | YR_Ext_Warhead_Multiplier | `ares::verses(...).value` for both threat reads (`:66`) | preserved |
| 160 | YR_Ext_Techno_AI_Tick | `ares::attach_update` after the Phobos tick (`:115`) | preserved |
| 210 | YR_Ext_Techno_AI_Tick | `ares::convert_amphibious` first (`:109`) | preserved |
| 472 | YR_Ext_Techno_AI_Tick | `ares::passenger_turret` second (`:110`) | preserved |
| 513 | YR_Ext_Techno_AI_Tick | `ares::technoart_update` third (`:111`) | preserved |
| 924 | the port's unconditional DSurface::Lock guard | our own `yr/fixups.json` row returns false on a NULL lock in every configuration | preserved (stronger) |

Relative order of the Ares calls in `YR_Ext_Techno_AI_Tick` is convert -> passenger turret ->
techno art -> (Phobos tick) -> attach, the same Ares order; with Ares on the warhead seams call
the same `ares::verses` the dropped rows used.

Behavioural-failure search: **no row has evidence for that class.** No non-seam row shares a
distinctive source line with a seam, no row's `old` matches a line a seam inserted, and the
four same-file overlaps with our non-seam rows are complementary, not conflicting:

- `startup.cpp` rows 21 and our 53 both insert declarations before the same FUNCTION marker
  (order-independent);
- `techno.cpp` rows 165 and our 341 touch the same `IronCurtain` function at opposite ends
  (Ares modifies the duration at the start, ours adds the missing return at the end);
- `techno.cpp` rows 512 and our 32 both insert at the `TechnoClass::Init` start; ours applies
  first and Ares's `technoart_init` lands before it, with no evidence that the two
  initialisations depend on each other's order;
- rows 621/789 share only the generic `return FIRE_ILLEGAL;` line, at different checks.

Residual uncertainty (a caveat, not a class): the audit is static. It proves anchors apply and
the Ares API a row uses exists in the pinned tree; it does not run the game, so the runtime
behaviour of Ares's own implementations and of the 19 multi-hit regex rows remains upstream's
to demonstrate. Nothing was relabelled "unimplemented" merely because our adapter does not own
its hook.

Integration requirements after this classification:

1. The pin is already applied by the lead; no seam or glue change is required by this audit.
2. Regenerate the derived pin consumers (`ares/fixups-summary.json`,
   `PHOBOS-HOOK-STATUS.md`) from the pinned tree if that is not already done.
3. Build with `RA2_HAVE_ARES` and run the mod tests; the static classification cannot replace
   that. Keep the Ares tree separate (BSD-4-Clause) from the GPL engine.
