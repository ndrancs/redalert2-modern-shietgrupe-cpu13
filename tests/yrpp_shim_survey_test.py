#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Unit test for tools/yrpp_shim_survey.py (the YRpp shim surface survey).
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
import yrpp_shim_survey as survey  # noqa: E402

HEADERS = {
    'techno.h': 'vendor/ra2-rebuild/include/techno.h',
    'object.h': 'vendor/ra2-rebuild/include/object.h',
    'rules.h': 'vendor/ra2-rebuild/include/rules.h',
}


def test_candidate_maps_by_normalized_name():
    assert survey.candidate('TechnoClass.h', HEADERS) == HEADERS['techno.h']
    assert survey.candidate('ObjectClass.h', HEADERS) == HEADERS['object.h']
    assert survey.candidate('RulesClass.h', HEADERS) == HEADERS['rules.h']
    assert survey.candidate('NoSuchThing.h', HEADERS) is None


def test_render_is_deterministic():
    uses = {'TechnoClass.h': {'src/a.cpp'}, 'NoSuchThing.h': {'src/b.cpp'}, 'ObjectClass.h': {'src/c.cpp'}}
    first = survey.render(uses, HEADERS)
    second = survey.render(uses, HEADERS)
    assert first == second
    assert '| 3 | 0 | 2 | 1 |' in first


if __name__ == '__main__':
    test_candidate_maps_by_normalized_name()
    test_render_is_deterministic()
    print('yrpp shim survey: all checks passed')
