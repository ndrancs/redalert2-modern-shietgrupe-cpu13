#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Unit test for tools/class_d_ranking.py (class-D hooks ranked by engine function).
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
import class_d_ranking as rank  # noqa: E402


def test_hook_addresses_use_the_pinned_yr_manifest():
    functions, starts = rank.function_hooks_converter.load_engine_functions()
    anchor = rank.function_hooks_converter.engine_function_at(0x0041AB09, functions, starts)
    assert anchor == ('vendor/ra2-decomp/src/aircraft.cpp', 'Assign_Destination')
    assert rank.function_hooks_converter.engine_function_at(0xFFFFFFFF, functions, starts) is None


def test_rank_sites_uses_the_resolver():
    sites = [(0x10, 'hook', 'TechnoClass_Mystery', 'src/Ext/Techno/Hooks.cpp', 1),
             (0x20, 'hook', 'TechnoTypeClass_ReadINI', 'src/Ext/TechnoType/Body.cpp', 1),
             (0x30, 'hook', 'TechnoClass_Other', 'src/Ext/Techno/Hooks.cpp', 1)]
    groups, unmapped = rank.rank_sites(sites, lambda address: ('src/techno.cpp', 'AI') if address != 0x30 else None)
    assert groups[('src/techno.cpp AI')] == 1
    assert unmapped == 1   # 0x30 has no anchor; the class-A site is not counted


def test_render_is_deterministic():
    import collections
    groups = collections.Counter({'src/a.cpp First': 2, 'src/b.cpp Second': 1})
    assert rank.render(groups, 3) == rank.render(groups, 3)
    assert '| `src/a.cpp First` | 2 |' in rank.render(groups, 3)
    assert 'Unmapped class-D sites' in rank.render(groups, 3)


if __name__ == '__main__':
    test_hook_addresses_use_the_pinned_yr_manifest()
    test_rank_sites_uses_the_resolver()
    test_render_is_deterministic()
    print('class D ranking: all checks passed')
