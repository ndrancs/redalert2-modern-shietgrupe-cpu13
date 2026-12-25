# Android Mod Compatibility & Engine Progress (Waves 26–35)

Rolling wave log continuing from [PROGRESS.md](PROGRESS.md) (baseline: `integration/upstream-0.1.10` tracking `fork/android-upstream-next`, public GPL-3.0 `RA2_PHOBOS=true, RA2_ARES=false` builds).

---

## Wave 26 (`fa309db`) — VXL/HVA loader hardening & `VoxelLibrary::Get_Layer_Info` NULL fix

- **Trigger:** Rise of the East skirmish loading crash (`RA2 Android diagnostics 2026-12-25 23:36`, Wave 25 `a498138`), `SIGSEGV` (`fault=0x0`) inside `VoxelLibrary::Get_Layer_Info(0, 0)` during `ObjectTypeClass::Fetch_Voxel_Image`.
- **Changes (`yr/fixups.json`):**
  - Zeroed `LayerCount`, `LayerInfoCount`, and `DataSize` in `VoxelLibrary::Clear`.
  - Validated VXL header reads, layer counts (`1..256`), `DataSize` (`<= 64 MB`), `InfoIndex`, and `StartOffset`/`EndOffset`/`DataOffset` bounds before pointer arithmetic.
  - Guarded `VoxelLibrary::Get_Layer` / `Get_Layer_Info`, `MotionLibrary::Scale` / `Clear` / `Get_Layer_Matrix`, `ObjectTypeClass::Fetch_Voxel_Image` / `Fetch_Aux_Voxel_Image`, `BuildingTypeClass::Fetch_Building_Voxel_Image`, and `TechnoTypeClass::Read_INI` (`VoxelCenterX/Y`) against failed/empty VXL/HVA loads.
- **Verification:** CI run `51810280423` (`arm64`, `combined`, `apk`) green; `RA2Native-phobos-fa309db35283.apk` uploaded to `RA2ModernFiles` `nightly`. Confirmed on device (`Xiaomi 2412DPC0AG`) that the `VoxelLibrary::Get_Layer_Info` crash was eliminated.

---

## Wave 27 — Clean-room Ares extended `WeaponCount` (>18), `TurretWeapon`, & Gattling `WeaponStages`

- **Trigger:** Two independent crashes symbolizing to the **exact same instruction** `RulesClass::Objects(CCINIClass&)+0x3c8` (`UnitTypes[index]->Read_INI(ini)` vtable call):
  - **Mental Omega 3.3.6** (`ra2-diagnostics-20261226-000226.7z`, `Xiaomi 23090RA98G`, Wave 25): `pc=libmain.so+0xcd0fcc`, `fault=0x198` (`vtable=0xa0` = `160`, a `FireFLH.X` value!).
  - **Rise of the East** (`Xiaomi 2412DPC0AG`, Wave 26 `fa309db`): `pc=libmain.so+0xcd122c`, `fault=0x1ac` (`vtable=0xb4` = `180`, a `FireFLH.X` value!).
- **Root cause:**
  - `TechnoTypeClass` has fixed-capacity arrays `Weapons[18]`, `EliteWeapons[18]`, and `TurretWeapon[18]` (`MAX_WEAPONS = 18`).
  - Mods using Ares's expanded multi-weapon/gunner/IFV support set `WeaponCount > 18` (e.g., Rise of the East units up to `WeaponCount=84`, `TurretCount=44`; Mental Omega units `WeaponCount > 18`).
  - Both loops in `TechnoTypeClass::Read_INI` (`Weapon%d`/`EliteWeapon%d` and ArtINI `Weapon%dFLH`/`BarrelLength`/`BarrelThickness`/`TurretLocked`) indexed `Weapons[index]` and `EliteWeapons[index]` up to `WeaponCount` without bounds checks, overflowing ~2 KB past the end of `UnitTypeClass` and overwriting the adjacent `UnitTypeClass` object's vtable pointer on the heap.
  - Additionally, `TechnoTypeClass::Set_Turret_Weapon(index, weapon)` wrote `TurretWeapon[-1]` whenever optional `*TurretWeapon` INI keys defaulted to `-1`, and `TechnoTypeClass::Read_INI` indexed `WeaponStage[6]`/`EliteStage[6]` without clamping `WeaponStages`.
- **Changes (100% generic, clean-room GPL-3.0, zero `TechnoTypeClass` layout change):**
  - Added [`yr/glue/yr_mod_weapons_helpers.hpp`](yr/glue/yr_mod_weapons_helpers.hpp) and [`yr/glue/yr_mod_weapons.cpp`](yr/glue/yr_mod_weapons.cpp): pure-C dynamic side-table keyed by `TechnoTypeClass const *` serving overflow weapon slots `18..511` (`Weapons`, `EliteWeapons`, `TurretWeapon`) while keeping inline slots `0..17` unchanged for zero overhead and save-layout preservation.
  - Added `yr/fixups.json` seams in `src/techtype.cpp` and `src/techno.cpp`:
    - Route `Weapon19+` / `EliteWeapon19+` rules and ArtINI FLH/barrel/TurretLocked reads to the overflow table; widen `key`/`elite` stack buffers; clear overflow weapons on `ClearAllWeapons=yes`; free side-table entries in `~TechnoTypeClass()`.
    - Route `GetWeapon`, `GetEliteWeapon`, `Set_Turret_Weapon`, and `Get_Turret_Weapon` through inline fast-paths (`0..17`) + overflow table (`18..511`), rejecting `weapon < 0` (`TurretWeapon[-1]` underflow) and returning a zeroed fallback struct for out-of-range reads.
    - Clamp Gattling `WeaponStages` to `0..6` and widen `Stage%d`/`EliteStage%d` stack buffers.
    - Update `TechnoClass::Set_Current_Weapon` to accept `0 .. max(18, WeaponCount)-1` instead of hardcoding `18`, and reject any negative index in `TechnoClass::Get_Class_Weapon_Data`.
  - Added host unit test [`tests/yr_mod_weapons_helpers_test.cpp`](tests/yr_mod_weapons_helpers_test.cpp) and registered it in `tools/preflight.py`.
- **Verification:**
  - `python tools/preflight.py --python`: `preflight: ok`.
  - `python yr/tools/check_fixups.py`: exit 0, all 8 new rows matched cleanly (`ok 1`).
  - Android CI (`arm64`, `combined`, `apk`): pending push.
  - On-device verification (Rise of the East + Mental Omega): pending CI APK sideload.
