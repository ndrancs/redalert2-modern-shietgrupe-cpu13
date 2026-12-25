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
  - Android CI run `51817771909` (`4a15275`): `arm64`, `combined`, and `apk` all green (including host & ASan/UBSan `yr_mod_weapons_helpers_test`); uploaded `RA2Native-phobos-4a15275c2cad.apk` to `RA2ModernFiles` `nightly`.
  - **On-device verified (`Xiaomi 2412DPC0AG`):** Rise of the East loaded `GRINDER.MAP` (`Maps/Yuri's Revenge/RiseoftheEast/grinder`), 444 client maps, 207 ArmorTypes, 29 ShieldTypes, 9 RadiationTypes, and ran live in-game at **71–84 FPS** with zero crashes.

---

## Wave 28 — Generic Mod Health/Integrity Checker & CnCNet Mod Menu Button Theming

- **Audit & Motivation:**
  - During Wave 26–27 device testing, a partially truncated copy of Rise of the East (`expandmd82.mix` 0 B, `expandmd80/81/91.mix` truncated, `INI/mpmaps.ini` 0 B) gave zero warning in the Android launcher, causing silent missing maps/assets.
  - Audited Rise of the East MIX archives (`expandmd80–98.mix`) and `Resources/RotE Theme/MainMenu.ini`: confirmed the 81 missing sound warnings are dead entries in the mod's own `soundmd.ini`, while all 3,432 real WAV samples load cleanly; also confirmed CnCNet themes ship self-labeled button PNGs (`skirmish.png`/`skirmish_c.png`, `campaignbutton.png`, `loadgame.png`, `playonline.png`, `localnetwork.png`, `extras.png`, `options.png`, `exitbutton.png`, `back.png`) + `ForeColor` accent RGB.
- **Changes (100% generic, zero mod hardcoding, GPL-3.0 safe):**
  - **Launcher Mod Health Audit (`ModsCatalog.java`, `LauncherActivity.java`, `tests/ModsCatalogTest.java`):**
    - Added `ModsCatalog.auditHealth` + `inspectMixFile` to detect: (1) 0-byte non-stub `.mix` archives (ignoring intentional 0-byte stub overrides like `movies01.mix`/`maps01.mix`/`multi.mix`), (2) truncated/corrupt unencrypted MIX headers (`expected > len + 1 MB && len < 95%`), (3) misplaced double-nested mod folders (including folders with `.nomedia` beside an inner subfolder), (4) 0-byte `.ini` files in `INI/`, (5) missing/empty `ClientDefinitions.ini` `MPMapsPath=`, and (6) missing base-game files listed in `ClientDefinitions.ini` `RequiredFiles=` (skipping Windows `.dll`s).
    - Surfaced non-blocking `CHECK FILES (N)` badges, detailed `modStatus` warnings, Play-button `runSummary` warnings, and `issues=` in `Diagnostics` `startupSummary` (no full paths leaked).
    - Extended `tests/ModsCatalogTest.java` with full coverage of all health-check cases.
  - **Generic CnCNet/DTA Main Menu Button Theming (`mod_menu_theme.hpp`, `mod_menu_theme.cpp`, `user32.cpp`, `host.cpp`, `tests/mod_menu_theme_test.cpp`):**
    - Parsed `[btnNewCampaign]`, `[btnLoadGame]`, `[btnSkirmish]`, `[btnCnCNet]`, `[btnLan]`, `[btnExtras]`, `[btnOptions]`, `[btnExit]`, `[btnBack]` from each mod's `MainMenu.ini` (plus `MainMenu/back.png` fallback and `ForeColor` accent RGB).
    - Distinguished self-labeled mod button PNGs (no `Text=` overlay and not generic blank `button.png` frames) from blank-frame themes so mods like Mental Omega keep crisp native labels while mods with custom button art (like Rise of the East) render their own idle/hover PNG buttons on a sleek dark-glass accented sidebar panel (hiding the stock Yuri red sidebar chrome while preserving every native hitbox and keeping `Single Player` / `Play Red Alert 2` cleanly readable).
    - Exposed `ra2port_menu_sidebar_buttons` in `port/src/user32.cpp` and extended `tests/mod_menu_theme_test.cpp`.
- **Verification:**
  - `python tools/preflight.py --python`: `preflight: ok`.
  - `python yr/tools/check_fixups.py`: exit 0.
  - Android CI (`arm64`, `combined`, `apk`, Java `ModsCatalogTest`, C++ `mod_menu_theme_test`): pending push.

