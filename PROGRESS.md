# Progress

## 2026-12-22 FactoryOwners batch

- Added a clean-room Ares FactoryOwners policy adapter: case-sensitive? No; country
  IDs are resolved by the engine's verified HouseType registry; duplicate country
  entries are collapsed, invalid names are logged and masked to vanilla.
- Added host-side initial factory ownership, capture/permanent-plan handling,
  `HasAllPlans` evaluation for factory types and installed upgrades, AI building
  exception, and save/load persistence using stable object/house IDs. Saved class
  layouts remain unchanged. The extension save container now writes version 3 and
  reads versions 1 and 2 as well.
- Native fixups target exact pinned YR constructor, capture and `Can_Build` source
  sites. No Ares implementation source or YRpp headers were reused.
- Host verification: `python3 -B tools/preflight.py --host` (all tests passed).
  Fixup generation, overlap check against `.reference/ra2yr-ares/fixups.json`,
  and tracker checks: `python3 -B tools/preflight.py --python --ares-fixups
  .reference/ra2yr-ares/fixups.json` (passed). No Android build or gameplay test
  has run for this batch yet.
- Evidence-backed new behavior count for this batch: 0 Phobos, 8 Ares-compatible
  host-tested behaviors. These counts are not a release total; the 50+50 target
  remains unmet. Keep gameplay validation at 0 until an actual game test.
- Next: compile the changed native YR units, then add save/load and capture checks
  against an actual mod configuration before counting this as runtime integrated.

Updated 2026-12-12. Details and evidence: `docs/ANDROID-PORT.md`.

## Working on Android (verified on the device)

- Red Alert 2, arm64-v8a, Android 17 (POCO X7 Pro): the engine starts, runs its 270
  deferred initialisers, reaches the main menu and takes touch input.
- Game files read where they are (a picked folder under `/storage/emulated/0`, All-files
  access) or imported transactionally through the SAF picker; `GameData` is never
  destroyed by a failed import.
- User data in `Documents/Ra2Native`: settings, RA2.INI and saves (`Game`), mods, logs,
  and the remembered in-place folder.
- The launcher before the game: Play and the Controls section (scheme, tap-again deploy,
  double-tap type select, two-finger tap, hold/double-tap times, sensitivity, camera
  speed, edge scrolling, haptics, reset) on the same settings file the engine reads.
- Touch gesture engine from RA2AndroidPort-private (plus IronHarborMobile's cursor-first
  touch UX): tap selects/orders, second tap deploys, hold is a band box or right click,
  two fingers pan and pinch, sidebar swipes wheel, dialog-scoped taps.
- Crash diagnostics: full register/fault context in the log, and an exportable ZIP on
  the next launch.

## In progress: the combined RA2 + YR app

- The YR engine now **compiles and links for arm64-v8a**: `libyr-native.so`
  (`[739/740] Linking CXX shared library libyr-native.so`, run 48988391557). The
  combined configuration (YR + combined + one executable) also configures.
- Android compatibility applied to the YR pipeline by class, mostly reused from the
  RA2 build: dialect flags (`-fsigned-char`, `-fms-compatibility-version=19`), the SDK
  intrinsic renames (`yr_sdk.py --target android`), the wide-character shim,
  `_malloca`/`_freea`, case-correct includes, YR glue includes, the ELF host-glue
  branch, the Android closure target, `yr_data.py`'s NDK system exports, the NDK link
  libraries, `--allow-multiple-definition`, the `--defsym` aliases, and the shared
  library target (the app's entry is `SDL_main`).
- The one-executable (`ra2yr-one`) now reaches its final link on Android: both engine
  partial links pass (`ra2-engine-one.o`, `yr-engine-one.o`, with `--defsym` entry
  aliases) and `one_game.cpp` compiles with its ELF branch. The last error is duplicate
  symbols between the two engines (`app::support_dir`, `hostos::settings_dir`, ...): the
  Mach-O build localises everything but each engine entry and its markers with
  `-exported_symbol`, which on ELF is an `objcopy --keep-global-symbol` pass after each
  partial link (the same set: `<engine>_*_begin/end`, `ra2_engine_main_<engine>`).
- Next after that: package `libra2yr-one.so` as the APK's `libmain.so`, add the
  RA2/YR choice to the launcher, and validate both games on the device.

## Open

- YR engine runtime on Android (its trap list will be audited like RA2's).
- Device validation of tap-again deployment and the Mobile scheme in a live skirmish.
- The APK job's occasional failure is a Maven Central HTTP 429 on the shared runner,
  not the code (reruns pass).

## PLAN.md (revision 0) reconciliation - started 2026-12-13

Audit SHA 73e66d6; reconciled at HEAD 8d5e66d (PLAN.md itself is 58c5bd9). No finding is
closed by this entry; it records what the newer commits already changed and what is next.

- A01 (combined step continue-on-error): **open**. The arm64 job still marks the combined
  probe continue-on-error; the APK job does not consume a verified combined result.
- A02 (duplicate definitions between the engines): **in progress**. Since the audit, the
  ELF partial link got its response file, Android target triple, multiple-definition
  allowance and entry alias, and one_game.cpp compiles; the final link still stops on
  cross-engine duplicates. Next: llvm-objcopy --keep-global-symbol localization per engine
  object, validated on a fixture first (G2).
- A03 (undefined-internal section boundaries): **open**. one_game.cpp declares the
  __start_*e_init arrays inside start_linked(); move them to file scope with C linkage.
- A04 (YR unit deferral: 0 sections in 435 objects): **open**. yr.cmake's deferral has no
  --objcopy on Android and yr_host_glue.cpp does not run a YR unit list.
- A05 (address aliases in the combined partial links): **open**. Only the entry alias is
  applied there; the standalone engines use alias_defsym.txt.
- A06 (__cxa_finalize_ranges called on Android): **open**.
- A07 (engine_marker.c Mach-O section names / contiguous span reset): **open**.
- A08 (defer_initializers.py exact-match only): **open**.
- A09 (one JNI bridge, engine routing): **open** - host_android.cpp is compiled into both
  engines in the combined build.
- A10 (HOME/Library path in one_game.cpp): **open**.
- A11 (deterministic teardown/switch): **open**.
- A12 (Gradle does not enable the combined options): **open**.
- A13-A20: **open / to verify** (no newer evidence yet).

Verified evidence this session: YR compiles and links standalone for arm64-v8a (run
48988391557); the combined YR units compile (link errors only at the final combined
link); RA2 remains the working device baseline. Next smallest action: G0's CI contract
(separate required combined lane) and A03's file-scope declarations, then the G2
localization fixture.
## PLAN.md gate evidence - 2026-12-13

- G0/A01: **executed**. The combined build is its own required combined CI job (no
  continue-on-error); its log and unstripped library are always archived. Baseline
  arm64 and apk lanes stay independent. Run 49064312440: combined failed, baseline
  passed - the intended honest signal.
- A03: **executed**. The engine initialiser boundaries are file-scope extern "C".
- A02/G2 localization: **executed, duplicates resolved**. llvm-objcopy -G keeps only
  each engine's entry and markers global (fixture verified first: other globals local,
  undefined imports stay U). Run 49065628134: the final libra2yr-one.so link no longer
  reports cross-engine duplicate symbols (app::support_dir and the rest are gone).
- A06: **now the first final-link error**: ld.lld: error: undefined symbol:
  __cxa_finalize_ranges - the host still calls Apple libSystem's range finalizer on
  Android (finalize_linked). Engine-scoped teardown is required (no global
  __cxa_finalize, no no-op).
- Cross-engine undefined references after localization: FUN_006CFD40(int),
  FUN_0040A7A0(), FUN_0050DAC0(HouseClass*), FUN_0050DA80(HouseClass*) are undefined in
  the final link. The localization must keep intentional cross-object contracts: the
  next step is the ownership audit the plan requires (which partial object or closure
  defined each name, and whether the reference crosses engines), not widening the
  keep list blindly.
- A04: implemented locally (yr_init_array deferral + yr_host_glue runner); not yet
  pushed/tested. A08's shared-object interaction remains open.
## A02 ownership audit (run 49067537492, archived partial objects)

llvm-nm on 
a2-engine-one.o[.local] and yr-engine-one.o[.local]:
- __cxa_finalize_ranges: no definition anywhere (the host's call; A06, Apple-only API).
- _Z12FUN_006CFD40i, _Z12FUN_0040A7A0v, _Z12FUN_0050DAC0P10HouseClass,
  _Z12FUN_0050DA80P10HouseClass: referenced **U** by the YR engine object only.
  For the last two the object also defines the member spellings
  _ZNK10HouseClass12FUN_0050DAC0Ev / _ZNK10HouseClass12FUN_0050DA80Ev (T, then t
  after localization): the same original function under a free-function name, an
  address-alias pair the YR alias generation does not bind (the RA2 alias tool was
  fixed for ELF; the YR one was not). The member call and the free call have the same
  arm64 argument shape (	his/HouseClass* in x0).
- Next: extend the YR alias generation for these pairs (same-address, shape-compatible
  member/free) and let alias_defsym.txt bind them, then rerun the combined lane.
## A02 alias audit follow-up (2026-12-13)

- Run 49069927663 still listed the four YR alias symbols. Running yr_aliases.py on
  the archived yr-engine-one.o with --target android binds all of them locally
  (274 address names bound), e.g. FUN_0050DAC0 -> HouseClass::FUN_0050DAC0,
  FUN_006CFD40 -> TabClass::Get_Button.
- The gap: the combined engine partial links applied only the entry alias, not the
  engines' alias_defsym.txt response files. Commit 0dca06b adds both engines'
  response files to their partial links (and carries A06's teardown wiring).
- Pending: run 49071939154's combined log.
## Combined link: PASSED (run 49071939154, 0dca06b)

- combined CI job: success. [739/740] Linking CXX shared library libyr-native.so
  and the final libra2yr-one.so link completed (Build the combined library ✓).
  The alias response files on the partial links resolved the four YR symbols.
- Not yet done: packaging libra2yr-one.so as the APK's libmain.so, the RA2/YR
  selector in the launcher, and any device run of the combined library. The APK job
  still packages the RA2-only libmain.so from the RA2 lane: an APK success is not
  combined-engine success until the packaged library's provenance is checked.
## 2026-12-13 (later): combined links, APK packaging under test

- Runs 49071939154 and 49075813428: the combined CI job passed again
  (libra2yr-one.so links) and the RA2 lane stayed green.
- APK packaging: the Gradle app builds only ra2yr-one (the packaged libmain.so),
  with a CI provenance check that it carries both games; the Debug keystore is
  fixed in the repository. Packaging was still being fixed in CI
  (build.gradle syntax, then the run in progress).
- A10: one_game.cpp's settings path on Android is the app's own storage, not
  HOME/Library (committed).
## 2026-12-13: Yuri's Revenge starts on Android (device)

- logcat of the combined APK (run 49082339968 installed): "one-game: starting
  Yuri's Revenge (the game chosen last)", "engine 0: Yuri's Revenge", "yr engine first
  start: data 3481076 + bss 20 + common 20 bytes, 19 initialisers".
- Not yet observed: a YR menu. The process ends before the YR engine opens its log and
  no tombstone was written; the crash record went to fd 2, which is not the log before
  open_log. a45491b routes the handler's record to logcat as well (run 49083801236).
- Next batch: install that run, start with game=yr, read the fault record from logcat,
  fix the first YR startup fault and the YR initialiser-order items (A04/A08) together.
## YR trap audit (subagent, read-only) - 2026-12-13

832 undefined YR symbols from build/run49078180492/gen-yr/link_closure.json, classified
in C:\Users\justi\AppData\Local\Temp\opencode\yr-trap-audit.md:
- (a) online-play/WOL only: 60 (32 have a vendor body)
- (b) member/free alias pairs: 61 (55 already in name_aliases/member_aliases TSVs;
  6 spelling leaks: 5 Mach-O __Z spellings, 1 LoadStringA)
- (c) vendor body in ra2-decomp/tibsun: 43
- (d) SDL3/Win32: 210 (94 SDL_* - now covered by SDL3 as a closure system lib -
  and 109 COM GUIDs plus 7 Win32/OLE calls)
- (e) other: 458 (170 have a body in vendor/ra2-rebuild; 257 declared/assigned only,
  225 with a pinned address in globals.tsv; 26 use-only; 5 no reference)
577 of 832 carry a gamemd.exe address in yr/data/globals.tsv.

Batch order after the current run: SDL3 (done in 20a48c3) -> COM GUIDs and the Win32/OLE
calls in port/src -> the member_aliases pairs (the ELF application of member_aliases.tsv)
-> the 225 addressed data names through yr_data.
## YR runtime crash symbolized (2026-12-13)

The YR start now survives the initialiser traps (SDL3 as a closure system library, 20a48c3)
and crashes later with SIGSEGV at address 0x0. Symbolized with the archived unstripped
libmain.so (run 49125687397) through llvm-symbolizer:

  Run_Order (yr/glue/yr_harness.cpp:602)
   -> FUN_00732950 (vendor/ra2-decomp/src/uicmnds.cpp:1007)
   -> VectorClass::Clear (gen-yr/hdr/vector.h:145)
   -> Send_Packets (vendor/ra2-decomp/src/queue.cpp:1076)
   -> FUN_00575870 (vendor/ra2-decomp/src/map.cpp:5062)
   -> cfb_less (port/src/storage.cpp:433)
   -> std::string::__get_long_pointer (libc++ string)
   -> compound_streams (port/src/storage.cpp:367)  <- null pointer

Next: inspect the null in port/src/storage.cpp:367/433 (the compound-file storage the YR
asset load uses) and map.cpp:5062; decide whether it is a port defect, a YR data-binding
hole (a global left zero), or a closure placeholder - with the ownership evidence from
the archived objects, then fix and retest on the device.

## YR data: ELF names lost their first character (2026-12-14)

The YR data table loaded 2 of 1055 globals. The combined artifact's
yr_original_data.json (now archived) shows the cause: every unloaded name is
reported as `AT_007E1748` - logical_name (tools/link_closure.py) strips the
first character of a symbol unless link_closure.ELF is set, and yr_data.py was
invoked with --android-sysroot but no --target android, so the Linux CI read
plain ELF names as Mach-O ones. The declaration index is keyed by the real
names, so the lookup missed and the storage stayed a zero block
(DAT_008427D0, the 11 command-bar sound names: strcmp(NULL, "AttackMove") in
tab.cpp crashed YR's static initialisers).

- yr_data.py: --target android (or an Android sysroot) sets link_closure.ELF.
- yr_data.py: pick_declaration prefers the first usable declaration, and
  stars >= 1 covers any pointer depth (4be155b).
- The combined artifact carries yr_original_data.json and aliases.tsv.

## YR: the static initialisers run; the first link trap named (2026-12-14)

Run 49136289840 (7501fbe): yr_data loads 526 globals from gamemd.exe (was 2;
1015 .bss, 13 zero left - the ELF name spelling fix). On the phone YR then
runs 268 static initialisers after the original data, reaches main and
winmain, and stops at the first link trap: StringTable::LoadStringA(char
const*, char**, char const*, int), the Windows LoadString macro spelling of
the defined StringTable::LoadString (vendor/ra2-decomp/data/names.csv,
0x00734E60). Bound with a name alias
(__ZN11StringTable11LoadStringAEPKcPPcS1_i -> __ZN11StringTable10LoadStringEPKcPPcS1_i).

## YR: the name aliases are applied on ELF (2026-12-14)

The LoadStringA trap survived 4caa5ea because yr_aliases.py looked up the
name_aliases.tsv rows verbatim: the file is written in the Mach-O spelling
(one leading underscore) and ELF symbols have none, so every row was skipped
on Android ("alias in undefined" was never true). The rows are now stripped
of that underscore when ELF, which applies the whole alias file (the audit's
55 alias pairs) instead of one at a time.

## YR: the next traps are the screen-effect states (2026-12-14)

fca224c's device run: ChronoScreenEffect::Active is past, the next trap is
NukeFlash::IsFadingIn. Both NukeFlash functions are 15-byte reads of
NukeFlash::Status (0x00A9FABC, already bound): IsFadingIn is Status == 1,
IsFadingOut Status == 2, now in yr/glue/yr_chrono.cpp from gamemd.exe's
disassembly (0x0053A110/0x0053A120).

## YR: PsyDom::Active (2026-12-14)

The device run after 6ccd5e9 stops at PsyDom::Active, the last of the four
tiny screen-effect state reads functions.csv lists (with NukeFlash's two and
ChronoScreenEffect::Active, all now defined from gamemd.exe's bytes).
0x0053B400 is 11 bytes: PsyDom::Status (0x00A9FAC0) != 0.

## YR: the COM ids and WideToCharString in one batch (2026-12-14)

After PsyDom::Active the next trap is OwnerDraw::WideToCharString, and the
link-closure audit's (d) batch is 109 COM ids with no definition:
- yr/glue/yr_ownerdraw.cpp: WideToCharString from the tree's RA2 twin
  (vendor/ra2-rebuild/src/strtable.cpp:867), exact behaviour.
- yr_data_obj now compiles the 15 MIDL *_i.c units of
  vendor/ra2-rebuild/include (nothing linked them). They are compiled with
  yr/sdk/iid32.h so IID is the Windows 16-byte layout: midliid.h's
  unsigned long field is 8 bytes on LP64. Verified locally with the NDK
  clang (all 15 compile; the GUID bytes are Data1/2/3/4).

## YR: the click path is one real function, not missing code (2026-12-14)

ProcessClickCoords is not unimplemented: gamemd.exe has exactly one function
at 0x00692300 and its symbol is ScrollClass::Resolve_Point
(vendor/ra2-decomp/data/manifest.csv). display.h declares the same address a
second time as DisplayClass::ProcessClickCoords and display.cpp calls it
under that name, but the decomp already implements it
(vendor/ra2-decomp/src/scroll.cpp:97) and house.cpp:2260 calls
Map.Resolve_Point. yr/glue/yr_display.cpp forwards the DisplayClass spelling
to that one implementation (Map is a MouseClass, which derives from
ScrollClass) instead of carrying a second copy of the code.

The same batch closes the two other traps the click run named:
- INIClass::GetTechnoType (0x00476EB0, yr/glue/yr_ini.cpp): read the entry as
  a string, then Infantry, Unit, Aircraft, Building TypeClass::From_Name over
  their type arrays, returning the first match.
- HouseClass::IonSensitivesShouldBeOffline (0x0053A130, yr/glue/yr_house.cpp):
  3 bytes, `xor al,al; ret` - always false.

## Java: the launcher log (2026-12-14)

Everything before the engine starts is now recorded, not just shown on screen:
- SessionLog (android/app/src/main/java/io/github/ra2native/RA2/SessionLog.java)
  sends every line to logcat and appends it to Logs/java.log next to the
  engine's log (Documents/Ra2Native when shared storage is available, else the
  app's private folder), fsynced, one rotation at 1 MB.
- RA2Application logs the process start; its uncaught-exception handler now
  writes the full stack trace to the same file (the Diagnostics record stays).
- LauncherActivity logs onCreate/onPause, every settings read and write (the
  file and the values) and the Play choice.
- RA2Activity logs the SDL library list (getLibraries), onCreate/onResume/
  onPause/onDestroy, the folder-picker flow, the in-place-or-copy decision and
  the nativeFolderChosen JNI call.
Compiled locally with javac against android-35's android.jar (SDLActivity
stubbed - SDL is fetched in CI, never copied here): exit 0.

## YR: the click crash is a missing return, not a missing function (2026-12-14)

The first tap on the menu after bd39cc9 crashed with SIGSEGV at fault address
0x3b9 and no trap in the log. Symbolized with the run's own unstripped
libmain.so: the fault is `ldr x8,[x0,#0x3b8]` (SlaveOwner) at the entry of
TechnoClass::Response_Select with x0 = 1, reached from the VoiceDeploy slot of
the vtable (a25c8c `blr QueueVoice`, no epilogue, falling into Response_Select).

Cause: TechnoClass::VoiceDeploy (gamemd 0x00708E00) is declared `int` but the
decompiled source has no return statement. That is undefined behaviour, and
clang emits no epilogue for it: QueueVoice returns to the next function in the
layout. The original binary returns normally at 0x708EA0 (its eax is whatever
the last call left; no caller reads it).

Fix: yr/fixups.json appends `return(0);` to VoiceDeploy's body. Verified with
the real generator (yr/tools/yr_units.py, 435 units) - the fixup applies and
the generated techno.cpp has the return.

The same class, found by scanning the shipped libmain.so for functions whose
last instruction is not a terminator (27958 functions; 10 candidates, of which
one is .plt): TechnoClass::VoiceCapture, VoiceEnter, VoiceHarvest, DisguiseAs,
InfantryClass::DisguiseAs and BuildingClass::VoiceDeploy also end in a call
with no return. Each original returns at a real ret (0x709050/0x709090/
0x70E2A2/0x522754/0x459C95) with garbage eax that no caller reads; all six got
a `return(0);` fixup and were verified in the generated units.

## YR: the duplicate names, one batch (2026-12-14)

The real YR link closure (build/run49307273555-combined/gen-yr/link_closure.json,
108 symbols - an earlier 63-name list was the RA2 side) plus an audit of
same-address/different-name functions found 12 where the build references a name
nothing defines while the same gamemd address is implemented under another name.
Fixed with the mechanism that fits each:
- call-site renames via yr/fixups.json: Map.sub_657CE0() ->
  Map.Complete_Radar_Refresh() (map, saveload, techno; 8 calls),
  Line_In_Bounds -> Clip_Line_To_Rect (planmgr, radbeam), the local OwnerDraw
  struct in mpscore.cpp -> Get_Display_Rect, and ConvertIMECharToWide's
  WPARAM/LPARAM declaration -> (unsigned int, long).
- forwards in yr/glue: OwnerDraw::DrawItem -> Draw_Item (yr_ownerdraw.cpp),
  INIClass::GetSection -> Find_Section (yr_ini.cpp), UI::CenterWindow ->
  Center_Window_Within_Window (yr_ui.cpp), InputManagerClass::DoSomething ->
  WWKeyboardClass::Clear (yr_input.cpp), Speech_Name -> FUN_00752460
  (yr_vox.cpp), LightningStorm/PsyDom::PrintMessage -> FUN_0053AE00/B410
  (yr_ion.cpp). Each was checked not to recurse.
- yr_aliases.py now also accepts ELF's one-underscore C++ spelling, so the
  automatic functions.csv-name binding runs on Android too.
All 336 fixups verified with yr_units.py (435 units).

## YR: the menu-tap crash was a failed surface lock (2026-12-15)

After the click-path batch, a tap in the menu crashed with SIGSEGV at fault
address 0x13689e and no trap. Symbolized with the run's unstripped libmain.so:
XSurface::Draw_Ellipse wrote through Lock()'s NULL. DSurface::Lock returns
NULL while the window is not in focus (Restore_Surface's
!WindowedMode && !GameInFocus), and the port keeps rendering the menu when
unfocused (the phone was locked during the adb test); RA2's menu simply never
draws a radial indicator. The original never draws while unfocused, so it has
no check; Put_Pixel does, and Draw_Ellipse's own result is Unlock()'s, so the
fixup makes it return false. Device check after the fix: four taps, no trap,
no crash.

## YR: the UI/data and codec trap batches (2026-12-15)

The YR closure (108 symbols) shrinks by these, all verified with yr_units.py:
- MSTextLayout is the original's BinkHandle (same five gamemd addresses), so
  yr/glue/yr_msbink.cpp forwards through a heap BinkHandle (the storage is the
  32-bit size, 0x34) with fixups widening the truncated Surface* arguments.
- Data defined as the original stores it: ObjectType SelectShapes/Pip2Shapes
  (NULL), OwnerDraw combo-drop HWNDs (NULL), Game::bVideoBackBuffer (true),
  TeamEvent/TeamNumber (0). The sidebar shape statics are really
  DAT_00B0B468/6C/70 (fixup, no split storage), and EnableMPSyncDebug is the
  same byte as DAT_00B04880 (fixup).
- LCW_Comp gets its C linkage (lcw.h declares it extern C; the body was
  already the RA2 transliteration); TechnoClass::ForceCreate returns false
  like the original's shared base slot; VeinholeMonsterClass::Class_Of
  returns Rule->VeinholeTypeClass.
- ELF label spellings: the StringTable::LoadStringA alias target, the
  member-alias owner symbol in yr_units.py, and the two FUN_0072D450/
  FUN_0072E280 asm labels in ownrdraw_native.inc (Mach-O has two leading
  underscores, ELF one).
- Reports not yet integrated: the VQA/voxel codec group (ASM_UnVQ*, SOS,
  AudioUnzap - movie playback) and the Int<64>/getch group, in
  C:\Users\justi\AppData\Local\Temp\opencode\yr-batch-codec.md.
Device check: the YR menu runs four taps with no trap and no crash; RA2 still
runs the same taps.

## YR: the VQA codecs, the reference touch model, scrollbars (2026-12-15)

- yr/glue/yr_vqa_asm.cpp: the ten VQA/audio C symbols of the codec batch, with
  the project's VC6 32-bit long types (RA2_ULONG/RA2_LONG) as their headers
  declare them (the first push failed on LP64 `unsigned long`).
- touch.cpp: the IronHarborMobile model - one finger is the left button (band
  box, sidebar slider/list drag), two fingers pan, a hold's right click fires
  when it matures, a second finger takes over a band after releasing it, the
  survivor is re-anchored (its lift is not a tap), a tap clicks at the lift
  point. tests/touch_gestures_test.cpp updated and passing locally
  (g++ -std=c++17 -Wall -Wextra).
- port/src/user32.cpp: a window keeps Windows' canonical class name
  ("ScrollBar" for the game's "Scrollbar"), the menus' missing scrollbars'
  root cause: OwnerDraw::InitializeCtrl compares the class name with strcmp
  and installed SysListViewHandler instead of ScrollBarHandler.
- host.cpp: a three-finger tap toggles a performance overlay (FPS, frame
  time, window size, RSS); the SDL pointer and the game cursor stay hidden on
  touch (RA2_NATIVE_TOUCH_CURSOR keeps both).
- Cursor audit (yr-cursor.md): the shape table, frame layout and action
  mappings already match the original; no cursor symbol is trapped. The
  visible suspects left are asset/host policy, to be checked on the device.
- Power bar audit (yr-scrollbars.md): the YR code path is complete and
  nothing on it is trapped; its global DAT_00884B8D is the member
  Map.IsSidebarActive, already aliased in yr/data/member_aliases.tsv.

Device check: YR taps run with no trap and no crash on 49463285669.

## U0: the PLAN1 reconciliation and the baseline (2026-12-15)

Status: passed (the earlier gates are reconciled below; the baseline receipt exists).
Source: `709fc10` (PLAN1/docs only; the code is `5b0490b`, the last code commit).
Device baseline: POCO 2412DPC0AG, Android 17 (SDK 37), arm64-v8a, serial
adb-PVIJX4R4TGN7AIRS-QxxMVT; installed APK `build/run49496029709/app-debug.apk`,
SHA-256 87210A96E13BF124426D18CEBF26B4221CF1A5BC0D907C03529BB7F7B1E1D1AC (run 49496029709,
green: arm64 + combined + apk).

PLAN.md A01-A20 against this HEAD (re-verified in the tree, not taken from the old
audit):

| ID | Now | Evidence |
|---|---|---|
| A01 | addressed | .github/workflows/android.yml has no continue-on-error; the combined job's failure failed runs 49461517963 and 49473582256. |
| A02 | carried open | yr/combined.cmake:48 and :218 still pass -Wl,--allow-multiple-definition; per-engine localization is in place (--keep-global-symbol, combined.cmake:227). |
| A03 | addressed structurally | one_game.cpp:96-98 declares the section boundaries in extern "C". |
| A04 | addressed | yr/yr.cmake:319 passes --objcopy/--only for the YR units; the YR initialisers run (268 after the original data, PROGRESS). |
| A05 | carried open | alias_defsym/entry alias flags remain (combined.cmake:218); ELF name binding improved (yr_aliases.py). |
| A06 | addressed for Android | __cxa_atexit is engine-scoped (one_game.cpp:99-105); finalize_engine is the Apple path only. PLAN.md's appendix keeps three proofs open. |
| A07 | carried open | engine_marker.c:12-13 still names Mach-O sections (__DATA,__bss). |
| A08 | addressed | defer_initializers.py is run with --objcopy and an explicit unit filter for YR (yr.cmake:315-326). |
| A09 | addressed | one process-wide JNI bridge (host_android.cpp); the single nativeFolderChosen export is in the combined library. |
| A10 | addressed | one_game.cpp settings_path has an explicit Android branch (Documents/Ra2Native); the HOME path is the macOS/iOS one. |
| A11 | addressed on the main path | engine_teardown runs the engine's registrations; G5's device switch soak stays open. |
| A12 | addressed | build.gradle builds the combined target; the apk job's "Verify the packaged libmain.so is the combined library" step passes. |
| A13 | carried open | per-game saves/settings isolation is implemented (RA2.INI/RA2MD.INI); the device switch test is G5. |
| A14 | carried open | one_game.cpp:226 still readlinks /proc/self/exe on the desktop path. |
| A15 | addressed | combined builds through ccache too (the combined job's ccache steps). |
| A16 | carried open | lifecycle audit is a runtime gate (G3/G5). |
| A17 | in progress | the YR closure is the work queue (link_closure.json; batches in PROGRESS). |
| A18 | carried open | the MCV voice report is a runtime check (G5). |
| A19 | carried open | desktop-executable CTests in combined.cmake remain host-only. |
| A20 | addressed by this entry | receipts distinguish RA2-only, YR-only and combined.

## U1-U5: implementation receipts (2026-12-15)

Source: the commits named below on android-port. Baseline device: POCO 2412DPC0AG,
Android 17 (SDK 37), arm64-v8a.

| Gate | Commit | Host test | CI | Device |
|---|---|---|---|---|
| U1 portrait launcher, Mobile/PC, Mobile default, modality | 38d5c96 | javac (android-35 android.jar) exit 0 | run 49509611050, green (arm64 + combined + apk) | pending: needs the APK with U1 installed |
| U2 250 ms arm vs 450 ms right click | af38959 | touch_gestures_test: all checks pass, incl. 249/250/251 and 449/450/451 | run 49509611050, green | pending |
| U3 ordered zoom steps + pinch/pan mode | 901991d | touch_gestures_test: all checks pass, incl. pinch-crossing/centroid | run 49511856611 (with U4a), pending | pending: RA2 and YR zoom anchor checks |
| U4a rail model | 34d2bb3 | command_rail_test: all checks pass | run 49511856611, pending | n/a (model) |
| U4b in-game rail | 914c83d | none (host.cpp needs SDL) | not yet dispatched | pending |
| U4c launcher rail editor | 54af29d | javac exit 0 | not yet dispatched | pending |
| U5 overlay phases | 8764829 | none (host.cpp needs SDL) | not yet dispatched | pending: overlay-on/off overhead |

Unresolved / next: push U4b-U5 once 49511856611 ends, then device-test
launcher portrait, Mobile/PC cursor, gesture timings, rail interaction and
the overlay, and only then start U6. |

## PLAN1 U1-U5 audit fixes and early device receipts (2026-12-15)

Status: source fixes committed, CI green through d7a85e5, the device matrix still
pending on the owner's phone. No gate is claimed passed by this entry alone.

CI runs (exact SHAs):
- 49515275779 @ ccac16d: failed, the U5 compile error below (arm64 + combined).
- 49516602158 @ d225f43: green (arm64, combined, apk). APK SHA-256 07DD763C...C0727.
- 49518977599 @ d7a85e5: green (arm64, combined, apk). APK SHA-256 15A0D03C...38890.
- 49521449720 @ d9c157f: pending when this was written.

Commits after the U1-U5 receipt table:
- d225f43 U5: SDL3's SDL_GetCurrentDisplayMode returns a pointer (49515275779 caught it).
- 4b5d43f Touch tests: band takeover and survivor re-anchor (host test passes).
- 99cbb7c U4c: the editor previews the rail's real tile height.
- c1fc11e Android test hook: RA2_NATIVE_* environment from an adb extra.
- dc283ab U4b: 30-point tiles with rows capped by the usable height (the old
  40-point tiles made a 464-point rail on a 375-point screen), reload on entering
  play, clamped saved place, opacity on the rail and tiles, modifiers released on pause.
- d7a85e5 U5: the second's worst frame (it was never written) and input/game/present
  averages and p95; the overlay sits beside the rail.
- 81aef1b U5: the stats math in platform/sdl/perf_stats.hpp with tests/perf_stats_test.cpp.
- d2c64d4 U1: the SDL pointer switches with the profile, not once per process.
- d9c157f U3: port/include/ra2port/zoom_steps.hpp shared by both engines, with
  tests/zoom_steps_test.cpp (order, anchors, bound, sequential-vs-coalesced).
- e73a069 U4: a control group tile recalls on tap, assigns on a 500 ms hold
  (Ctrl+digit), centres on the game's double press.
- d5ae485 Android test hook: the --play/--skirmish harness switches from the environment.

Device evidence so far (POCO 2412DPC0AG, Android 17, arm64-v8a):
- Launcher portrait: uiautomator hierarchy rotation=0, bounds [0,0][1220,2712];
  the game's SurfaceView is 2712x1220 at rotation=1 (the game stays landscape).
- The launcher shows the Mobile profile with its touch note and Customize command
  rail (the saved enh_controls=mobile); the rail editor opened on the device and
  its onPause saved enh_rail=v1;... (18 items) to the one settings file.
- Two-finger tap: the device had enh_twofinger=none, so the gesture did nothing by
  setting; it is rightclick now (the owner asked for the deselect action).
- Not yet verified on device: the PC profile and its cursor, the 249/250/251 and
  449/450/451 ms boundaries, pinch anchor stability in RA2 and YR, rail
  scroll/drag/collapse/tap in play, the three-finger overlay. The owner is using
  the phone; these need it in the foreground.

## PLAN1 U6 device evidence (2026-12-15, APK 11DB7809)

Status: the gesture/rail/overlay items below are verified on the device; the
benchmark campaign has its baseline started (not finished), and the phone is
now disconnected from adb (wireless debugging off), so nothing more can run
until it is reconnected.

Source and APK: run 49526408001 @ f296bd1 (arm64 + combined + apk green),
installed APK SHA-256 11DB7809896DB410F828A393AFC372082E7503029E22B35FB96AE5825909C9C6
on the POCO 2412DPC0AG, Android 17 (SDK 37), arm64-v8a.

Device receipts, from the game's own log (Documents/Ra2Native/Logs/ra2-native.log):
- Launcher: uiautomator hierarchy rotation=0, bounds [0,0][1220,2712] (portrait);
  the game SurfaceView is 2712x1220 at rotation=1 (the game stays landscape).
- Modality follows the profile, not SDL's capability: "host: control profile
  Mobile (mode 2)" with enh_controls=mobile and "host: control profile PC
  (mode 0)" with enh_controls=classic.
- YR r-pinch (scripted two fingers, midpoint moving 424-429,308): 19 anchored
  zoom steps 2.000 -> 3.071 -> 2.500, "anchor error 0.00,0.00" at every step;
  mapcheck at 2.5x: 8710 pixels, largest error 0.0001, 0 come back as another;
  no click during the pinch.
- RA2 (game=ra2), the same script: 19 anchored steps, anchor error 0.00,0.00;
  mapcheck at 2.5x: 8710 pixels, largest error 0.0001, 0 come back as another.
- Two-finger tap (both engines): "touch: two-finger tap: right click"
  (enh_twofinger was none on the device, which is why the owner saw nothing;
  set to rightclick).
- Three-finger tap (both engines): "host: performance stats on (three-finger
  tap)" toggles the one existing overlay.
- Rail (YR skirmish, real taps): the FIRE tile: "host: toggle FIRE on"; the grip:
  collapsed, "host: toggle FIRE off" (the held modifier released) and
  enh_rail persisted with collapsed=1; the C1 tile: "1 (control group)
  pressed"; an 800 ms hold: "Ctrl+1 (assign group) pressed" and
  "host: rail group 1 assigned".
- Baseline benchmark (YR skirmish idle, 120 s): the first run measured 7 stats
  windows, fps 126-135, logic ~130/s, p95 8-10 ms, 1% low 66-113, RSS 418 MB -
  but the phone's screen slept mid-run and paused the app, so it is not a
  finished baseline. bench/run.ps1 now keeps the screen on.

Not yet verified: the PC cursor visually (the modality log is the receipt), the
250/450 ms boundaries on the device (the host tests cover them), the rail scroll
gesture, and the U6 campaign itself. Next: reconnect the phone, rerun the
baseline scenes, then the heavy/3k scenes.

## PLAN1 U6 device benchmarks: start-present and the instant ceiling (2026-12-16)

The phone: POCO 2412DPC0AG, Android 17 (SDK 37), arm64-v8a. The screenshots and
logs are in %TEMP%\ra2bench\<scene>-<time>-<tag> (manifest, monitors.csv,
ra2-native.log, summary.json). fps/p95/1% low are the medians of the measured
window between the "bench: STARTED" and "bench: DONE" markers (warm-up
dropped); the stages are the overlay's wall-time bands.

| scene | game | APK SHA-256 | fps | p95 ms | 1% low | stages avg ms (game/present/input) | spawns | units |
|---|---|---|---|---|---|---|---|---|
| start-present | RA2 | D54EAE25...C29 | 62.0 | 16.5 | 56.5 | 10.0 / 6.0 / 0.0 | 500 ok, 0 no room | 254 |
| start-present | YR | C9B19A05...AF8 | 71.0 | 15.0 | 64.0 | 2.1 / 5.95 / 5.95 | 500 ok, 0 no room | - |
| 500-instant (as defined) | YR | C9B19A05...AF8 | 1.0 | 30.4 | 28.0 | 1420.5 / 14.6 / 0.0 | 79895 ok, 0 no room | - |

- start-present = "spawn MTNK x500" as ONE burst at the first harness frame
  (RA2_NATIVE_ORDERS="+1 spawn MTNK x500", no repeat). Both games: every
  spawn succeeded and the midpoint anchor error was 0.00 at every zoom step.
- 500-instant was defined as "+1800/1 spawn MTNK x500": 500 EVERY frame, not
  500 at once. Over about 160 frames 79,895 tanks were created (no "no room"
  at all), game time reached 1420 ms a frame, RSS 792 MB, and the phone became
  unresponsive; the scene now reads "+1800 spawn MTNK x500" (one burst).
- The spawn ceiling is therefore not 500 and not 80k: the ring search kept
  finding cells; the limit observed is CPU/memory (the 80k run at 1 fps), not
  "harness-spawn: no room". No run has produced a "no room" line yet.
- units = the count in the last harness-state line; RA2's 254 of the 500 spawned
  is the enemy AI's kills over the measured window, not a spawn failure.
- Zoom defects seen on device and fixed in source since (not in these APKs):
  the 1.0x crossing logged a 57 px anchor error (a stale pixel origin), and the
  pinch jumped up to 6x per event; the current tree reads the origin after its
  update, rebases impossible span jumps and slew-limits a frame's zoom to 8%.

## Mod port batches (B1-B7)

- **B1, INI and registries**: the extension layer's engine wiring is in
  (`63a353f`). `yr_ext_registry.hpp` holds the armor type registry, seeded with
  the engine's own names so index i is ArmorType i, extended by `[ArmorTypes]`
  (`Name=<armor>` inherits that armor's multipliers). `EngineIniSource` adapts
  `INIClass` (`Get_String`, `Entry_Count`/`Get_Entry`), and `YR_Ext_Load_Rules`
  runs right after `Rule->Initialize(*RuleINI)` (a fixup of the scenario unit).
  Host test: `tests/yr_ext_registry_test.cpp`. Device check: the
  `ext: armor types ...` line read from the real rules INI.
- **B2, AttachEffect**: the techno path hooks are wired through a C bridge.
  The extension logic (registries, the per-type data, the per-techno side table
  keyed by the techno's pointer) lives in `ra2_port` (`port/src/yr_ext_host.cpp`,
  reached through `ra2port/yr_ext_host.h`), because the YR units define `_WIN32`
  for the VC6 headers and libc++ then takes its MSVC/Windows configuration
  against bionic and does not compile (reproduced locally with NDK 27:
  `<vector>`/`<map>` fail in `locale_win32.h`, `<string>` alone is fine). The
  unit side (`yr/glue/yr_ext_engine.cpp`) is C only: it passes `INIClass`
  pointers, armor names and type names across. Hooks: attach on
  `TechnoClass::Init` from the type's `AttachEffect.AttachTypes`, tick and
  expiry on `TechnoClass::AI`, the armor multiplier on the damage seam in
  `TechnoClass::Take_Damage`, and the entry erased in the destructor (fixups of
  the techno unit). The overlay INI (`RA2_NATIVE_EXT_INI`, on Android through
  the `ra2_env` intent extra) adds test or mod sections without touching the
  user's rules. Host test: `tests/yr_ext_host_test.cpp` drives the bridge
  (attach, halved damage, expiry, destroy, unknown type). Device check: spawn
  MTNK with an attached effect from the overlay and read the
  `ext: ... armor x0.50` line.

## PLAN2 (authoritative since 2026-12-16)

- PLAN2.md (commit f0215ed) supersedes the scheduling, architecture and release
  policy of PLAN1/PHOBOS-PORT-PLAN/MOD-PORT-ROADMAP/CI-RUNBOOK where they
  conflict. Integrate first; the full physical device campaign qualifies the
  final integrated candidate. All APKs (Vanilla, Phobos, Ares+Phobos) are
  private in RA2ModernFiles.
- P0 batch (`1f319c0`): every APK now goes to the private `nightly` release in
  RA2ModernFiles (read back and hashed before delivery is claimed; the token is
  in that step's environment only); docs-only pushes skip the build; Gradle
  dependency resolution retries a verified transient error (429/5xx/reset) up
  to three times; `mod-inputs.yml` logs fixed labels only and validates write
  access with a sentinel that is read back, deleted and verified gone (run
  49691858503, success); the hook-status sidecar migrated to `phobos_revision`
  + `hooks` (the 58 IDA notes kept, the 0x%08X key format fixed so they apply)
  and the report now shows the pinned revision
  `6878a4949cc54e19cf998b7b7656091779485d0f` and 2 implemented hooks.
- B1/B5 batch (`9701d32`): custom armor reaches the live damage and threat
  paths - `Armor_From_Name` resolves `[ArmorTypes]` names and every
  warhead-versus-armor read in `combat.cpp`/`techno.cpp` goes through the
  extension accessor, so no read indexes the engine's `Modifier[]` out of
  bounds. Warheads are enumerated and cached at load. The extension layer is
  opt-in (`RA2_NATIVE_EXTENSIONS`, default off: inert, no allocations or logs);
  `yr_ext_source_release` drops the engine INI after the load pass; CI runs the
  extension tests under ASan/UBSan.

## Ares seam reconciliation and the zoom/rail batch (2026-12-16)

- `6bbdeb5` (run 49715048688, four jobs green): the `ares-phobos` lane's first
  real failure was configuration, not code - 16 fixup rows matched nothing once
  the pinned Antares fixups were applied after ours, because ten of our rows had
  already consumed the same original text. Those rows now carry
  `skip_with_extension` and are left out only when an extension is configured
  (the Phobos-only build is unchanged), so Ares's fuller logic applies at those
  seams; the techno-destructor hook moved before the managers, out of the
  `PlanningToken` block Ares edits. The pinned ra2yr-ares now configures,
  compiles and links against our engine. Re-adding our AttachEffect tick at an
  anchor Ares does not edit is the follow-up.
- `4a7d5ea`+`d4c18bf` (run 49719398275, four jobs green): the pinch stopped
  working through a backlog - `ZoomSteps` keeps at most `kKeep` (4) samples and
  a direction reversal drops the other direction's waiting samples, so the zoom
  tracks the fingers instead of replaying stale motion; each kept sample still
  keeps its own midpoint anchor. A "Command rail size" row (100/85/70%) now
  writes `command_rail::Config::scale`, which the rail had but nothing exposed.
  Host test `tests/zoom_steps_test.cpp` covers the bound and the reversal.
- `d4c18bf` APK (sha 4E2214B5...F232) installed with `adb install -r`, data
  kept, launched without a crash, force-stopped: smoke test only, not the
  physical zoom campaign.

## Mods in the launcher (2026-12-16)

- `fbd31b8`+`bcd35dd` (runs 49726454559 cancelled by the follow-up push,
  49728083155 success, four jobs green): the portrait launcher has a
  `04 / Mods` section - one row per `Mods/<name>` for the chosen game plus
  vanilla, the chosen one marked IN USE, a summary under Play naming what
  Play will start, and a per-game choice (`mod_ra2`/`mod_yr`, the keys
  main.cpp reads) saved on the tap. `ModsCatalog.java` mirrors
  `mod_catalog.hpp`/`mod_import.cpp` (the same `[Mod]` keys, nested root,
  `Game=` filter, and the rule that a folder shipping `ares.dll` needs
  Ares); a mod the build cannot run is marked and unselectable.
  `tests/ModsCatalogTest.java` runs in CI with javac/java.
- The layers are launcher switches (`ext_phobos`, `ext_ares`; `64b083b`,
  run 49729957765, four jobs green): both default on. main.cpp checks a
  mod's requirements against the switches (`off` counts as absent) and
  turns the layer on for a mod's start (`RA2_NATIVE_EXTENSIONS`), so a
  launcher start and an adb start agree; vanilla still starts with the
  layer off. A layer switched off clears a selection that needs it. The
  shipped APK has no Ares (`BUILD_ARES`/`kBuildOffersAres` false), so its
  switch is disabled and Ares mods stay NEEDS ARES; an APK from the
  ares-phobos lane defines `RA2_NATIVE_ARES` and gets both layers on.
- APK `64b083b` (sha 24C661A5...F740) is verified in the private nightly
  but not yet installed: the phone was off the wireless adb link when the
  install ran (the earlier `d4c18bf` APK remains installed).

## PLANTOMODS M0-M2 receipts (2026-12-16)

- M0 `8bbebb5` (run 49742983166, four jobs green): one capability contract
  (`capabilities.hpp` + `NativeCapabilities`, from the Gradle extension input),
  strict boolean parsing, independent per-layer activation (`ext_activation.hpp`,
  `ra2_ares_enable(int)`), and the combined host objects now receive the
  extension definitions.
- M1 `d8aacc2`+`80122e8`+`c729ade` (run 49753948402, four jobs green, the
  Ares+Phobos lane included): the ten `skip_with_extension` rows are retired.
  `yr/fixups.json` owns each location once through the seam in
  `yr/glue/yr_ext_seam.cpp`, which calls Antares's AI/armor functions only behind
  `RA2_HAVE_ARES` and `ares::enabled` and ticks the Phobos state independently.
  `yr/ext_overlap.json` pins the external rows by index, revision and
  normalized-line-ending SHA-256; `check_fixup_overlap.py` reports the pin. The
  DSurface guard is unconditional, the armor registries are compared once per
  rules load, and a techno's type conversion replaces the old type's effects
  and shield. The first two runs failed on the pin's CRLF hash and on a quote in
  the assertion script; both were fixed.
- M2 `ed5c841`+`19fff38`+`5ae93c3`+`b6f4b0a` (runs 49750269093, 49764163746,
  49770552113, four jobs green): a present `mod_ra2`/`mod_yr` key - even empty -
  is the choice, and the legacy `mod` migrates once; a shipped
  `ares.dll`/`phobos.dll` names its layer whatever the manifest says (exact
  tokens, the DLL is never loaded); an unknown `Game=` runs nowhere and a mod
  that cannot run is an error at start, not a silent vanilla launch; a long
  press removes a mod folder after confirmation (only a direct child of Mods,
  links not followed, the selection cleared).
- M3 `759d690` (run 49767580989, four jobs green): the .zip import's safety
  budget (`mod_archive.hpp`, host-tested): entry count, path length, per-entry
  and total size, expansion ratio, the .zip size, duplicate/case-colliding and
  NUL paths, and a free-space reserve before writing.
- The private APK is named by its real build mode now
  (`RA2Native-phobos-<sha>.apk`, verified in the nightly release).
- M3 `4c4fa3a` (run 49805809299, four jobs green): the mod import streams.
  `mod_extract.hpp` reads a .zip in bounded 64 KiB chunks (two passes over the
  central directory, no whole archive or entry in memory), checks every
  entry's declared size and CRC-32, normalizes paths (no `..`, absolute,
  drive, NUL or control names), refuses duplicates, case collisions,
  file/folder clashes, links and special files, and enforces the budget and
  the free-space reserve before writing. `mod_import.cpp` stages through
  `O_NOFOLLOW` directory descriptors, creates files exclusively, syncs and
  publishes with one rename, and only deletes the staging tree it made.
  A successful archive becomes `<name>.zip.imported`, so removing a mod no
  longer reinstalls it; a failed or cancelled import keeps it for a retry.
  Tests: `tests/mod_extract_test.cpp` (in-memory ZIP fixtures) and
  `tests/mod_import_fs_test.cpp` (the real filesystem).
- M1/M2/M3 `2900e15` (run 49809486511, four jobs green): one armor identity
  authority (`YR_Ext_Armor_Index` asks Ares's registry whenever Ares is on, the
  registry the versus accessor reads; a disagreement is an ERROR receipt);
  `ext_reset()` is a full teardown; resume markers live beside their
  checkpoint in the per-game/per-mod write folder; the save folder is named by
  the chosen mod folder, not the innermost resolved one; one `mod_refusal`
  serves the app and the `--mod` debug path; the launcher copies and deletes
  mods off the UI thread with progress, Cancel, sanitized provider names,
  exclusive `.part` files and atomic publication; the Ares lane keeps no
  ccache and uploads no raw log.

## Extension hook tracker: the audit and the per-subsystem report (2026-12-16)

Why the tracker said "2 implemented": per-hook states in
`phobos/hook-status.json` need evidence for that hook's own behaviour, and
our extension work was recorded at the feature level instead. The audit
confirms the 2 are real (the TechnoClass::AI seam at 0x006F9E50 and the
shield damage intercept at 0x006F7D31) and that no other hook has that
evidence; it does not invent more.

What changed:

- `phobos/hooks.json` is the committed hook inventory (2,099 sites from the
  pinned checkout), so the report generates without the checkout.
- `phobos/feature-status.json` is the evidence matrix: 12 Phobos features
  (7 tested, 1 implemented, 4 remaining) and 4 Ares features (3 integrated,
  1 remaining), each with the Phobos/Ares modules it touches, our source and
  the tests that actually run it. No feature is `validated`: that needs a
  real gameplay run, and compilation never counts past `integrated`.
- `ares/fixups-summary.json` is the pinned Ares tree's 1,190 fixup rows by
  file, of which our shared seams own 12; 1,178 remain.
- The report now has a per-module table (mutually exclusive states summing
  to the total, and a `remaining` column), the feature matrix and the Ares
  section, plus the old per-hook table.
- `tools/phobos_map.py --check` compares the generated text with the
  committed report; the Android workflow runs it, so a batch that changes the
  evidence without regenerating the tracker fails.

The honest summary: the Phobos location inventory is 2,099 hooks (2,050
addresses, 2,041 resolved automatically, 58 manual), 2 have implementation
evidence beyond a mapped location, and most of the extension surface is
still `remaining`.

## Ares pin upgrade and the 1,368-row audit (2026-12-17)

- The Ares extension pin is `2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295` (upstream
  HEAD when checked). Its `fixups.json` has 1,368 rows (LF SHA-256
  `18d49ca0e5...abfb`), up from 1,190; the 12 rows our seams own are
  byte-identical at the same indices, and no new row edits a seam's line.
  The pin was verified independently by the lead and the seam objects were
  rebuilt against the candidate.
- Every row was classified (`docs/ares-row-audit.json`, all anchors applied
  to our reconstructed tree in order): 1,356 inherited (Ares's own
  implementation provides the behaviour once the row applies), 12
  seam-owned, 0 missing-integration and 0 behavioural-failure with evidence.
  An inherited row is not missing work merely because our adapter does not
  own its hook - and none of this is runtime validation: the Ares lane builds
  and links it, no gameplay run proves it.
- The generated tracker's Ares section now carries those counts (read from the
  audit file, checked against the pinned summary) beside the seam-owned rows.

## The Ares+Phobos APK lane (2026-12-17)

- `assembleAresDebug` is a real Gradle build type (initialized from debug,
  same applicationId, versionCode, and checked-in debug signer): `-PextDir`
  stays the one input that configures both `RA2_YR_EXTENSION` and the
  launcher's BuildConfig, the variant is disabled without the tree, and an
  explicit Ares task without it fails at configuration instead of packaging a
  Phobos-only library under an Ares name. Its APK is
  `RA2Native-ares-phobos-<sha>.apk`.
- The jni CMake maps the variant's build type name to Debug: an unknown
  `CMAKE_BUILD_TYPE` would silently get no configuration flags (verified:
  `aresDebug` configures as `Debug`, the standard APK's native config).
- `packaging/private/ares-private.yml` is the draft private workflow for
  RA2ModernFiles: dispatch-only, exact pins, private namespaced ccache, no
  artifact upload, write sentinel and read-back hash verification.
- No Ares APK was built locally: the variant, BuildConfig generation, naming
  and a native configure were verified; a full assemble, signing check and
  install stay for the private workflow and the device.

## Build caching audit (2026-12-16)

Measured from the repository's real cache and run data, not assumed:

- Cache usage: 4 entries, 10.85 GiB against GitHub's 10 GiB quota. Three of
  them were ccache snapshots of ~3.6 GiB (one per recent run: 48acdc1,
  39de5ae, f0d5bc3) plus the 157 MiB toolchain cache. The Gradle
  dependency/build cache was already evicted by that churn.
- Cause: the arm64, combined and apk jobs all restored the same
  `ccache-android-<ndk>-` prefix and all tried to save a new entry per run,
  so every push wrote ~3.6 GiB three times and pushed everything else out.
  The 2 GB ccache limit was not reflected in the saved size.
- Run wall time over the last ten successful runs: 13.8-18.3 minutes.

Changes:

- Per-configuration namespaces after a measurement: a single shared cache
  restored only 2.6-3.9% hits (each configuration compiles a different
  object set, and one lane's save cannot carry the others' objects). The
  arm64, combined and apk lanes now each own `ccache-<config>-<ndk>-<sha>`
  with their own restore prefix.
- The native ccache limit is 2 GB per namespace: three namespaces at 2 GB
  plus the toolchain cache and Gradle fit the 10 GB quota, while 5 GB each
  would not. The 5 GB evaluation therefore applies only to a future
  single-namespace layout.
- Gradle: dependency and build caching stays on (`org.gradle.caching=true`,
  setup-gradle restores/saves the caches) with `gradle-home-cache-cleanup` so
  it cannot grow unbounded, and the build runs with `--build-cache`.
- Every native lane prints `ccache --show-stats` after its build. Measured:
  cold seed 0 hits / 510 misses; a shared-cache warm run 2.6% (arm64) and
  3.9% (apk); the first per-configuration warm run 0% (arm64), 4.08%
  (combined), 3.99% (apk), because the per-configuration entries had just
  been created. The cache ledger showed why growth stalled: two legacy
  shared entries held 7.3 GiB of the 10 GiB quota. They were deleted (usage
  1.06 GiB), so the per-configuration caches can grow to their limits; the
  next runs are the real warm measurement.
- A restored `ccache.conf` was resetting the limit to the earlier 5 GB after
  the setup step, so the limit is now also set as `CCACHE_MAXSIZE=2G` in the
  environment (which wins over the config file).
- The hit rates stayed flat (0%, 4.08%, 3.99%) even after the quota was
  freed, with identical percentages: the cause is ccache's default
  `compiler_check=mtime`. The NDK is reinstalled on every runner, so its
  mtime changes each run and every cached object is invalidated.
  `CCACHE_COMPILERCHECK=content` fixed it: the next run hit 16.6% (arm64),
  17.7% (combined) and 19.9% (apk), with those jobs at 2m43s, 3m51s and
  6m11s (from 3m46s, 5m17s and 10m23s). The caches were still filling
  (0.1-0.2 GiB of their 2 GB), so later runs should hit more.
- The Ares lane keeps no ccache in the public workflow; the private Ares
  workflow with a private ccache is in `packaging/private/ares-private.yml`.

## Batch 1 receipts (2026-12-18)

CI-verified at these commits (all four jobs green unless noted):

- `1cc019c` (run 50102483293): crit immunity, laser thickness and single
  colour through the shared Ares laser seam (row 280), burst delays,
  `RadDurationMultiple`, EBolt arc bound and per-bolt lifetime (shared rows
  195/200), ExtraWarheads.
- `140aeb2` (run 50105727947): OmniFire.TurnToTarget after `Can_Fire`.
- `00c9b99` (run 50235506082): the EBolt strand-colour draw, owning Ares
  row 199 at the three `FUN_004C1E70` lines (`YR_Ext_EBolt_Draw`: Ares's
  `ebolt_draw_arcs` first, else our side table - disabled strands
  skipped, named colours as hicolor pixels, the engine's palette index
  otherwise).
- `c75ba83` (run 50237359212): several RadSites on one base cell (the cell's
  engine pointer is restored to a live site when one dies).
- `e00c3f8` (run 50249209571): RadSite owner/invoker attribution, radiation
  state in the save stream (site type + per-cell levels by stable id), and
  the damage entries keeping their site key. Two earlier runs failed on
  diagnosed causes, both fixed: `50238575077` (`Payback` is private to
  `BulletClass`, so `Detonate` passes it out; old save-test API) and
  `50248378807` (the damage path rebuilt contributions without the site).
- 17 Ares rows are owned by 13 shared seams (`yr/ext_overlap.json`).
- Still open: the `RadSiteWarhead.Detonate` flags, Batches 2-4, and the
  final Phobos + Ares+Phobos APK/SHA-256 verification at the candidate
  SHA.

## Batch 2 receipts (2026-12-18)

- `2f1f19e` (run 50252721090, all four jobs green): LaserTrail first cut -
  `[LaserTrailTypes]` registry, `LaserTrail.Types` from ArtINI at techno
  init, per-techno trail history updated in the existing AI seam, and the
  draw seam in `TechnoClass::Draw_Pre_Render` (no Ares row there). One-pixel
  lines in type/house colour; Thickness, SegmentLength, Beam/Bolt shapes,
  FLH/turret, CloakVisible/DropPodOnly and persistence are not ported. No
  gameplay validation.
- `38ae74b` (run 50255548528, all four jobs green): AttachEffect `Animation=`
  through the host pending-anim bridge - the host reconciles the effect
  stack's anim names after each update and the glue creates/deletes the
  attached `AnimClass` objects. `CumulativeAnimations` and the idle/damaged
  variants are not ported; anims are not saved. No gameplay validation.
- `851c06d`/`61e9853` (shield HitAnim/BreakAnim and the shield pip bar): the
  code lanes were green in run `50257804916` (`arm64`, `combined`,
  `ares-phobos` all succeeded); its `apk` job was cancelled by the CI
  concurrency policy when the newer push superseded it, so the full receipt
  (including the APK) is run `50259348433` at `61e9853`. Recorded as
  CI-verified only once that run reports.
- `50259348433` (`61e9853`) failed to compile: `LogicalSurface` and
  `NormalDrawer` were not declared in `yr_ext_engine.cpp`. Fixed by including
  `_surface.h` and `_convert.h` in the next batch, which also adds the
  AnimType `XDrawOffset` extension (its read seam owns Ares rows 117 and 277
  in `src/animtype.cpp`, pinned in `yr/ext_overlap.json`: 19 rows, 14 seams).
- `50261153247` (`e17bcf5`) failed to compile: `Draw_Shape` is declared in
  `draw.h`, not `draw.hh`.
- `36410aa` (run 50262510620, all four jobs green): the shield pip bar,
  AnimType `XDrawOffset` and AttachEffect `CumulativeAnimations`, with both
  include fixes. This supersedes the two failed runs above.
- `adcff14` (run 50302571407, all four jobs green): the class-C converter,
  the YRpp shim survey and the `DiscardOn` bridge (the engine snapshot read
  in the AI seam; health/range/harvesting/sequence deferred). The preflight
  now guards the survey's local-only `--check` (CI has no pinned checkout).
- `6683191` (run 50304662483, all four jobs green): the class-D ranking by
  engine function (526 functions ranked, 119 unmapped sites).
- `9eae99a` (run 50306777689, all four jobs green): the first class-D
  families, AircraftType CurleyShuffle (one fixup for the four attack reads)
  and ChargeTurret.Delays (two anchors), both with host tests and
  NDK-verified generated units.
- `0a2c739` (run 50273752897, all four jobs green): the TEvent persistable
  seam at `TEventClass::Is_To_Flag_As_Tripped`, owning Ares row 609
  (`yr/ext_overlap.json`: 20 rows, 15 seams). A Phobos extended event is
  persisted, else Ares answers under `RA2_HAVE_ARES`, else the engine switch.
- `999805b` (the shared fast preflight `tools/preflight.py` wired into all
  three CI jobs before the Android builds) and the AI/SW wave-2 models
  (`058b8c2`) are in the next batch, awaiting CI.
- `e749563` (run 50277713753, all four jobs green): the shared preflight runs
  in every job, plus the wave-2 subsystem models (AI/SW, Weapon/Warhead/Bullet,
  Techno/AE/Shield, UI/Sidebar) and the CI-review fixes (complete preflight
  manifest, `-lz` link order, regenerated completion matrix).

## Session state (for a context compaction, 2026-12-16)

1. Goal: native Phobos/Ares mod capabilities in this RA2/YR Android port,
   batched B1-B7 (docs/MOD-PORT-ROADMAP.md, PHOBOS-PORT-PLAN.md), with real
   device validation. The Ares extension is a separate BSD-4-Clause tree,
   pinned at `2bbe99de90dd6c4c72bf6d7f5cc3baa97b51b295` (1,368 fixup rows;
   12 owned by our shared seams).
2. Branch: android-port; last pushed `ee93725` (run 50026080235, four jobs
   green). The recovery baseline before the extension waves was `48acdc1`
   (run 49815617671). Every APK is private (RA2ModernFiles); the Ares+Phobos
   APK lane is `assembleAresDebug` + `packaging/private/ares-private.yml`.
3. Phone: POCO 2412DPC0AG, Android 17, arm64 - not on the adb link at the
   last check (`adb devices` empty), so the physical campaign is the blocked
   final gate, not a code task.
4. Extension state (all pushed and CI-green unless noted): the capability
   contract, the shared seams, the mod catalog/launcher, the streaming
   importer, the extension tracker (2,099 Phobos hook sites; 2 with per-hook
   evidence; features tracked separately), AttachEffect/shields/versus models
   wired into the engine, the save/load block for that state, and the mod
   `[Renames]` resolver. Queued integrations (not yet wired): trajectory
   flight, RadSite, `[Sources]`, CSF strings, speed multiplier, shield pips.
5. Next steps: the private Ares workflow dispatch (needs RA2ModernFiles and
   its token), the queued engine integrations above, then the device
   campaign once the phone is reachable.
6. Rules: one CI run and one quiet watcher; extension state only in side
   tables or parallel registries (never new members on saved engine classes);
   Phobos is GPL and reusable, Ares/ra2yr-ares are BSD-4-Clause (never
   combined into a distributed build), YRpp is reference-only.

## Session state (2026-12-18, for a context compaction)

Verified head at this point: b600731 (run 50348315970, all four jobs green:
the true 1%/0.1% low overlay). Green runs behind it: 50345792714 at dae5bd1
(MissileSafetyAltitude), 50343664936 at fc488a0 (ApplyGravity), 50340872960 at
347eb84 (weapon gravity/AAOnly), 50337678167 at d337545
(Crater.DestroyTiberium), 50332989233 at ee770f7 - each with all four jobs
green (arm64, combined, ares-phobos, apk). Before those: 99c8d5f (run
50327538035 green), then 86531e8 (launcher Share diagnostics), 0bd1ae3 (Java
test in CI), e4a114f (the mod [Strings] fix; its first run 50331079148 failed
in the host step because mod_strings_test did not supply the Linux stubs
port_core needs - fixed in ee770f7, mirroring mod_asset_precedence_test).

Batch 2/3 receipts since the last session block:
- C1-C10 on the command rail: b99533c (the fork's wave/c1-c10-tap-assign branch,
  4b7b6b4, cherry-picked onto android-port). Group tiles no longer inject digit
  keys: they call the game's group command natively (ra2_native_control_group in
  the YR/RA2 glue), tap assigns, hold recalls, C10 is distinct, and the Ctrl/key
  timing dependency is gone. Host rail test, preflight with the Ares fixups and
  the yr_app_hooks glue object green; run 51352658661 green; installed on the
  phone as RA2Native-phobos-b99533c1209f.apk.
- Android folder-import crash (the B13 device diagnostics: UnsatisfiedLinkError
  for RA2Activity.nativeFolderChosen): ef8324f. The combined engine's
  localization pass (llvm-objcopy -G) made the JNI entry point local, so the APK
  strip removed it from libmain.so (the library SDLActivity loads); libra2.so
  had it but Java never loads that. Kept global in the yr engine object only
  (both engines carry the host, so both would be a duplicate symbol), with an
  llvm-nm guard in the apk job. Run 51296086987 green; a device run is the
  final confirmation.
- AttackMove.IgnoreWeaponCheck at TechnoTypeClass::CanAttackMove (class D,
  function-head hook): e55c6cc. With the [General] flag on, a type without a
  primary weapon may still attack-move (PreventAttackMove still decides).
  Hook 0x00711E90 host_tested. Host test (both modes), preflight with the Ares
  fixups and the techtype/glue/host NDK objects green. CI run in flight.
- Units_RepairRate at BuildingClass::Do_MISSION_REPAIR (class D): c19138a.
  The building type overrides the rules URepairRate the repair stage counts
  against; the two identical IRepairRate lines stay untouched (ambiguous
  mapping). Hook 0x0044BD38 host_tested. Host test (both modes), preflight
  with the Ares fixups and the building NDK object green. CI run in flight.
- FactoryPlant.MaxCount at HouseClass::CalculateCostMultipliers (class D,
  function-head hook): 3a71e87. The engine's product of the plants' cost
  bonuses, but a building type counts at most its MaxCount (-1 uncapped);
  the counting is host-side and the loop is glue. The decomp names the type id
  HeapID (YRpp's ArrayIndex), caught by the unit compile. Hook 0x0050BF60
  host_tested. Host test (both modes), preflight with the Ares fixups and the
  house/glue/host NDK objects green. CI run in flight.
- UseDisguiseMovementSpeed at TechnoClass::Get_Max_Speed (class D,
  function-head hook): 5030b1b. A disguised unit takes its disguise type's
  MaxSpeed when the type or [General] enables it; an RTTI switch decides
  whether the disguise is a techno type. Hook 0x0070EFE0 host_tested. Host
  test (both modes), preflight with the Ares fixups and the techno/glue/host
  NDK objects green. CI run in flight.
- Passable TerrainTypes at CellClass::Recalc_Passability: 227a9e1, run
  50530528324 green (the cell ends PASSABLE_LAND for a passable occupier).
- Terrain IsPassable at TerrainClass::Set_Occupy_Bit (class D, function-head
  hook): e644e62. Passable terrain sets no occupy bits: the type IsPassable,
  else [General] Terrain.IsPassable / Tibtree.IsPassable. The decomp calls the
  field IsTiberiumSpawn (YRpp's SpawnsTiberium), caught by the unit compile.
  Hook 0x0071C110 host_tested. Host test (both modes), preflight with the Ares
  fixups and the terrain/glue/host NDK objects green. CI run in flight.
- Layer.UseObjectLayer at AnimClass::In_Which_Layer (class D): 9316b5d. An
  owned anim takes the owner object's layer (or the type's) when the key is
  set, else the engine's ground layer. Hook 0x00424CB0 host_tested. Host test
  (both modes), preflight with the Ares fixups and the anim/glue/host NDK
  objects green. CI run in flight.
- ConsideredVehicle at BuildingTypeClass::IsVehicle (class D, function-head
  hook): 8bed547. The type overrides the engine's answer; the mass-select hook
  Ares places at the same address stays Ares's. Hook 0x00465D40 host_tested.
  Host test (both modes), preflight with the Ares fixups and the
  builtype/glue/host NDK objects green. CI run in flight.
- BuildingOccupyROFMult / BuildingBunkerROFMult at TechnoClass::Rearm_Delay
  (class D, two hooks): 62c1c19. The building type (the occupied one, or the
  bunker) overrides the rules ROF multiplier through the generic INI table.
  Hooks 0x006FD183/0x006FD1C7 host_tested. Host test (both modes), preflight
  with the Ares fixups, and the techno/glue/host NDK objects green. CI run in
  flight.
- DefaultMirageDisguises at UnitClass::UpdateDisguise (class D): 002bdf0. The
  unit type's list replaces the rules list; names resolve through
  TerrainTypeClass::From_Name + TerrainTypes, and the engine lines run
  unchanged when the type has none. Two compile rounds fixed the type accessor
  (Class, not this/Type). Hook 0x00746A30 host_tested. Host test (both modes),
  preflight with the Ares fixups and the unit/glue/host NDK objects green.
  CI run in flight.
- DrainMoneyAmount / DrainMoneyFrameDelay at TechnoClass::AI (class D, two
  hooks): bdc396e. The draining techno's type overrides the rules values,
  read from the generic INI table (no new seam). Hook 0x006FA167 host_tested.
  Host test (both modes), preflight with the Ares fixups and the
  techno/glue NDK objects green. The bridge takes a const TechnoTypeClass
  (Techno_Type_Class() is const). CI run in flight.
- FixRepairStepCost at TechnoTypeClass::Repair_Cost (class D, one hook): 71e9c60.
  A [General] flag (off by default) keeps the intermediate division in floating
  point; the math is a pure helper (yr_ext.hpp) tested in yr_ext_test, and the
  host flag in yr_ext_host_test. Hook 0x007120DD host_tested. preflight with
  the Ares fixups and the techtype/glue/host NDK objects green. CI run in
  flight.
- DetachedReport at AnimClass::Start (class D): ccd760e. The AnimType read seam
  caches the voice index; YR_Ext_Anim_Detached_Report plays it at the anim's
  coords when >= 0. First attempt inserted the line before an `else` and the
  unit compile caught it; moved to the function head. Host test (both modes),
  preflight --python with the Ares fixups, and the anim/animtype/yr_ext_engine/
  yr_ext_host NDK objects green; run 50351603411 green (via 458efda).
- Tiled.Interval + Tiled.AlignToCenter at AnimClass::Draw_It: e47d06e; and
  TheaterPalette at the tile anim drawer (CellClass::Recalc_Attributes): a129ee8.
  Both extend the same AnimType read seam cache; hooks 0x423654, 0x423660 and
  0x47DA74 are host_tested. Host test (both modes), preflight with the Ares
  fixups, and the anim/animtype/cell/glue/host NDK objects green; run
  50407703259 green (via 422ad71).
- HideIfNoOre.Threshold at AnimClass::AI (class D): 06515ac. The AnimType read
  seam now also dumps the whole section into the generic INI host table, so
  the threshold (and future fields) need no per-key bridge arguments. Hook
  0x423B95 host_tested. Host test (both modes), preflight with the Ares fixups,
  and the anim/animtype/glue/host NDK objects green; run 50514360535 green (the
  first attempt failed only in the arm64 NDK install, an infrastructure error;
  the failed job re-ran clean).
- ExtraShadow at AnimClass::Draw_It (class D, both shadow draws): 64c147f.
  Hook 0x423365 host_tested, read from the same generic INI table. The first
  anchor attempt used the pristine decomp text, but the earlier XDrawOffset row
  already rewrites those lines; re-anchored on the generated text. Host test
  (both modes), preflight with the Ares fixups, and the anim/glue/host NDK
  objects green; CI run in flight.
- Menu double tap + launcher label: 02c8289. A tap at the same spot up to
  900 ms after a menu click is dropped when the screen changed (the
  transition animates and a double tap is slow); the same-screen window stays
  300 ms because re-pressing one button is deliberate. The launcher's Mods
  heading reads "Mods (Experimental)". touch_gestures_test and preflight
  --host green; CI run in flight.
- MissileSafetyAltitude at BulletClass::AI (class D, one hook): 5d4a4b6. The
  bullet type's value overrides the rules altitude through
  YR_Ext_Bullet_Safety_Altitude; the field was already modeled and parsed.
  Host test (both modes), preflight --python with the Ares fixups, and the
  bullet/yr_ext_engine/yr_ext_host NDK objects green. CI run in flight.
- Bullet Gravity at the remaining engine anchors (Barrel_Pitch, Fire_At,
  In_Weapon_Range, the missile mission's speed and two pitch calls): b48e666,
  run 50343664936 green (via fc488a0). Seven class-D sites over the one
  YR_Ext_Bullet_Gravity bridge. Caught a wrong-tree mistake: rows first
  written against vendor/ra2-rebuild, but the YR units come from
  vendor/ra2-decomp; the generator flagged them and they were corrected.
- Bullet Gravity at WeaponTypeClass::Init_Max_Speed/Get_Speed + AAOnly at
  Allowed_Threats (three class-D hooks, one existing bullet bridge): 0d08533,
  run 50340872960 green (via 347eb84). The bridge takes a const
  BulletTypeClass (the engine's Bullet is const in these methods).
- Crater.DestroyTiberium at AnimClass::Middle (class D, one hook plus the
  [General] default): e476073, run 50337678167 green (via d337545). The
  AnimType read seam now caches the value, yr_ext_host.cpp resolves type ->
  [General] AnimCraterDestroyTiberium -> on, and the Middle crater branch
  gates Reduce_Tiberium(6).
- TEvent persistable seam (owns Ares row 609): 0a2c739, run 50273752897 green.
- Wave-2 subsystem models + shared preflight + matrix: e749563, run 50277713753.
- HarvesterDumpRate: 49a73dc, run 50321386777; HarvesterLoadRate: 4dfb027, run
  50323582049; both green.
- Bullet Gravity= at BulletClass::AI: 99c8d5f, run 50327538035 green.
- Ares+Phobos APK milestone delivered and read back: RA2Native-ares-phobos-
  4dfb02715ddd.apk, receipt sha256 e281dd76...ead545, matching the downloaded
  APK, run 50325783873.

D-Day 3.7 / Elaina 1.4 startup abort (from the Drive logs, fetched with
rclone): `unrecovered ra2port_mod_string reached` -> SIGABRT. Cause: Ares's
CSF glue (csf_ares.inc) calls ra2port_mod_string (mod.ini [Strings] merge) and
the port never defined it, so the link-closure trap fired. Fix e4a114f:
port_core.cpp defines the bridge over the existing [Strings] parser, the app
loads the mod's mod.ini text at mod selection, test mod_strings_test (Linux CI
only; it links port_core, which needs execinfo.h). NDK-compiled locally:
uicmnds2.cpp.o and port_core.cpp.o. A device run is still the proof.

Bulk-converter state: census docs/census.md (2,099 sites: D 1,359, F 302,
C 167, B 131, A 47, E 21 remaining); converters tools/{phobos_census,
ini_converter, ext_lifecycle_converter, function_hooks_converter,
class_d_ranking, yrpp_shim_survey}.py; generic INI table with 15 anchors;
class-D ranking docs/class-d-ranking.md; dependencies
docs/subsystems/class-d-dependencies.md; YRpp shim surveyed
(docs/subsystems/yrpp-shim.md) but blocked by the empty YRpp submodule.
gameplay_validated stays 0.

Unsupported sync logging sweep: merged `wave/unsupported-sync-logs` (064cfaf, run 50593065000 green). Marked 13 `SyncLog` hook sites unsupported with diagnostic-only impact; regenerated PHOBOS-HOOK-STATUS.md, docs/phobos-completion-matrix.{json,md}, and docs/census.md. Census: 2,099 sites, 13 unsupported, 38 host_tested, 0 gameplay_validated.

Unsupported debug logging sweep: merged `wave/unsupported-debug-logs` (3cdc158, run 50593858739 green). Marked two `Utilities/Debug.cpp` diagnostic jump sites unsupported with debug-only impact; regenerated PHOBOS-HOOK-STATUS.md, docs/phobos-completion-matrix.{json,md}, and docs/census.md. Census: 2,099 sites, 15 unsupported, 38 host_tested, 0 gameplay_validated.

Drive diagnostics follow-up: both 2026-12-20 16:12 and 16:13 captures reproduce
`unrecovered OffsetRect` after a menu tap. Added the Win32-compatible host API
and focused bounds/null test in `wave/class-f-rect-api` (ffdd4f4); CI run
50601324662 green (arm64, combined, Ares+Phobos). No Ares fixup rows added;
the Ares overlap check remains 20 external rows / 15 shared seams.

Follow-up Ares+Phobos test APK at d317b42: run 50603203498 green; private
nightly asset `RA2Native-ares-phobos-d317b42b3086.apk`, SHA256
`48f8a92d210a399cea450f5ff53a63f93618da81f8a4f7ef11e873fc3974f67a`, verified
against its downloaded receipt.

Bullet wave: `ClusterScatter.Min/Max` now feeds `BulletClass::Bullet_Explodes`
through the existing engine `Random_Pick` path (preserves RNG behavior when
extensions are off). Added bounds coverage to `yr_ext_host_test.cpp`; exact
fixup and Ares overlap checks passed. `wave/class-d-bullet-projectile`
60b994a, CI run 50604963053 green (arm64, combined, Ares+Phobos). Regenerated
the hook map, completion matrix and census: 2,099 sites, 7 integrated, 38
host_tested, 15 unsupported, 2,037 remaining, 0 gameplay_validated.

## Android diagnostics follow-up and B4 naming (2026-12-20)

- Checked the 19:22, 19:23, and 19:24 native sessions. The 19:22 D-Day run aborted on YR-to-RA2 handoff after `released for the next engine`; the stack includes `engine_teardown::finalize`. The 19:23 Rise of the East session ended in `std::bad_alloc`; no named missing API or stable callsite was reported. The 19:24 RA2 session reached the background pause and had no crash marker in its current log. None reports the prior `OffsetRect` trap.
- Added pre-call logging for each engine teardown callback and host coverage of callback observation order. The next Android trace will show the last callback started before an abort. No Phobos hook sites were emitted or masked by this runtime diagnostic (0/0); hook census unchanged.
- Wave `wave/class-f-engine-teardown` passed arm64, host regression, ASan/UBSan, combined, and Ares+Phobos CI: run 50619289670. Merged to `android-port`; current census is 2,099 sites: 7 integrated, 38 host tested, 15 unsupported, 2,037 remaining, 0 gameplay validated. No new fixup rows or collisions; existing overlap check remains 20 rows across 15 seams.
- Set the next Android candidate label to `0.1.4-android B4` / versionCode 4, following the B3 release page. This receipt records the diagnostic wave; a B4 APK will be built after android-port integration CI is green.

## ROF.RandomDelay support wave

- `wave/class-d-rof-random-delay` (`46669a0`) passed CI run `50627697145`: arm64, host regression, ASan/UBSan, combined, and Ares+Phobos. Its Ares APK job was skipped as required for wave branches.
- Integrated `WeaponType.ROF.RandomDelay` and the `CombatDamage` fallback at `TechnoClass::Rearm_Delay`, preserving the engine's ROF/house bias and inclusive RNG. Host tests cover weapon override, rules fallback, null weapon, and extension-disabled behavior.
- Hook delta: 1 emitted, 0 masked, 0 collisions. Ares overlap remains 20 rows across 15 shared seams. Census: 2,099 sites; 7 integrated, 39 host-tested, 15 unsupported, 2,036 remaining, 0 gameplay-validated. No red wave branch or new collision; 21 Class E STOP entries remain open.

## DiskLaser and EBolt support wave

- `wave/class-f-disklaser-radius` (`b2c5037`) passed current-head GitHub Actions run `50629818678`: arm64, host regression, ASan/UBSan, combined, and Ares+Phobos. An earlier run on intermediate commit `dd51e62` stopped at preflight because the generated `PHOBOS-HOOK-STATUS.md` was stale; the generated tracker commit fixed it, and the full current-head rerun passed.
- Integrated per-weapon `DiskLaser.Radius` by updating the existing `DrawCoords` table at `DiskLaserClass::AI`, preserving the 240 default. The existing shared EBolt creation seam now applies `Bolt.Duration` to `EBolt::Lifetime`; no saved-class fields or additional engine fixup were added.
- Hook delta: 1 emitted, 0 masked, 0 new Ares collisions. Ares overlap remains 20 rows across 15 shared seams. Census: 2,099 sites; 7 integrated, 40 host-tested, 15 unsupported, 2,035 remaining, 0 gameplay-validated. The 21 Class E STOP entries remain open; no unresolved fixup collision.

## Startup/menu unsupported sweep

- `wave/class-f-ui-startup` (`76bbea8`) passed arm64, combined, and Ares+Phobos CI: run 50637156088. It marks nine startup/briefing/preview hooks unsupported because their addresses map to unrelated reconstructed functions or require unverified Win32 UI contracts; no engine fixups were emitted. Hook delta: 0 emitted, 9 masked. Ares overlap remains 20 rows across 15 shared seams. Merged to `android-port`; census: 2,099 sites, 7 integrated, 40 host-tested, 24 unsupported, 2,026 remaining, 0 gameplay-validated. Class E STOP list remains 21 entries. One separate FactoryPlant cost collision with Ares row 7176 remains documented and blocked pending resolution.

## B5 candidate preparation

- Advanced the Android candidate to `0.1.4-android B5` / versionCode 5 on the integrated head after run 50638093748 passed arm64, combined, Ares+Phobos, and standard APK packaging. B5 remains pending its final-head CI and private Ares+Phobos APK receipt. The FactoryPlant restricted-cost wave remains blocked by Ares row 7176; gameplay validation stays 0.


## FactoryPlant Ares/Phobos integration

- Merged `wave/class-d-house-tech-tree` (`4e1c1ad`) after green GitHub run `50647084193` (arm64, host, ASan/UBSan, combined, Ares+Phobos).
- Routed FactoryPlant cost and refund multipliers through the shared Ares/Phobos seam; rows 1192 and 1193 are now owned by `YR_Ext_Factory_Plant_Cost_Multiplier`. No saved-class layout changes.
- Regenerated hook map, completion matrix, and census. Census: 2,099 sites, 7 integrated, 40 host-tested, 24 unsupported, 2,024 remaining, 0 gameplay-validated. Ares overlap: 22 rows across 16 seams.
- Hook delta: 2 Ares rows handled, 0 masked; no new collision. Class E STOP list remains open.


## Mod archive Sources and B6 candidate

- Merged `wave/class-d-mod-sources` (`af394eb`) after green run `50648589481` (arm64, host, ASan/UBSan, combined, Ares+Phobos). `mod.ini [Sources]` now selects ordered MIX sources in YR `MixFileClass::Offset`, with a logged normal-order fallback for archives that are not loaded.
- Hook delta: 0 Phobos hooks emitted or masked; no Ares collision. Existing Ares ownership remains 22 rows across 16 seams. Census: 2,099 sites, 7 integrated, 40 host-tested, 24 unsupported, 2,024 remaining, 0 gameplay-validated.
- Advanced the next candidate to `0.1.4-android B6` / versionCode 6 for the combined FactoryPlant and mod-resource changes. Class E STOP list remains open (21 entries); no new collision.

## Mod root reset on game launch

- Merged `wave/class-f-mod-dir-reset` (`7762983`) after green GitHub run `50658444106` (arm64, host regression, ASan/UBSan, combined, Ares+Phobos). Normal and debug launch paths now clear the previous mod directory together with the other per-mod resource state; added regression coverage for clearing it.
- Hook delta: 0 emitted, 0 masked; no new fixup rows or Ares collisions. Overlap remains 22 rows across 16 shared seams. Regenerated hook map, completion matrix, and census: 2,099 sites, 7 integrated, 40 host-tested, 24 unsupported, 2,024 remaining, 0 gameplay-validated.

## Sonic-wave polygon raster safety

- Merged `wave/class-d-sonic-clip` (`95cf450`) after green code run `50661439736` and tracker run `50663024229` (arm64, host regression, ASan/UBSan, combined, Ares+Phobos).
- `Rasterize_Polygon` now exits before span allocation/writes for fewer than three vertices or a Y-non-monotone polygon, matching the verified Phobos crash guard at `0x63F080`. Hook delta: 1 emitted, 0 masked; no new Ares collisions.
- Regenerated map, completion matrix, and census: 2,099 sites, 7 integrated, 41 host-tested, 24 unsupported, 2,023 remaining, 0 gameplay-validated. Ares overlap remains 22 rows across 16 seams. The 21 Class E STOP entries remain open.

## Sonic-wave table safety and Ares tint seam

- Merged `wave/class-d-sonic-clamp` (`1edc75f`) after green code run `50661552970` and tracker run `50662894336` (arm64, host regression, ASan/UBSan, combined, Ares+Phobos).
- `WaveClass::Set_Sonic_Pixel` now bounds its radius-table index using the pinned 300x300 array extent and clamps amplitude to 12 before its color-table lookup. Ares `Wave.Color` remains active through `YR_Ext_Wave_Sonic_Tint`; pinned rows 328 and 1010 are owned by that shared seam.
- Hook delta: 1 emitted, 0 masked; two Ares rows handled in one documented seam, with no unresolved collision. Regenerated trackers: 2,099 sites, 7 integrated, 42 host-tested, 24 unsupported, 2,022 remaining, 0 gameplay-validated; Ares overlap 24 rows across 17 seams. The 21 Class E STOP entries remain open.

## Sonic-wave wrapped clipping margin and B7 candidate

- Merged `wave/class-d-sonic-clip-margin` (`93239a5`) after green gameplay code run `50662745673` (Ares+Phobos passed after rerunning a transient NDK `Premature EOF`) and tracker run `50664997931` (arm64, host regression, ASan/UBSan, combined, Ares+Phobos).
- The eight Phobos patch sites at `0x75FD24`, `0x75FD33`, `0x75FD54`, `0x75FD78`, `0x760035`, `0x760044`, `0x760069`, and `0x76007C` now keep both wrapping-ZBuffer sonic loops three pixels inside the clip bounds. They are mapped to the pinned sonic source branches; the magnetron loops remain unchanged.
- Hook delta: 8 emitted, 0 masked; no new Ares collisions. Census: 2,099 sites, 7 integrated, 50 host-tested, 24 unsupported, 2,014 remaining, 0 gameplay-validated. Ares overlap remains 24 rows across 17 shared seams; the 21 Class E STOP entries remain open.
- Advanced the next private APK candidate to `0.1.4-android B7` / versionCode 7 after four additional integration batches since B6. Gameplay validation remains 0.

## Evidence-based STOP census and cache correction

- Revalidated the accelerated integration audit against `vendor/ra2-decomp/data/manifest.csv`, `yr/data/name_aliases.tsv`, and all 21 DamageArea hook addresses. They lie in the pinned `Explosion_Damage` body (`src/combat.cpp`); this disproves “missing engine function” but does not implement their Phobos behaviors. Census now classifies them as unresolved Class D sites and requires exact address, symbol, and source evidence before clearing an engine-function STOP.
- Added regression checks for all 21 sites, wrong-address rejection, and name-only rejection. No hook status was advanced and no fixup rows were added. Existing counts stay 2,099 sites, 7 integrated, 50 host-tested, 24 unsupported, 2,014 remaining, 0 gameplay-validated; Ares overlap remains 24 rows across 17 seams. Class E false STOP count moves 21 to 0; those 21 remain unresolved in Class D.
- Fixed the arm64 ccache lane: restored-object statistics now reset after restore, and cache snapshots save only after a successful compile. The earlier save step ran before compilation. Fast local verification: `python3 -B tools/preflight.py --python --ares-fixups .reference/ra2yr-ares/fixups.json` passed; heavy regression remains delegated to GitHub Actions.

## Parallel factory destruction cleanup and B8 candidate

- Merged `wave/class-b-production-lifecycle` (`18142c5`) after green run `50714191876` (arm64, host regression, ASan/UBSan, combined, Ares+Phobos). A destroyed BuildingClass now releases all matching pointers from all host-side house/category parallel-factory slots at the verified destructor entry `0x0043BCF0`, preventing stale slot ownership after object memory reuse.
- Added a host regression covering one factory held by multiple categories and houses, then verifying a replacement can claim every released slot. No saved-class layout changes.
- Hook delta: 0 emitted, 0 masked; one fixup row added, with no Ares collision. Regenerated map/matrix/census: 2,099 sites, 7 integrated, 50 host-tested, 24 unsupported, 2,014 remaining, 0 gameplay-validated. Ares overlap remains 24 rows across 17 seams; no STOPs/collisions were closed by this lifecycle fix.
- Advanced the candidate to `0.1.4-android B8` / versionCode 8 for the next APK. Gameplay remains unvalidated pending runtime/device scenarios.

## Custom mod filename remaps and B9 candidate

- Merged `wave/class-f-mod-renames` (`6646223`) into `android-port` as `fb6cb51` after green run `50716474684` (arm64, host regression, ASan/UBSan, combined, Ares+Phobos). The active mod's `[Renames]` table now applies to the exact `CCFileClass::Set_Name` boundary, covering engine-requested names as well as host-resolved archive paths. This supports the path for MO-style `EXPANDMD##` remaps; the real mod bootstrap and archive-entry lookup remain runtime-unverified.
- Added host regression coverage for renamed archive names, `RULESMD.INI` to `RULESMO.INI`, unchanged names, and path fallback. The adapter string lifetime is bounded to the verified synchronous `Set_Name` call. No saved-class layout changes.
- Hook delta: 0 Phobos sites emitted or masked; one exact fixup row added, no new Ares collisions. Ares overlap remains 24 rows across 17 shared seams. Census remains 2,099 sites: 7 integrated, 50 host-tested, 24 unsupported, 2,014 remaining, 0 gameplay-validated. The 21 DamageArea behaviors remain unresolved Class D work.
- Updated the historical mod-resource audit to distinguish implemented rename adapter behavior from the missing in-game fixture. Centralized DamageArea containment in the existing `phobos_map.py` manifest mapper so census classification and hook mapping share one address-resolution implementation.
- Advanced the candidate to `0.1.4-android B9` / versionCode 9. Runtime menu, skirmish, tech-tree, and Android gameplay validation remain outstanding.
- B9 standard integration CI passed as run `50718029994`. The Ares+Phobos APK passed verification/private upload as run `50719704421`; created private release page [RA2 Native B9 — Ares + Phobos](https://github.com/shietgrupe-cpu13/RA2ModernFiles/releases/tag/B9) with APK and receipt. APK SHA-256: `0dd668906e8f1699a5f60d2e786e91f14eaac4ba7b7ccf4b6dad1ddee49f027b`.

## Host MIX reader and B10 candidate

- Merged `wave/class-f-mix-reader` (`27e87db`, test corrections `7ffd30e` and `476cac3`) after green CI run `50720687546` (arm64, host regressions, ASan/UBSan, combined, Ares+Phobos). `ra2port::MixReader` now parses bounded legacy unencrypted MIX tables, performs CRC/name lookup, and rejects truncated structures and payload-out-of-range entries. The real engine archive-list precedence and encrypted MIX remain outside this seam.
- The known uppercase `RULESMD.INI` CRC, lowercase normalization, sorted table, entry lookup, corrupt offset and truncation are covered by host regression tests. No saved-class layout changes or fixup rows; Ares overlap remains 24 rows across 17 shared seams, with no new collision.
- Hook delta: 0 emitted, 0 masked. Regenerated map/matrix/census: 2,099 sites, 7 integrated, 50 host-tested, 24 unsupported, 2,014 remaining, 0 gameplay-validated. The 21 DamageArea behavior sites remain unresolved Class D work.
- Advanced the next Android candidate to `0.1.4-android B10` / versionCode 10. B9 remains the installed test build; B10 is built and ready from the private release page.
- B10 integration CI passed as run `50721785163`. The Ares+Phobos APK passed verification/private upload as run `50723430529`; created private release page [RA2 Native B10 — Ares + Phobos](https://github.com/shietgrupe-cpu13/RA2ModernFiles/releases/tag/B10) with APK and receipt. APK SHA-256: `ca21a90194a55c880d56f4cb4023b6d3fa0128071bddf1b854a61c2450c9a6a5`.

## Mod `[Strings]` engine override and B11 candidate

- Merged `wave/class-f-mod-csf` (`4ac05e0`) after green CI run `50723308977` (arm64, host regression, ASan/UBSan, combined, Ares+Phobos). `mod.ini [Strings]` now overrides labels at the verified `StringTable::LoadString` entry `0x00734E60`. Text is validated as UTF-8 and converted to stable 16-bit storage in a host side table keyed by mod-table generation; unknown labels continue through native CSF lookup.
- Host tests cover UTF-8 conversion including surrogate pairs, invalid-sequence rejection, case-insensitive lookup, bounded output, and cache generation changes. No saved-class layout changes. One native fixup row added; Ares overlap remains 24 rows across 17 shared seams, with no new collision.
- Hook delta: 0 emitted, 0 masked. Regenerated reports: 2,099 sites, 7 integrated, 50 host-tested, 24 unsupported, 2,014 remaining, 0 gameplay-validated. Loading additional CSF files from MIX archives, including MO's `EXPANDMO97.MIX` tables, remains unresolved and runtime-unverified.
- Advanced the next Android candidate to `0.1.4-android B11` / versionCode 11. B10 was installed over B9 on the connected device at the user's request; the install reports versionCode 10.

## Converter throughput audit (B11 head)

- Cached pinned YR decompilation source paths and text across Class A/B/C anchor resolution and function-region analysis, avoiding repeated file reads while preserving matching behavior. The cache change itself emitted/masked no Phobos hooks and added no native fixups.
- Fixed Class-B destructor handling to retain `~` through signature resolution. The generator now recognizes 25 exact destructor candidates but masks them because the proposed `YR_Ext_Lifecycle` host side-table bridge does not exist; no destructor fixups are emitted.
- After regeneration, all three converter `--check` commands and the required Python preflight pass. Ares overlap remains 24 rows across 17 shared seams.
- Inventory remains 2,099 sites: 7 integrated, 50 host-tested, 24 unsupported, 2,014 remaining, 0 gameplay-validated. B11 Ares+Phobos APK is installed on the connected device (versionCode 11). The 50-item gameplay batches still need to be selected by coherent subsystem and exact APIs; runtime fixture availability remains the gating evidence for gameplay qualification.
- Checked `.reference/lastowl-mod-support` at `4629c9b`: it is GPL-3.0-or-later and offers useful YR/RA2 alias/fixup data and native tooling, but no verified bulk Ares/Phobos converter; its engine-specific rows are not portable as YR fixes. No LastOwl source or data was copied.

## Correct YR hook address mapping

- Replaced Class-C and Class-D source selection through the RA2 `symbols.tsv` with `vendor/ra2-decomp/data/manifest.csv` containment, then required the exact GAMEMD marker at that function start in the manifest's exact source file. Removed the basename-only source search and name/nearest-marker fallback for these address-backed sites.
- Regenerated `yr/generated/function_hooks.json`, `yr/generated/function_hooks.md`, `docs/class-d-ranking.md`, `docs/census.md`, and the completion matrix after the YR-manifest correction. Class C now has 79 exact anchors, 241 masked inputs and 0 Ares-colliding sites (previous report: 78 anchors / 242 masked); Class D maps sites into 520 engine functions and leaves 130 sites unmapped. Mapping evidence does not claim implementation.
- No fixups or hook behaviors were added, so hook emission/masking delta is 0/0 and Ares overlap remains 24 rows / 17 seams. Fast Python preflight passed before this batch was pushed.

## BuildLimitGroup decision model

- Merged `wave/class-d-build-limit-groups` (`024b8bd`, model `04d2a78`) after green CI run `50736808207` (arm64 host and sanitizer tests, combined, Ares+Phobos). `yr_house.hpp` now models Phobos's early hard-limit and queue-removal decisions, including deploy/undeploy contributions, instead of letting a queued item bypass the earlier hard-limit path. Queue cleanup is represented as a pure decision and has focused regression coverage.
- The first run (`50736030518`) exposed stale ExtraLimit data in the test fixture; that was corrected in `024b8bd`, the focused host test passed, and the subsequent CI run passed. No fixup row was added in this model wave.
- Regenerated map, completion matrix and census after merge. Census remains 2,099 sites: 7 integrated, 50 host-tested, 24 unsupported, 2,014 remaining, 0 gameplay-validated. Hook delta: 0 emitted, 0 masked. Ares overlap remains 24 rows across 17 seams. Next: wire verified count and queue adapters at the exact `Can_Build` seam; the new model alone does not change APK gameplay.

## BuildLimitGroup runtime adapter

- Merged `wave/class-d-build-limit-runtime` (`a11455d`, including fixup-anchor corrections) after green CI run `50743644098` (arm64 host and ASan/UBSan, combined, Ares+Phobos). Four unique `HouseClass::Can_Build` type branches now call the cached BuildLimitGroup model after prerequisites and any Ares factory check.
- The adapter uses vendor owned-count counters, deploy/undeploy types, installed building upgrade slots from `PowersUp.Buildings` and legacy `PowersUpBuilding`, plus the verified factory queue and removal APIs. Unsupported counts or queue operations are masked and logged. Four fixup rows emitted; zero hook sites masked; no new Ares collisions.
- Regenerated map, completion matrix, and census: 2,099 sites, 7 integrated, 50 host-tested, 24 unsupported, 2,014 remaining, 0 gameplay-validated. Ares overlap remains 24 rows across 17 seams. This is host/CI evidence only; no licensed runtime fixture was available to validate gameplay.

## Bridge anti-air targeting fix

- Merged `wave/class-d-firing-core` (`84eac41`) after green CI run `50748001980` (arm64 with host and ASan/UBSan regressions, combined, and Ares+Phobos). Phobos's `TechnoClass_CanFire_BridgeAAFix` now bypasses bridge-coordinate rejection for an airborne target while preserving the engine's bridge checks for ground targets. The pure decision lives in the host weapon model; no saved-class layout changed.
- Added four truth-table cases to `tests/yr_weapon_test.cpp`; CI host and sanitizer suites passed. One fixup row emitted, zero sites masked. Regenerated map, completion matrix, and census: 2,099 sites, 7 integrated, 51 host-tested, 24 unsupported, 2,013 remaining, 0 gameplay-validated.
- The Ares overlap check remains 24 external rows across 17 shared seams, with no new collision. Evidence-based missing-engine STOP count remains 0; no open collision was added. This fixes one behavior and is not counted as a 50-site batch.

## FireOnce infantry sequence behavior

- Merged `wave/class-d-fireonce-sequence` (`c3bef9f`) after green CI run `50752808086` (arm64 with host and ASan/UBSan regressions, combined, and Ares+Phobos). `FireOnce.ResetSequence=no` now sets a one-shot host side-table flag when an infantry fires a FireOnce weapon. The next null-target assignment consumes the flag, clears `IsFiring`, and skips only the normal stance and DirectRocker reset block. Techno destruction and extension teardown erase pending flags; no saved-class layout changed.
- Added host regression coverage for default behavior, explicit `no`, one-shot consumption, and pointer cleanup. Two Phobos sites are newly integrated and now host-tested. The two existing `ChargeTurret.Delays` sites are also recorded as host-tested from the existing per-burst adapter tests. Hook delta: 2 emitted, 0 masked.
- Regenerated map, completion matrix, and census: 2,099 sites, 7 integrated, 55 host-tested, 24 unsupported, 2,009 remaining, 0 gameplay-validated. Ares overlap remains 24 external rows across 17 shared seams, with no new collision; evidence-based missing-engine STOP count remains 0. This wave is two new hook behaviors, below the requested 50-fix batch target.

## Ares-documented prerequisite subsystem

- Added clean-room `Prerequisite.Lists`/`List0`/`List#` evaluation in commit `73056c0`, using a host side table and verified building/upgrade ownership APIs. Regression tests cover OR-of-AND lists, List0 replacement, explicit empty lists, unknown names, and unsupported counts. This is still a narrow subsystem implementation, not full Ares compatibility and not gameplay validation.
- Added the adjacent `Prerequisite.Negative` and `Prerequisite.RequiredTheaters` behaviors in commit `fea5529`. Both checks run before vanilla `PrerequisiteOverride`, matching the official Ares documentation. CI run `50830945980` passed: ARM64 plus host and ASan/UBSan (4m38s), combined engine (7m32s), Ares+Phobos compile (5m15s), APK assembly (8m11s), whole run about 12m. This is compile and regression evidence, not gameplay validation.
- Added `Prerequisite.StolenTechs` and the paired `SpyEffect.Custom=yes` / `SpyEffect.StolenTechIndex` behavior as original code in the current batch. House bitmasks live in a host side table and extension save container v2 (v1 remains readable); no engine class layout changed. Regression tests cover index bounds, disabled/malformed inputs, infiltration awards, prerequisite checks, and save/load persistence. Full host preflight, YR generation (662 headers / 435 units), and fixup overlap validation pass. ARM64/combined/APK CI is pending; no mod gate or compatibility claim has changed.
- At that checkpoint the UI still showed `NEEDS ARES`; the B12 public profile remained Phobos-only and Mental Omega was not enabled or claimed compatible. The later compatibility-test launch change is recorded below.

## VERA20K comparison, mod test launches and command rail

- Compared VERA20K's documented partial Ares feature surface with RA2Modern and the user-provided Mental Omega 3.3.6 INI tree. VERA documents built-in startup Ares reading plus many implemented systems; RA2Modern's public APK is still Phobos-only. The local MO tree contains 52 `FactoryOwners` lines and 34 `Prerequisite.StolenTechs` lines (including `-1` disables), so this is a search signal rather than proof all 34 are active requirements. Details and provenance notes: `docs/VERA20K-MO-COMPATIBILITY-AUDIT.md`.
- Current working batch makes missing extension requirements advisory for same-game mods so they can be launched for compatibility testing. The launcher labels them `TEST: MISSING ...`, preserves the selected mod, and the native log warns unsupported behavior may fail. Invalid/unknown and wrong-game `Game=` checks remain launch blockers. This is a test path, not a support claim.
- Added an in-game bottom-right resize grip to the existing movable command rail, with 60–150% whole-rail sizing, saved position/scale, and matching launcher-editor range. Added scale clamp/drag regression cases.
- Verification before native Android CI: full host preflight passed; Python preflight with Ares fixup overlap guard passed; Java launcher catalog and diagnostics tests passed. Full Android compile and APK validation for this uncommitted batch are still pending.
