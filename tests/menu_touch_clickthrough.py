#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Menu double-tap click-through (B: a second tap meant for the old menu must not press the
button now under it), through the real touch pipeline (input script tdown/tup ->
platform/sdl/host.cpp -> platform/sdl/touch.cpp -> the Win32 messages the menus take).

Two runs of the same main menu, both with the touch controls on (RA2_NATIVE_TOUCH_UI=1):

  single  one tap on Single Player, then a wait and quit.
  double  the same tap, then a second tap 400 ms later at the same point - past the
          350 ms new-dialog guard, where the second tap is a click on the new screen.

The new menu's button under that point is where Campaign / New Campaign sits (the
menus' column: tests/campaign_hover.py), so without a fix the second tap opens
another dialog. The dialogs shown (`dialog #N shown`, port/src/user32.cpp) must be
the same sequence in both runs: a double tap is one press, not two.

Without the installed game (or on the Windows build) it exits 77 (skipped); it needs
an engine binary that can run the menus.

  menu_touch_clickthrough.py --binary <ra2-native|yr-native> --data-dir <game folder>
                             [--game-exe <game.exe>] [--work <dir>] [--game ra2|yr]
"""
import argparse
import os
import re
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game_process  # noqa: E402

SKIP = 77
BAD = re.compile(r'unrecovered|\btrap\b|signal \d+|SIG(SEGV|BUS|ILL|ABRT|FPE)|crash:', re.I)
DIALOG = re.compile(r'^dialog #(\d+) shown', re.M)
# Single Player in the menus' column (game pixels), as tests/campaign_hover.py clicks it.
SINGLE = {'ra2': (829, 302), 'yr': (720, 220)}
GAME_EXE = {'ra2': 'game.exe', 'yr': 'gamemd.exe'}


def run(a, name, double):
    x, y = SINGLE[a.game]
    lines = ['s1+1500 tdown %d %d' % (x, y), 's1+1516 tup %d %d' % (x, y)]
    if double:
        # 400 ms later: outside the 350 ms guard after the new menu appears.
        lines += ['s1+1900 tdown %d %d' % (x, y), 's1+1916 tup %d %d' % (x, y)]
    lines.append('s1+6000 quit')
    work = os.path.join(a.work, name)
    os.makedirs(os.path.join(work, 'w'), exist_ok=True)
    script = os.path.join(work, 'input.script')
    with open(script, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    env = game_process.game_env()
    for k in ('RA2_NATIVE_ENHANCEMENTS', 'RA2_NATIVE_TRAP_CONTINUE', 'RA2_NATIVE_WIDESCREEN'):
        env.pop(k, None)
    env.update(RA2_NATIVE_MOVIE_SKIP='1', RA2_NATIVE_IGNORE_FOCUS='1', RA2_NATIVE_CRASH_TRACE='1',
               RA2_NATIVE_TOUCH_UI='1', RA2_NATIVE_INPUT_LOG='5')
    if a.game == 'ra2':
        env['RA2_GAME_EXE'] = a.game_exe or os.path.join(a.data_dir, 'game.exe')
    cmd = [a.binary, '--data-dir', a.data_dir, '--run-to=seconds', '--run-seconds=40',
           '--write-dir=' + os.path.join(work, 'w'), '--input-script=' + script, '--game-args=-noaudio -CD.']
    p = game_process.run(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                         errors='replace', timeout=120)
    with open(os.path.join(work, 'run.log'), 'w') as f:
        f.write(p.stdout)
    return p.returncode, p.stdout


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', required=True)
    ap.add_argument('--data-dir', default=os.environ.get('RA2_NATIVE_CENSUS_DATA_DIR', ''))
    ap.add_argument('--game-exe', default=os.environ.get('RA2_NATIVE_CENSUS_GAME_EXE', ''))
    ap.add_argument('--game', choices=sorted(SINGLE), default='ra2')
    ap.add_argument('--work', default='')
    a = ap.parse_args()
    name = 'native-menu-doubletap'
    if not a.data_dir or not os.path.isdir(a.data_dir) or not os.path.isfile(os.path.join(a.data_dir, GAME_EXE[a.game])):
        print('%s: skipped (set RA2_NATIVE_CENSUS_DATA_DIR and RA2_NATIVE_CENSUS_GAME_EXE)' % name)
        return SKIP
    if a.binary.lower().endswith('.exe'):
        print('%s: skipped (the Windows build: no touch host there)' % name)
        return SKIP
    a.work = a.work or tempfile.mkdtemp(prefix='ra2-doubletap-')
    problems = []
    runs = {}
    for label, double in (('single', False), ('double', True)):
        code, out = run(a, label, double)
        bad = [l for l in out.splitlines() if BAD.search(l) and not l.startswith('input-script')]
        if code != 0 or bad:
            problems.append('%s: exit %d, %d fault lines' % (label, code, len(bad)))
        runs[label] = [int(n) for n in DIALOG.findall(out)]
        print('%s: dialogs %s' % (label, runs[label]))
    if len(runs['single']) < 2:
        problems.append('the single tap did not reach a second dialog (%s): the point misses Single Player'
                        % runs['single'])
    if runs['double'] != runs['single']:
        problems.append('the double tap opened another dialog: %s, not %s' % (runs['double'], runs['single']))
    if problems:
        print('%s: FAILED (%s)' % (name, '; '.join(problems)))
        return 1
    print('%s: passed' % name)
    return 0


if __name__ == '__main__':
    sys.exit(main())
