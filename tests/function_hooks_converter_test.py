#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Unit test for tools/function_hooks_converter.py (the class-C function hooks).
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
import function_hooks_converter as conv  # noqa: E402

SAMPLE = """DEFINE_FUNCTION_JUMP(CALL, 0x41AB09, AircraftClass_SetArchiveTarget_Wrapper);
DEFINE_JUMP(LJMP, 0x4179E2, 0x417B44);
DEFINE_PATCH(0x4CF033, 0x8B, 0x06);
"""

DECOMP = """// FUNCTION: GAMEMD 0x0041A000
void AircraftClass::First(void)
{
}

// FUNCTION: GAMEMD 0x0041AB00
void AircraftClass::SetArchiveTarget(void)
{
}
"""


def test_macro_near_selects_by_address():
    macro, args = conv.macro_near(SAMPLE, 1, 0x41AB09)
    assert macro == 'FUNCTION_JUMP' and args[1] == '0x41AB09'
    macro, args = conv.macro_near(SAMPLE, 2, 0x4179E2)
    assert macro == 'JUMP' and args[0] == 'LJMP'
    macro, _args = conv.macro_near(SAMPLE, 1, 0xDEAD)
    assert macro is None


def test_classify_macro():
    assert conv.classify_macro('FUNCTION_JUMP', ['CALL', '0x1', 'F']) == 'entry'
    assert conv.classify_macro('JUMP', ['LJMP', '0x1', '0x2']) == 'entry'
    assert conv.classify_macro('HOOK', []) == 'return'
    assert conv.classify_macro('PATCH', []) == 'apply'
    assert conv.classify_macro('', []) is None


def test_enclosing_function_from_markers():
    with tempfile.TemporaryDirectory() as tmp:
        decomp = Path(tmp)
        (decomp / 'aircraft.cpp').write_text(DECOMP)
        original = conv.ini_converter.DECOMP
        conv.ini_converter.DECOMP = decomp
        try:
            anchor = conv.enclosing_function('src/aircraft.cpp', 0x41AB00, {})
        finally:
            conv.ini_converter.DECOMP = original
    assert anchor is not None
    assert anchor[0].endswith('aircraft.cpp') and anchor[1] == 'SetArchiveTarget'


def test_engine_function_regions_come_from_yr_manifest():
    functions, starts = conv.load_engine_functions()
    import phobos_map
    region = phobos_map.containing(functions, starts, 0x0041AB09)
    assert region is not None
    assert region[3] == 'src/aircraft.cpp'


def test_render_is_deterministic():
    results = [{'hook': 'H', 'phobos_file': 'src/X.cpp', 'line': 1, 'site_kind': 'jump',
                'macro': 'JUMP', 'macro_kind': 'entry', 'target': '0x2',
                'anchor': {'file': 'vendor/ra2-decomp/src/x.cpp', 'function': 'XClass'},
                'ares_collisions': [4], 'masked': ['why']}]
    assert conv.render(results) == conv.render(results)
    assert '| 1 | 1 | 1 | 1 | 1 | 0 | 0 | 0 |' in conv.render(results)


if __name__ == '__main__':
    test_macro_near_selects_by_address()
    test_classify_macro()
    test_enclosing_function_from_markers()
    test_engine_function_regions_come_from_yr_manifest()
    test_render_is_deterministic()
    print('function hooks converter: all checks passed')
