# RadSite integration (batch B6, first cut)

Status: the multi-type radiation field model is wired into the engine's own
radiation update and foot damage path on `agent/radsite-engine`. This document
says exactly what is wired, what is not, the risks, and the test evidence.
**Gameplay is not validated**: only a device run can prove it.

Pin: Phobos `6878a4949cc54e19cf998b7b7656091779485d0f`
(`src/Ext/RadSite/*`, `src/New/Type/RadTypeClass.*`), read-only in
`.reference/Phobos`. Engine: `vendor/ra2-decomp/src/ramfile.cpp` (RadSiteClass),
`src/bullet.cpp`, `src/foot.cpp`, `src/cell.cpp`.

## 1. What is wired

| Piece | Where |
| --- | --- |
| RadType registry (`[RadiationTypes]`, also `[RadTypes]`; per-type fields in the type's own section) | `yr/glue/yr_ext_registry.hpp` (`load_rad_types`), `yr/glue/yr_radsite.hpp` (`RadType`, `RadDefaults`) |
| Engine `[Radiation]` defaults for absent fields, `UseGlobalRadApplicationDelay` | `YR_Ext_Load_Rules` (`yr/glue/yr_ext_engine.cpp`) calls `yr_ext_rad_defaults` before the rules load; the switch is read in `load_rad_types` |
| Weapon `RadType=` cache | `yr_ext_cache_weapon_type` for every `Weapons[]` entry; the host table is keyed by `WeaponTypeClass *` |
| Per-site RadType | `BulletClass::Detonate` -> `YR_Ext_Radiation_Detonate` remembers the weapon, `ApplyRadiationToCell` -> `YR_Ext_RadSite_InitType` sets it before `Activate`'s first `Radiate` |
| Per-cell, per-site levels | `RadSiteClass::Radiate/Deactivate` -> `YR_Ext_RadSite_Update`, `DecreaseRadiation` -> `YR_Ext_RadSite_Decrease`; the pure model is `yr_ext::rad_update_levels` |
| Per-type `RadLevelDelay`/`RadLightDelay` | `Activate`, `AI` and `Deactivate` |
| Per-type `RadColor`, `RadLightFactor`, `RadTintFactor` | `Activate` |
| Per-type damage (`RadLevelMax` cap, `RadLevelFactor`, `RadSiteWarhead`, `RadApplicationDelay`) | `FootClass::AI` -> `YR_Ext_Foot_Radiation`; the grouping/order/cap is `yr_ext::rad_distribute` |
| Site destruction cleanup | `RadSiteClass::~RadSiteClass` -> `YR_Ext_RadSite_Destroy` |

The engine-side wrappers live in `yr/glue/yr_ext_engine.cpp`
(`YR_Ext_Rad*`); the host side in `port/src/yr_ext_host.cpp`; the C bridge
declarations in `port/include/ra2port/yr_ext_host.h`.

### Engine anchors (`vendor/ra2-decomp/src` at this pin)

| Anchor | Seam |
| --- | --- |
| `bullet.cpp` `BulletClass::Detonate`, the `ApplyRadiationToCell` line | `YR_Ext_Radiation_Detonate(this, cell, spread, level)` keeps the engine call and remembers the weapon |
| `bullet.cpp` `BulletClass::ApplyRadiationToCell`, after `SetSpread` | `YR_Ext_RadSite_InitType(site)` |
| `ramfile.cpp` `~RadSiteClass`, before `RadSites.Delete` | `YR_Ext_RadSite_Destroy(this)` |
| `ramfile.cpp` `Activate`, the two delay reads | `YR_Ext_RadSite_Delays(this, &leveldelay, &lightdelay)` |
| `ramfile.cpp` `Activate`, after the snow override | `YR_Ext_RadSite_Activate_Color(...)`; the light/tint factor uses follow |
| `ramfile.cpp` `AI`, both timer resets | `YR_Ext_RadSite_LevelDelay/LightDelay(this, Rule->...)` |
| `ramfile.cpp` `Deactivate`, the step count | the level delay divisor |
| `ramfile.cpp` `Radiate/Deactivate`, before `RadLevel_Increase/Decrease` | `YR_Ext_RadSite_Update(this, &target, phase, (int)level)` |
| `ramfile.cpp` `DecreaseRadiation`, before `level /= LevelSteps` | `YR_Ext_RadSite_Decrease(this, &Map[cell], amount, LevelSteps, RadTimeLeft, Rule->RadLevelDelay)`: the host assigns `amount / LevelSteps * (RadTimeLeft / LevelDelay)`, Phobos's formula |
| `foot.cpp` `FootClass::AI`, the radiation block | `YR_Ext_Foot_Radiation(this, Frame)`; the engine block stays as its fallback |

No member is added to `RadSiteClass`, `CellClass`, `BulletClass`,
`WeaponTypeClass` or any other engine class; their sizes, field order and save
format are unchanged. The type data and the per-site/per-cell state are host
tables keyed by the engine pointers, like the warhead Versus table and the
trajectory state.

### INI

```ini
[RadiationTypes]
0=Radiation
1=Hot

[Hot]
RadLevelMax=200
RadLevelFactor=0.5
RadLevelDelay=30
RadLightDelay=30
RadApplicationDelay=16
RadColor=0,255,0
RadSiteWarhead=MyRadWarhead

[RADW]
RadType=Hot
```

A field a type does not set keeps the engine's `[Radiation]` value (the
defaults passed in before the load). `[Radiation] UseGlobalRadApplicationDelay`
(default yes, as Phobos) selects the one global delay instead of each type's.

### Vanilla path when the extension is off or no RadType applies

Every seam calls the host, and the host returns without changing anything
unless it holds a type for that site:

- `yr_ext_cache_weapon_type` does nothing when the rules source is gone (the
  layer is off: `yr_ext_load_rules` returns before making one), and a weapon
  without `RadType=` gets no entry. Unlike Phobos, whose `RadType` defaults to
  `Radiation` for every weapon, this first cut only extends weapons that name a
  type, so an unmodified rules file keeps the original radiation exactly.
- `yr_ext_radsite_set_type` does nothing for a weapon with no cached type; the
  site then has type -1 and every delay/colour/update/damage call falls back to
  the engine's values (the update calls return before touching the table).
- `yr_ext_radsite_forget` only erases entries that exist.
- `YR_Ext_Foot_Radiation` returns 0 (the engine's own block, Frame gate
  included) when the cell has no typed entries.

### Persistence

The radiation state is saved with the extension block (wired, awaiting CI):
after the techno section, a second self-describing section
(`yr/glue/yr_radsite_save.hpp`, profile 2/1) holds each typed site's RadType
name and its per-cell levels, keyed by the site's stable `AbstractClass` id
and the cell's coordinates - never a pointer. On load the section is applied
after `Scen->Load` (every restored site is found by id through `RadSites`)
and before `Post_Load_Game`. A block written before the section existed (it
starts with the techno section's magic) is still read as the techno part
only. A saved site that no longer exists, or a type name the rules dropped,
is skipped. The site's house/invoker are not persisted.

## 2. What is NOT wired

From Phobos's RadSite extension, deliberately left out of the first cut:

- **Building radiation damage** (`BuildingClass_AI_Radiation`, R7), including
  `RadApplicationDelay.Building` and `RadBuildingDamageMaxCount`.
- **The desolator deployment fixes** (R6): matching site/type before firing, and
  firing while cloaked.
- **Several RadSites on one cell** (wired, awaiting CI): a typed detonation on a
  cell that already has a site now makes a second site of its own instead of
  adding its level to the first (the engine keeps one `RadSiteClass` per base
  cell; the host keeps the list and restores the cell's pointer when one dies).
  `BulletClass::ApplyRadiationToCell` -> `YR_Ext_Radiation_MultiSite`.
- **Per-type `RadDurationMultiple`**: wired (`SetRadLevel`/`Add`, section 1).
- **`RadHasOwner`/`RadHasInvoker`**: wired (awaiting CI) - the site keeps the
  firing house and invoker when its type asks, and the damage applies them
  through `Take_Damage`'s killer/source parameters. The `RadSiteWarhead.Detonate`
  variants remain unwired.
- **The deferred light update** (`LightDirty`): a level change after `Activate`
  does not recolour the light source beyond the engine's own `DecreaseLight`.
- **`RadApplicationDelay.Building`**, `RadSiteWarhead.Detonate*` globals.
- Per-type damage to anything but foot objects.

The engine's aggregate `CellClass::RadLevel` is still updated (the original
double), so other readers (the desolator check, `IsRadiated`) keep their
behaviour; only the foot damage block is replaced when typed entries exist.

## 3. Risks

1. **Truncation.** The host stores the engine's already-truncated `int` step,
   then the model truncates once more when it distributes. Phobos keeps a
   double per entry and truncates once. A level can therefore differ by one.
2. **One type per base cell** (section 2): overlapping detonations of different
   types on the same base cell read as the first type.
3. **Not saved** (section 1): a load drops the type association and the per-cell
   lists.
4. **Division guard.** A type's delay larger than the site's `RadDuration` is
   clamped to it in the bridge; without that, `LevelSteps`/`IntensitySteps`
   would be 0 and the engine would divide by zero. A zero delay keeps the
   engine's value.
5. **Cost.** Each radiated cell does one host map lookup per update phase. The
   tables are empty when the layer is off, but the calls still happen.
6. **Shared files.** `yr/fixups.json`, `port/src/yr_ext_host.cpp`,
   `port/include/ra2port/yr_ext_host.h` and `yr/glue/yr_ext_engine.cpp` are
   shared with the other waves; the rows are appended and the additions are at
   the end of each file's existing sections.

## 4. Test evidence

Host tests (Windows, MSYS2 g++ 14.2.0):

```
g++ -std=c++17 -Wall -Wextra -I port/include -I yr/glue -o %TEMP%\yr_ext_host_test.exe tests/yr_ext_host_test.cpp port/src/yr_ext_host.cpp
%TEMP%\yr_ext_host_test.exe
yr ext host: all checks passed
%TEMP%\yr_ext_host_test.exe off
yr ext host (off): inert as expected
```

```
g++ -std=c++17 -Wall -Wextra -o %TEMP%\yr_radsite_test.exe tests/yr_radsite_test.cpp
%TEMP%\yr_radsite_test.exe
radsite: all checks passed
```

The new checks cover: the per-site cell entries across the three phases
(capping a new entry, add/subtract/assign, removal at 0); the RadType registry
and the engine defaults; a site taking its weapon's type; per-type delays and
colour; per-type damage with two sites (cap ordering, factor, warhead pointer);
the per-type application delay filtering a frame; and inertness when the layer
is off.

Unit generation (every fixup row matched):

```
python -B yr/tools/yr_units.py --out build/gen-check
yr_units: 662 headers, 435 units (3 left out) -> build/gen-check
```

Android unit build, in this worktree (the task's configure line; `RA2_LLVM_MINGW`
is also exported because `ra2_probe.py` reads it from the environment):

```
cmake -S . -B build/local -G Ninja -DCMAKE_TOOLCHAIN_FILE=E:\Android\Sdk\ndk\27.2.12479018\build\cmake\android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DRA2_SDL_SOURCE=E:\RA2DEC\toolchains\SDL3 -DRA2_NATIVE_YR=ON -DRA2_NATIVE_COMBINED=ON -DRA2_NATIVE_ONE_EXECUTABLE=ON -DRA2_LLVM_MINGW=E:\RA2DEC\toolchains\llvm-mingw-20261020-ucrt-ubuntu-22.04-x86_64
ninja -C build/local CMakeFiles/yr_units_objs.dir/gen-yr/units/ramfile.cpp.o CMakeFiles/yr_units_objs.dir/gen-yr/units/bullet.cpp.o CMakeFiles/yr_units_objs.dir/gen-yr/units/foot.cpp.o CMakeFiles/yr_units_objs.dir/yr/glue/yr_ext_engine.cpp.o CMakeFiles/ra2_port.dir/port/src/yr_ext_host.cpp.o CMakeFiles/ra2_one_port_objs.dir/port/src/yr_ext_host.cpp.o
```

exit 0: the generated `ramfile.cpp`, `bullet.cpp` and `foot.cpp` units, the
bridge unit and both host-side objects compile with the NDK clang 18
(arm64-v8a, android-24).

Not done: a device run. The behaviour in a real skirmish (a weapon with
`RadType=`, a custom warhead, overlapping types) is unproven until it is played.

## 5. Integration requirements for the lead

- Merge the fourteen `yr/fixups.json` rows with the rest of the wave's rows;
  they are appended at the end and touch only the RadSite, bullet and foot
  anchors no other row edits.
- Merge the additions to `port/include/ra2port/yr_ext_host.h`,
  `port/src/yr_ext_host.cpp`, `yr/glue/yr_ext_engine.cpp`,
  `yr/glue/yr_ext_registry.hpp`, `yr/glue/yr_ext.hpp` and
  `yr/glue/yr_radsite.hpp`.
- CI registration: `.github/workflows/android.yml` does not list
  `yr_radsite_test` yet; add it with the other host tests.
- Persistence, if a save must keep radiation types: a save chunk keyed by a
  stable `RadSiteClass` id (the extension block's object id) holding the site's
  type and its cell entries, written after the engine's own data and restored
  after the swizzle. Without it a loaded game runs the engine's radiation until
  the next detonation.
- A mod enables it with `[RadiationTypes]`, the type's section and a weapon's
  `RadType=`. `RA2_NATIVE_EXTENSIONS=on` (or `ext_configure(true, ...)`) is still
  required: the type data is only cached when the layer is on.
- Do not claim gameplay validation until a device run.
