#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Unit test for tools/ext_lifecycle_converter.py (the class-B lifecycle converter).
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
import ext_lifecycle_converter as conv  # noqa: E402

HOOK = """DEFINE_HOOK(0x1000, TechnoClass_CTOR, 0x5)
{
	GET(TechnoClass*, pItem, ESI);
	TechnoExt::ExtMap.Add(pItem);
	return 0;
}
"""

HOOK_FORWARDED = """DEFINE_HOOK(0x2000, AnimClass_DTOR, 0x5)
{
	GET(AnimClass*, pItem, ESI);
	AnimExt::ExtMap.Remove(pItem);
	return 0;
}
"""


def test_extmap_operations():
    operations = [(m.group(1), m.group(2)) for m in conv.EXTMAP.finditer(HOOK)]
    assert operations == [('TechnoExt', 'Add')]
    assert conv.ACTIONS['Add'] == 'create'
    assert conv.ACTIONS['Remove'] == 'destroy'
    operations = [(m.group(1), m.group(2)) for m in conv.EXTMAP.finditer(HOOK_FORWARDED)]
    assert operations == [('AnimExt', 'Remove')]


def test_engine_anchor_uses_constructor_synonyms():
    anchor = conv.engine_anchor('TechnoClass_CTOR')
    assert anchor is not None and anchor[0].endswith('techno.cpp')
    assert anchor[1] == 'TechnoClass'
    anchor = conv.engine_anchor('TechnoClass_DTOR')
    assert anchor is not None and anchor[1] == '~TechnoClass'


def test_lifecycle_bridge_must_exist_before_emitting_rows():
    assert not conv.host_lifecycle_bridge_present('')
    assert conv.host_lifecycle_bridge_present(
        'void YR_Ext_Lifecycle(void * object, int action, char const * name) { }')


def test_render_is_deterministic():
    results = [{'hook': 'H', 'phobos_file': 'src/X.cpp', 'line': 1, 'ext_class': 'XExt',
                'action': 'create', 'engine_class': 'XClass',
                'anchor': {'file': 'vendor/ra2-decomp/src/x.cpp', 'function': 'XClass'},
                'ares_collisions': [3], 'masked': ['why'],
                'proposal': {'file': 'vendor/ra2-decomp/src/x.cpp', 'old': 'o', 'new': 'n'}}]
    assert conv.render(results) == conv.render(results)
    assert '| 1 | 1 | 1 | 1 | 1 | 1 | 0 | 0 | 0 | 0 | 0 |' in conv.render(results)


if __name__ == '__main__':
    test_extmap_operations()
    test_engine_anchor_uses_constructor_synonyms()
    test_lifecycle_bridge_must_exist_before_emitting_rows()
    test_render_is_deterministic()
    print('ext lifecycle converter: all checks passed')
