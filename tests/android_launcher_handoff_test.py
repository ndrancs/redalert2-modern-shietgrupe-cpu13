#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Ensure Play uses the Android profile launcher without opening SDL's second chooser."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
launcher = (ROOT / 'android/app/src/main/java/io/github/ra2native/RA2/LauncherActivity.java').read_text(encoding='utf-8')
activity = (ROOT / 'android/app/src/main/java/io/github/ra2native/RA2/RA2Activity.java').read_text(encoding='utf-8')
native = (ROOT / 'yr/combined/one_game.cpp').read_text(encoding='utf-8')

assert 'intent.putExtra(RA2Activity.EXTRA_ANDROID_LAUNCHER_HANDOFF, true);' in launcher
assert 'EXTRA_ANDROID_LAUNCHER_HANDOFF = "ra2_android_launcher_handoff"' in activity
on_create = activity[activity.index('protected void onCreate(Bundle savedInstanceState)'):]
assert on_create.index('applyAndroidLauncherHandoff(this, getIntent());') < on_create.index('super.onCreate(savedInstanceState);')
assert 'Os.setenv("RA2_NATIVE_LAUNCHER", "0", true);' in activity
assert 'launcher_env && !strcmp(launcher_env, "0")' in native
print('android_launcher_handoff_test: ok')
