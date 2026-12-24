#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Prevent native glue from duplicating definitions now in pinned YR source."""
import json
import ast
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    fixups = json.loads((ROOT / "yr/fixups.json").read_text(encoding="utf-8"))
    appends = {row.get("append") for row in fixups["fixups"] if row.get("append")}
    assert "drive_native.inc" not in appends
    assert "ship_native.inc" not in appends

    drive = (ROOT / "vendor/ra2-decomp/src/drive.cpp").read_text(encoding="latin-1")
    ship = (ROOT / "vendor/ra2-decomp/src/ship.cpp").read_text(encoding="latin-1")
    for symbol in ("DriveLocomotionClass::Track1", "DriveLocomotionClass::RawTracks",
                   "DriveLocomotionClass::TrackControl", "DriveLocomotionClass::While_Moving"):
        assert symbol in drive, symbol
    for symbol in ("ShipLocomotionClass::Track1", "ShipLocomotionClass::RawTracks",
                   "ShipLocomotionClass::TrackControl", "ShipLocomotionClass::Draw_Matrix",
                   "ShipLocomotionClass::While_Moving"):
        assert symbol in ship, symbol

    map_source = (ROOT / "vendor/ra2-decomp/src/map.cpp").read_text(encoding="latin-1")
    map_glue = (ROOT / "yr/glue/map_zones_native.inc").read_text(encoding="latin-1")
    assert "FacingType BridgeSideFacings[]" in map_source
    assert "int LastAdjacentZone;" in map_source
    assert "BridgeSideFacings[BRIDGE_COUNT]" not in map_glue
    assert "int LastAdjacentZone;" not in map_glue

    multiplayer_source = (ROOT / "vendor/ra2-decomp/src/multiplayer.cpp").read_text(encoding="latin-1")
    multiplayer_glue = (ROOT / "yr/glue/mpgamemode_native.inc").read_text(encoding="latin-1")
    assert "return new Mode(title, tooltip, inifile, mapfilter, aiallowed, modeindex);" in multiplayer_source
    assert "multiplayer_native.inc" not in appends
    assert "vt_entry_60(void)" not in multiplayer_glue
    assert "vt_entry_64(void)" not in multiplayer_glue

    wsproto_source = (ROOT / "vendor/ra2-decomp/src/wsproto.cpp").read_text(encoding="latin-1")
    assert "void WinsockInterfaceClass::Build_Packet_CRC(WinsockBufferType *packet)" in wsproto_source
    assert "bool WinsockInterfaceClass::Passes_CRC_Check(WinsockBufferType *packet)" in wsproto_source
    assert "wsproto_native.inc" not in appends

    # The old engine had an MSTextLayout type; this pinned tree exposes
    # BinkHandle directly. Keep the obsolete compatibility file out of the
    # globbed native objects instead of accepting an undeclared ABI shim.
    yr_cmake = (ROOT / "yr/yr.cmake").read_text(encoding="utf-8")
    assert 'list(FILTER ra2_yr_glue EXCLUDE REGEX "/yr_msbink\\\\.cpp$")' in yr_cmake
    assert "class MSTextLayout" not in (ROOT / "vendor/ra2-decomp/include/msanim.h").read_text(encoding="latin-1")
    assert "elseif(ANDROID)" in yr_cmake and '"--sysroot=${CMAKE_SYSROOT}"' in yr_cmake
    assert "set(ra2_yr_alias_arg --alias-defsym)" in yr_cmake
    assert "function(ra2_yr_android_link target alias_defsym)" in yr_cmake
    assert "-Wl,--no-dependent-libraries" in yr_cmake
    assert "--section yr_init_array --only /yr_units_objs.dir/" in yr_cmake
    assert "add_library(yr-native SHARED" in yr_cmake and "set_target_properties(yr-native PROPERTIES OUTPUT_NAME yr-native)" in yr_cmake
    yr_data = (ROOT / "yr/tools/yr_data.py").read_text(encoding="utf-8")
    yr_aliases = (ROOT / "yr/tools/yr_aliases.py").read_text(encoding="utf-8")
    ast.parse(yr_data, filename="yr/tools/yr_data.py")
    ast.parse(yr_aliases, filename="yr/tools/yr_aliases.py")
    assert "'android'), default='apple'" in yr_data
    assert "linux_system_exports(a.cxx" in yr_data
    assert "'android'), default='apple'" in yr_aliases
    combined_cmake = (ROOT / "yr/combined.cmake").read_text(encoding="utf-8")
    one_port = combined_cmake.split("add_library(ra2_one_port_objs OBJECT", 1)[1].split("  target_compile_options", 1)[0]
    assert '"${CMAKE_CURRENT_SOURCE_DIR}/yr/glue"' in one_port
    assert 'ra2_yr_android_link(ra2-engine "${RB_GEN}/alias_defsym.txt")' in combined_cmake
    assert 'ra2_yr_android_link(yr-engine "${RA2_NATIVE_YR_GEN}/alias_list.txt")' in combined_cmake
    assert 'set(ra2_one_alias_ra2 "${RB_GEN}/alias_defsym.txt")' in combined_cmake
    assert '"--target=${ra2_one_android_target}" "--sysroot=${CMAKE_SYSROOT}"' in combined_cmake
    assert '"-Wl,@${CMAKE_CURRENT_BINARY_DIR}/${engine}-engine-one.filelist"' in combined_cmake
    assert '"${CMAKE_OBJCOPY}" --redefine-sym "ra2_engine_main=ra2_engine_main_${engine}"' in combined_cmake
    assert '--redefine-sym "__dso_handle=__dso_handle_${engine}_begin"' in combined_cmake
    assert 'add_library(ra2yr-one SHARED' in combined_cmake
    assert 'target_link_options(ra2yr-one PRIVATE "LINKER:--allow-multiple-definition" "LINKER:--no-dependent-libraries")' in combined_cmake
    assert 'target_link_libraries(ra2yr-one PRIVATE z log android m)' in combined_cmake
    assert 'RA2_NATIVE_ENGINE=1 ${RA2_EXT_DEFINITIONS} ${RA2_CAP_DEFINITIONS}' in combined_cmake
    assert 'target_compile_definitions(ra2yr-one PRIVATE ${RA2_CAP_DEFINITIONS})' in combined_cmake
    yr_cmake = (ROOT / "yr/yr.cmake").read_text(encoding="utf-8")
    assert 'set(RA2_CAP_DEFINITIONS RA2_CAP_PHOBOS=1)' in yr_cmake
    assert 'RA2_NATIVE_YR=1 ${RA2_EXT_DEFINITIONS} ${RA2_CAP_DEFINITIONS}' in yr_cmake
    cmake_root = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    assert 'elseif(ANDROID)\n  # Android defines __linux__ for compatibility' in cmake_root
    assert 'list(FILTER RA2_PORT_SOURCES EXCLUDE REGEX "/os_linux\\\\.cpp$")' in cmake_root
    workflow = (ROOT / ".github/workflows/android.yml").read_text(encoding="utf-8")
    restore_key = workflow.index("name: Restore protected debug signing key")
    assemble_apk = workflow.index("name: assembleDebug", restore_key)
    assert "secrets.ANDROID_DEBUG_KEYSTORE_B64" in workflow[restore_key:assemble_apk]
    assert "base64 --decode > android/app/debug.keystore" in workflow[restore_key:assemble_apk]
    assert "name: Verify APK package API and ABI" in workflow
    assert "sdkVersion:'24'" in workflow and "native-code: 'arm64-v8a'" in workflow
    assert 'COMPILE_OPTIONS "--embed-dir=' not in combined_cmake
    fonts = (ROOT / "platform/sdl/launcher_fonts.c").read_text(encoding="utf-8")
    assert '#include "launcher_fonts_data.inc"' in fonts
    assert "embed_launcher_fonts.py" in combined_cmake
    marker = (ROOT / "yr/combined/engine_marker.c").read_text(encoding="utf-8")
    assert 'DSO_NAME(ENGINE, SIDE)' in marker and 'section(".bss")' in marker and 'section(".ra2_common")' in marker
    one_game = (ROOT / "yr/combined/one_game.cpp").read_text(encoding="utf-8")
    assert 'defined(__linux__) && !defined(__ANDROID__)' in one_game
    assert '#elif defined(__linux__)\n#include <dlfcn.h>' in one_game
    assert '#elif defined(__linux__) && !RA2_NATIVE_ONE_EXECUTABLE' in one_game
    assert '#elif defined(__APPLE__)' in one_game
    assert '#elif defined(__ANDROID__)\n    return true;' in one_game
    assert '#include <mach-o/dyld.h>' in one_game   # the Apple branch (upstream's #else)
    assert 'extern void (*__start_ra2e_init[])(void), (*__stop_ra2e_init[])(void);' in one_game
    assert '__cxa_finalize(game == RA2_ENGINE_YR ? &__dso_handle_yr_begin : &__dso_handle_ra2_begin)' in one_game

    ownrdraw_source = (ROOT / "vendor/ra2-decomp/src/ownrdraw.cpp").read_text(encoding="latin-1")
    ownrdraw_glue = (ROOT / "yr/glue/ownrdraw_native.inc").read_text(encoding="latin-1")
    for symbol in ("DAT_007F5BEC", "DAT_007F5BE4"):
        assert "extern const int " + symbol in ownrdraw_source
        assert "extern const int " + symbol in ownrdraw_glue
        assert "extern int " + symbol + ";" not in ownrdraw_glue

    scenario = (ROOT / "vendor/ra2-decomp/src/scenario.cpp").read_text(encoding="latin-1")
    assert "ConvertClass * __fastcall FUN_0072B380(void);" in scenario
    progress_fixup = next(row for row in fixups["fixups"]
                          if row.get("file") == "src/scenario.cpp" and "Set_Graphic_Data(\"SPLDBR.SHP\"" in row.get("old", ""))
    assert "FUN_0072B380());" in progress_fixup["new"]
    assert "(intptr_t)FUN_0072B380" not in progress_fixup["new"]

    sidebar_fixups = [row for row in fixups["fixups"] if row.get("file") == "src/sidebar.cpp"]
    assert any(row.get("old") == "// FUNCTION: GAMEMD 0x006A5130\n" and
               "int Yr_Sidebar_X(int view_right);" in row.get("new", "") for row in sidebar_fixups)
    cache_fixup = next(row for row in sidebar_fixups if "DAT_00B0B468" in row.get("new", ""))
    for symbol in ("DAT_00B0B468", "DAT_00B0B46C", "DAT_00B0B470"):
        assert "extern void * " + symbol in cache_fixup["new"]

    unit_fixups = [row for row in fixups["fixups"] if row.get("file") == "src/unit.cpp"]
    harvester_fixups = [row for row in unit_fixups if "YR_Ext_Harvester_" in row.get("new", "")]
    assert harvester_fixups and all("Animation." not in row["new"] for row in harvester_fixups)
    uicmnds_fixup = next(row for row in fixups["fixups"]
                         if row.get("file") == "src/uicmnds.cpp" and "Select_Combatant" in row.get("old", ""))
    assert "intptr_t arg" in uicmnds_fixup["new"]
    uicmnds_glue = (ROOT / "yr/glue/uicmnds_native.inc").read_text(encoding="latin-1")
    assert "namespace Unsorted { extern int MuteSWLaunches; }" in uicmnds_glue

    auddsnd_fixup = next(row for row in fixups["fixups"] if row.get("file") == "hdr/auddsnd.h")
    assert "Reserved4[2]" not in auddsnd_fixup["new"] and "pad88[8]" not in auddsnd_fixup["new"]
    audio_fixup = next(row for row in fixups["fixups"] if row.get("file") == "src/wpaudio/audplay.cpp")
    assert "pad150[2]" not in audio_fixup["new"] and "unsigned char * frameData;" in audio_fixup["new"]

    print("YR locomotor upstream integration: all checks passed")


if __name__ == "__main__":
    main()
