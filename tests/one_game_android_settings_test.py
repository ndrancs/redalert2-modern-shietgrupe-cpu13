#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Guard Android's one-executable settings path against desktop-branch fallthrough."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'yr/combined/one_game.cpp').read_text(encoding='utf-8')
start = source.index('std::string settings_path()')
end = source.index('\nvoid make_dir(', start)
body = source[start:end]
assert 'if (s && *s) return s;' in body
assert '#ifdef __ANDROID__' in body
assert 'return hostos::settings_dir() + "/settings";' in body
assert body.index('#ifdef __ANDROID__') < body.index('#ifdef _WIN32')
assert '#elif defined(__linux__)' in body   # (upstream unified it; Android returns above)
print('one_game_android_settings_test: ok')
