#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Unit test for tools/phobos_census.py (the mechanical hook census).
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
import phobos_census as census  # noqa: E402


def test_classify():
    assert census.classify((0, 'hook', 'TechnoTypeClass_ReadINI', 'src/Ext/TechnoType/Body.cpp', 1)) == 'A'
    assert census.classify((0, 'hook', 'TechnoClass_CTOR', 'src/Ext/Techno/Body.cpp', 1)) == 'B'
    assert census.classify((0, 'jump', 'Some_Function', 'src/Ext/Team/Hooks.cpp', 1)) == 'C'
    assert census.classify((0, 'hook', 'BulletClass_AI_DamageArea', 'src/Ext/Bullet/Hooks.cpp', 1)) == 'E'
    assert census.classify((0, 'hook', 'SidebarClass_Draw_It', 'src/Ext/Sidebar/Hooks.cpp', 1)) == 'F'
    assert census.classify((0, 'hook', 'TechnoClass_Mystery', 'src/Ext/Techno/Hooks.cpp', 1)) == 'D'


def test_status_resolution():
    site = (1, 'hook', 'Name', 'src/X.cpp', 2)
    assert census.site_key(site) == '0x00000001|src/X.cpp|2|hook|Name'
    status = {census.site_key(site): {'status': 'integrated'},
              '0x00000003': {'status': 'mapped'}}
    assert census.state_of(site, status) == 'integrated'
    assert census.state_of((3, 'hook', 'Other', 'src/Y.cpp', 9), status) == 'mapped'
    assert census.state_of((4, 'hook', 'None', 'src/Z.cpp', 1), status) == 'remaining'


def test_render_is_deterministic():
    sites = [(0, 'hook', 'TechnoTypeClass_ReadINI', 'src/Ext/TechnoType/Body.cpp', 1),
             (1, 'jump', 'Some_Function', 'src/Ext/Team/Hooks.cpp', 2)]
    first = census.render(census.build(sites, {}), len(sites))
    second = census.render(census.build(sites, {}), len(sites))
    assert first == second
    assert '| A | 1 | 1 |' in first
    assert '| C | 1 | 1 |' in first


if __name__ == '__main__':
    test_classify()
    test_status_resolution()
    test_render_is_deterministic()
    print('census: all checks passed')
