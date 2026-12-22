#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Ensure Play uses the Android profile launcher without opening SDL's second chooser."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
launcher = (ROOT / 'android/app/src/main/java/io/github/ra2native/RA2/LauncherActivity.java').read_text(encoding='utf-8')
activity = (ROOT / 'android/app/src/main/java/io/github/ra2native/RA2/RA2Activity.java').read_text(encoding='utf-8')
native = (ROOT / 'yr/combined/one_game.cpp').read_text(encoding='utf-8')
main = (ROOT / 'platform/sdl/main.cpp').read_text(encoding='utf-8')
app_mode = (ROOT / 'platform/sdl/app_mode.hpp').read_text(encoding='utf-8')
android_host = (ROOT / 'platform/android/host_android.cpp').read_text(encoding='utf-8')

assert 'intent.putExtra(RA2Activity.EXTRA_ANDROID_GAME, values.get("game"));' in launcher
assert 'EXTRA_ANDROID_GAME = "ra2_android_game"' in activity
assert 'String[] arguments = new String[] {"--game=" + game};' in activity
assert 'return super.getArguments();' in activity
assert 'launcher_env && !strcmp(launcher_env, "0")' in native
assert 'if (!strcmp(argv[i], "--game=ra2")) game = RA2_ENGINE_RA2;' in native
assert 'else if (!strcmp(argv[i], "--game=yr")) game = RA2_ENGINE_YR;' in native
assert 'setenv("RA2_NATIVE_ACTIVE_GAME", game == RA2_ENGINE_YR ? "yr" : "ra2", 1);' in native
assert 'setenv("RA2_NATIVE_PROGRESS_LOG", "1", 1);' in native
assert 'constexpr char kLauncherEventName[] = "D6E7FC97-64F9-4d28-B52C-754EDF721C6F";' in main
assert 'constexpr char kLauncherExpectedMessage[] = "UIDATA,3DDATA,MAPS";' in main
assert 'CreateMutexA(nullptr, 0, kLauncherMutexName);' in main
assert 'CreateMutexA(nullptr, 0, kLauncherProcessMutexName);' in main
assert 'CreateEventA(nullptr, 0, 0, kLauncherEventName);' in main
assert 'ra2port::set_launcher(kLauncherEventName, kLauncherExpectedMessage);' in main
assert 'inline ra2build::Game host_game()' in app_mode
assert 'getenv("RA2_NATIVE_ACTIVE_GAME")' in app_mode
assert 'game_exe = in_place + "/" + ra2build::exe_name(host_game());' in app_mode
assert 'std::string installed = find_file(dir, ra2build::exe_name(host_game()));' in app_mode
assert 'if (!hostos::import_picks_directly()) {' in app_mode
assert 'bool import_picks_directly() { return true; }' in android_host
assert 'std::string in_place_path() { return support_dir() + "/in_place"; }' in app_mode
assert 'std::string in_place = read_in_place();' in app_mode
setup_imported = app_mode.split('bool setup_imported(', 1)[1]
assert setup_imported.index('std::string in_place = read_in_place();') < setup_imported.index('std::string problem = force ?')
assert 'data_dir = in_place;' in setup_imported
resolution = main.split('The optional interface-size adjustment', 1)[1].split('fprintf(stderr, "app: usable', 1)[0]
assert '#if !defined(__ANDROID__)' in resolution and 'ra2_enh_sidebar_height(gh)' in resolution
print('android_launcher_handoff_test: ok')
