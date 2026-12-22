#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Guard the native mod-discovery/import/startup wiring for partial Ares testing."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
main = (ROOT / 'platform/sdl/main.cpp').read_text(encoding='utf-8')
settings = (ROOT / 'platform/sdl/mod_settings.hpp').read_text(encoding='utf-8')
ui = (ROOT / 'platform/sdl/enhancements.cpp').read_text(encoding='utf-8')

assert 'e.needs_ares = mod_needs_ares(found);' in main
assert '++lists.ares_missing;' in main
assert 'if (!pack && mods::needs_ares(staged))' not in main
assert 'needs Ares, not in this app: not added' not in main
assert 'needs Ares, which this app doesn\'t include: not loaded' not in main
assert main.count('loading for partial-compatibility testing, Ares-dependent behavior may fail') == 2
assert 'bool needs_ares = false;' in settings
assert 'mods_found.ares_missing' in ui
assert 'Loaded for testing; Ares features may fail.' in ui
assert 'Ares-dependent behavior may fail.' in ui
print('mod_ares_testing_policy_test: ok')
