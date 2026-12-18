#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Unit test for tools/class_d_ranking.py (class-D hooks ranked by engine function).
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
import class_d_ranking as rank  # noqa: E402


def test_region_of():
    addresses = [0x1000, 0x2000, 0x3000]
    sources = ['src/a.cpp', 'src/b.cpp', 'src/c.cpp']
    assert rank.region_of(addresses, sources, 0x1500) == 'src/a.cpp'
    assert rank.region_of(addresses, sources, 0x2000) == 'src/b.cpp'
    assert rank.region_of(addresses, sources, 0x500) is None
    assert rank.region_of([], [], 0x1500) is None


def test_global_anchor():
    entries = [(0x1000, 'src/a.cpp', 'void AClass::First(int x)'),
               (0x2000, 'src/b.cpp', 'int BClass::Second(void)')]
    addresses = [entry[0] for entry in entries]
    assert rank.global_anchor(addresses, entries, 0x1500) == ('src/a.cpp', 'First')
    assert rank.global_anchor(addresses, entries, 0x2001) == ('src/b.cpp', 'Second')
    assert rank.global_anchor(addresses, entries, 0x500) is None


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
    test_region_of()
    test_global_anchor()
    test_rank_sites_uses_the_resolver()
    test_render_is_deterministic()
    print('class D ranking: all checks passed')
