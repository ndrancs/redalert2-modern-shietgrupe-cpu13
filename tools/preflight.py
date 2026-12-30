#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fast preflight, shared by local validation and GitHub Actions.

Every check that has failed an integration wave so far is elementary and cheap:
a host test, an INI key, a missing include, an outdated API, a wrong upstream
constant. This script runs them before the expensive Android compilation:

  --python  fixup generation, Ares overlap, tracker consistency, matrix tests
  --host    every host regression test (the workflow's own commands)
  --san     the extension tests under ASan/UBSan
  --units   targeted engine compilation in an already configured build dir

The manifest below is the single source of truth for the host tests; the
workflow calls this script instead of repeating the commands. A test file with
a main() that is not in the manifest fails the check, so a new test cannot be
forgotten.

Exit code: 0 only when every requested stage passed.
"""
import argparse
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# name -> flags, extra sources, modes to build, arguments to run with.
# Mirrors the previous workflow step exactly (see docs/BATCH2-PLAN.md history).
TESTS = [
    dict(name='import_support_test'),
    dict(name='win32_rect_test', flags=['-I', 'port/include']),
    dict(name='touch_gestures_test', flags=['-I', 'platform/sdl'], sources=['platform/sdl/touch.cpp']),
    dict(name='controls_rules_test'),
    dict(name='command_rail_test', flags=['-I', 'platform/sdl'], sources=['platform/sdl/command_rail.cpp']),
    dict(name='perf_stats_test', flags=['-I', 'platform/sdl']),
    dict(name='mod_catalog_test', flags=['-I', 'platform/sdl']),
    dict(name='mod_archive_test', flags=['-I', 'platform/sdl']),
    dict(name='mod_extract_test', flags=['-I', 'platform/sdl', '-I', 'tests', '-DRA2_MODS_ZLIB=1'],
         sources=['platform/sdl/mod_extract.cpp'], libs=['-lz']),
    dict(name='mod_import_fs_test', flags=['-I', 'platform/sdl', '-I', 'tests', '-I', 'port/include', '-DRA2_MODS_ZLIB=1'],
         sources=['platform/sdl/mod_import.cpp', 'platform/sdl/mod_extract.cpp', 'port/src/mod_resources.cpp'], libs=['-lz'],
         platforms=['posix']),
    dict(name='mod_asset_precedence_test', flags=['-I', 'port/include', '-I', 'port/src'],
         sources=['port/src/port_core.cpp', 'port/src/mod_resources.cpp', 'port/src/mix_reader.cpp', 'port/src/mod_game_mode.cpp'], platforms=['posix']),
    dict(name='mod_resources_test', flags=['-I', 'port/include'], sources=['port/src/mod_resources.cpp']),
    dict(name='mix_reader_test', flags=['-I', 'port/include'], sources=['port/src/mix_reader.cpp']),
    dict(name='mod_strings_test', flags=['-I', 'port/include'],
         sources=['port/src/port_core.cpp', 'port/src/mod_resources.cpp'], platforms=['posix']),
    dict(name='capabilities_test', flags=['-I', 'platform/sdl', '-I', 'port/include'],
         modes=['', '-DRA2_CAP_PHOBOS=1', '-DRA2_CAP_PHOBOS=1 -DRA2_CAP_ARES=1']),
    dict(name='zoom_steps_test'),
    dict(name='yr_ext_test'),
    dict(name='yr_ext_registry_test'),
    dict(name='yr_ext_host_test', flags=['-I', 'port/include', '-I', 'yr/glue'],
         sources=['port/src/yr_ext_host.cpp'], runs=[[], ['off']]),
    dict(name='yr_warhead_test'),
    dict(name='yr_attacheffect_test'),
    dict(name='yr_radsite_test'),
    dict(name='yr_shield_test'),
    dict(name='yr_trajectory_test'),
    dict(name='yr_ini_inherit_test'),
    dict(name='yr_mod_ini_helpers_test'),
    dict(name='yr_mod_country_helpers_test'),
    dict(name='yr_mod_prereq_helpers_test'),
    dict(name='yr_mod_cameo_helpers_test'),
    dict(name='yr_mod_sides_helpers_test'),
    dict(name='yr_mod_combat_helpers_test'),
    dict(name='yr_mod_sw_helpers_test'),
    dict(name='yr_mod_audio_helpers_test'),
    dict(name='yr_mod_building_helpers_test'),
    dict(name='yr_mod_missile_helpers_test'),
    dict(name='yr_mod_weapons_helpers_test'),
    dict(name='mod_menu_theme_test'),
    dict(name='yr_ext_map_test'),
    dict(name='yr_ext_save_test'),
    dict(name='yr_weapon_test'),
    dict(name='yr_ebolt_test'),
    dict(name='yr_bullet_test'),
    dict(name='yr_lasertrail_test'),
    dict(name='yr_house_test'),
    dict(name='yr_swtype_test'),
    dict(name='yr_anim_test'),
    dict(name='yr_sidebar_ui_test'),
    dict(name='yr_digital_display_test'),
    dict(name='yr_tooltip_text_test'),
    dict(name='yr_aiext_test'),
    dict(name='engine_teardown_test'),
]

# The tests that are not part of this script's scope (their own runners).
EXEMPT = set()

JSON_MANIFESTS = ['phobos/hook-status.json', 'phobos/feature-status.json', 'phobos/hooks.json',
                 'ares/fixups-summary.json', 'yr/fixups.json', 'yr/ext_overlap.json',
                 'docs/phobos-completion-matrix.json']


def run(argv, cwd=ROOT, env=None):
    print('+', ' '.join(argv))
    result = subprocess.run(argv, cwd=str(cwd), env=env)
    if result.returncode != 0:
        raise SystemExit('preflight: command failed (%d): %s' % (result.returncode, ' '.join(argv)))


def python_stage(args):
    for name in JSON_MANIFESTS:
        if (ROOT / name).exists():
            json.loads((ROOT / name).read_text(encoding='utf-8'))
    with tempfile.TemporaryDirectory() as tmp:
        run([sys.executable, '-B', 'yr/tools/yr_units.py', '--out', tmp])
    run([sys.executable, '-B', 'tests/yr_fixup_checker_test.py'])
    run([sys.executable, '-B', 'tests/mod_compat_test.py'])
    run([sys.executable, '-B', 'tests/yr_fixup_linkage_test.py'])
    run([sys.executable, '-B', 'tests/link_closure_symbols_test.py'])
    if (ROOT / 'tests/yr_sdk_test.py').exists():
        run([sys.executable, '-B', 'tests/yr_sdk_test.py'])
    if (ROOT / 'tests/yr_upstream_locomotor_test.py').exists():
        run([sys.executable, '-B', 'tests/yr_upstream_locomotor_test.py'])
    if (ROOT / 'tests/mod_ares_testing_policy_test.py').exists():
        run([sys.executable, '-B', 'tests/mod_ares_testing_policy_test.py'])
    if (ROOT / 'tests/one_game_android_settings_test.py').exists():
        run([sys.executable, '-B', 'tests/one_game_android_settings_test.py'])
    if (ROOT / 'tests/android_launcher_handoff_test.py').exists():
        run([sys.executable, '-B', 'tests/android_launcher_handoff_test.py'])
    if (ROOT / 'tests/launcher_fonts_embed_test.py').exists():
        run([sys.executable, '-B', 'tests/launcher_fonts_embed_test.py'])
    ares = args.ares_fixups or os.environ.get('ARES_FIXUPS')
    if ares and Path(ares).exists():
        run([sys.executable, '-B', 'yr/tools/check_fixup_overlap.py', ares])
    else:
        print('preflight: overlap skipped (no --ares-fixups / ARES_FIXUPS path)')
    run([sys.executable, '-B', 'tools/phobos_map.py', '--check'])
    run([sys.executable, '-B', 'tests/phobos_map_test.py'])
    if (ROOT / 'tests/phobos_completion_matrix_test.py').exists():
        run([sys.executable, '-B', 'tests/phobos_completion_matrix_test.py'])
    if (ROOT / 'tests/phobos_census_test.py').exists():
        run([sys.executable, '-B', 'tests/phobos_census_test.py'])
        run([sys.executable, '-B', 'tools/phobos_census.py', '--check'])
    if (ROOT / 'tests/ini_converter_test.py').exists():
        run([sys.executable, '-B', 'tests/ini_converter_test.py'])
    if (ROOT / 'tests/ext_lifecycle_converter_test.py').exists():
        run([sys.executable, '-B', 'tests/ext_lifecycle_converter_test.py'])
    if (ROOT / 'tests/function_hooks_converter_test.py').exists():
        run([sys.executable, '-B', 'tests/function_hooks_converter_test.py'])
    if (ROOT / 'tests/yrpp_shim_survey_test.py').exists():
        run([sys.executable, '-B', 'tests/yrpp_shim_survey_test.py'])
        # The survey reads the private pinned checkout, which CI does not have:
        # the unit test is the CI gate, the --check is a local/agent gate.
        if (ROOT / '.reference/Phobos').is_dir():
            run([sys.executable, '-B', 'tools/yrpp_shim_survey.py', '--check'])
        else:
            print('preflight: YRpp shim survey --check skipped (no .reference/Phobos)')
    if (ROOT / 'tests/class_d_ranking_test.py').exists():
        run([sys.executable, '-B', 'tests/class_d_ranking_test.py'])
    if (ROOT / 'tests/mission_assertions_test.py').exists():
        run([sys.executable, '-B', 'tests/mission_assertions_test.py'])


def check_manifest():
    found = {path.stem for path in (ROOT / 'tests').glob('*_test.cpp')}
    known = {entry['name'] for entry in TESTS} | EXEMPT
    missing = sorted(found - known)
    if missing:
        raise SystemExit('preflight: test(s) not in the manifest: %s (add them or EXEMPT them)' % ', '.join(missing))


def compiler():
    return shutil.which('g++') or shutil.which('clang++')


def host_stage(args, sanitize):
    check_manifest()
    cc = compiler()
    if not cc:
        print('preflight: no C++ compiler found, host stage skipped')
        return
    extra = ['-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer'] if sanitize else []
    with tempfile.TemporaryDirectory() as tmp:
        for entry in TESTS:
            name = entry['name']
            if sanitize and not name.startswith('yr_'):
                continue
            platforms = entry.get('platforms')
            if platforms and not ((os.name == 'posix' and 'posix' in platforms) or (os.name == 'nt' and 'windows' in platforms)):
                print('preflight: %s skipped on this platform' % name)
                continue
            modes = entry.get('modes') or ['']
            for mode in modes:
                exe = Path(tmp) / (name + ('_' + str(modes.index(mode)) if len(modes) > 1 else '') + '.exe')
                argv = [cc, '-std=c++17', '-Wall', '-Wextra'] + extra + entry.get('flags', [])
                argv += shlex.split(mode)
                argv += ['-o', str(exe), 'tests/%s.cpp' % name] + entry.get('sources', []) + entry.get('libs', [])
                run(argv)
                for run_args in entry.get('runs', [[]]):
                    run([str(exe)] + run_args)


def units_stage(args):
    if not args.build_dir:
        raise SystemExit('preflight: --units needs --build-dir')
    targets = args.units_target or ['yr_units_objs']
    run(['ninja', '-C', args.build_dir] + targets)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--python', action='store_true', help='fixups, overlap, tracker and matrix checks')
    parser.add_argument('--host', action='store_true', help='every host regression test')
    parser.add_argument('--san', action='store_true', help='extension tests under ASan/UBSan')
    parser.add_argument('--units', action='store_true', help='targeted engine compilation (needs --build-dir)')
    parser.add_argument('--build-dir', help='a configured CMake build directory')
    parser.add_argument('--units-target', action='append', help='ninja target for --units (default yr_units_objs)')
    parser.add_argument('--ares-fixups', help='the pinned Ares fixups.json for the overlap check')
    parser.add_argument('--all', action='store_true', help='--python --host')
    args = parser.parse_args()
    if args.all:
        args.python = args.host = True
    if not (args.python or args.host or args.san or args.units):
        parser.error('nothing to do: pass --python, --host, --san, --units or --all')
    if args.python:
        python_stage(args)
    if args.host:
        host_stage(args, sanitize=False)
    if args.san:
        host_stage(args, sanitize=True)
    if args.units:
        units_stage(args)
    print('preflight: ok')


if __name__ == '__main__':
    main()
