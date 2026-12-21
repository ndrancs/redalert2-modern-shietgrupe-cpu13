#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Unit test for tools/ini_converter.py (the class-A INI converter).
import sys
import tempfile
from unittest.mock import patch
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
import ini_converter as conv  # noqa: E402

SOURCE = """void First(void)
{
}

DEFINE_HOOK(0x1000, FooClass_LoadFromINI, 0x6)
{
	GET(FooClass*, pItem, ESI);
	FooExt::ExtMap.LoadFromINI(pItem, pINI);
	return 0;
}

void FooExt::LoadFromINIFile(FooClass* pThis, CCINIClass* pINI)
{
	INI_EX exINI(pINI);
	this->Armor.Read(exINI, pSection, "Armor");
	this->Speed.Read<true>(exINI, pSection, "Speed");
	this->Other.Read(exINI, pSection, "Other");
}
"""

HEADER = """class FooExt
{
	Valueable<int> Armor;
	Nullable<double> Speed;
};
"""


def test_hook_block():
    block = conv.enclosing_hook(SOURCE, 6)
    assert block is not None and 'DEFINE_HOOK' in block
    assert conv.hook_name(block) == 'FooClass_LoadFromINI'


def test_followed_bodies_reads_forwarded_function():
    block = conv.enclosing_hook(SOURCE, 6)
    bodies = conv.followed_bodies(SOURCE, block)
    reads = [m.group(3) for body in bodies for m in conv.READ.finditer(body)]
    assert reads == ['Armor', 'Speed', 'Other']


def test_field_types_from_header():
    with tempfile.TemporaryDirectory() as tmp:
        module = Path(tmp) / 'src/Ext/Foo'
        module.mkdir(parents=True)
        (module / 'Body.h').write_text(HEADER)
        original = conv.PHOBOS
        conv.PHOBOS = Path(tmp)
        try:
            types = conv.field_types('src/Ext/Foo')
        finally:
            conv.PHOBOS = original
    assert types['Armor'] == 'Valueable<int>'
    assert types['Speed'] == 'Nullable<double>'


def test_function_head():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / 'src').mkdir()
        (root / 'src' / 'x.cpp').write_text(
            '// FUNCTION: GAMEMD 0x1000\nint XClass::Do_It(int a)\n{\n\treturn a;\n}\n'
            '// FUNCTION: GAMEMD 0x1010\nXClass::~XClass(void)\n{\n}\n')
        original = conv.ROOT
        conv.ROOT = root
        try:
            head = conv.function_head('src/x.cpp', 'Do_It')
            destructor = conv.function_head('src/x.cpp', '~XClass')
        finally:
            conv.ROOT = original
    assert head == 'int XClass::Do_It(int a)\n{\n'
    assert destructor == 'XClass::~XClass(void)\n{\n'


def test_source_text_is_cached_for_converter_passes():
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / 'source.cpp'
        path.write_text('pinned source')
        conv.source_text.cache_clear()
        original = Path.read_text
        calls = []

        def counted_read(target, *args, **kwargs):
            calls.append(target)
            return original(target, *args, **kwargs)

        try:
            with patch.object(Path, 'read_text', counted_read):
                assert conv.source_text(str(path)) == 'pinned source'
                assert conv.source_text(str(path)) == 'pinned source'
        finally:
            conv.source_text.cache_clear()
    assert calls == [path]


def test_render_is_deterministic():
    results = [{'hook': 'H', 'phobos_file': 'src/X.cpp', 'line': 1,
                'anchor': {'file': 'vendor/ra2-decomp/src/x.cpp', 'function': 'Read_INI'},
                'reads': [{'field': 'F', 'key': 'K', 'declared': 'Valueable<int>', 'template': ''}],
                'masked': ['why'], 'ares_collisions': [7],
                'proposal': {'file': 'vendor/ra2-decomp/src/x.cpp', 'old': 'o', 'new': 'n'}}]
    assert conv.render(results) == conv.render(results)
    assert '| 1 | 1 | 1 | 1 | 1 | 1 |' in conv.render(results)


if __name__ == '__main__':
    test_hook_block()
    test_followed_bodies_reads_forwarded_function()
    test_field_types_from_header()
    test_function_head()
    test_source_text_is_cached_for_converter_passes()
    test_render_is_deterministic()
    print('ini converter: all checks passed')
