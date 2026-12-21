#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for tools/phobos_completion_matrix.py on a small synthetic input.

Run: python -B tests/phobos_completion_matrix_test.py   (or unittest discover)
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(ROOT, 'tools', 'phobos_completion_matrix.py')
PIN = 'a' * 40

# Two Phobos families: Demo includes Base, and each has one hook and one key.
HOOKS = {'phobos_revision': PIN, 'sites': [
    [0x1000, 'hook', 'Demo_Hook', 'src/Ext/Demo/Body.cpp', 3],
    [0x2000, 'hook', 'Base_Hook', 'src/Ext/Base/Body.cpp', 2],
]}
FEATURES = {'phobos_revision': PIN, 'ares_revision': 'b' * 40, 'features': [
    {'layer': 'phobos', 'name': 'Demo feature', 'status': 'host_tested',
     'modules': ['src/Ext/Demo'], 'tests': ['tests/demo_test.cpp']},
]}
SOURCES = {
    'src/Ext/Demo/Body.h': '#include <Ext/Base/Body.h>\nValueable<int> Demo_Count;\n',
    'src/Ext/Demo/Body.cpp': 'this->Demo_Count.Read(exINI, pSection, "Demo.Count");\n'
                            'DEFINE_HOOK(0x1000, Demo_Hook, 5)\n',
    'src/Ext/Base/Body.h': 'Nullable<bool> Base_Flag;\n',
    'src/Ext/Base/Body.cpp': 'this->Base_Flag.Read(exINI, pSection, "Base.Flag");\n'
                            'DEFINE_HOOK(0x2000, Base_Hook, 5)\n',
    'src/Ext/Demo/TestDemo.cpp': '// an upstream test-named file: it exists in the tree, not in our repository\n',
}


class CompletionMatrixTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix='phobos-matrix-')
        self.addCleanup(shutil.rmtree, self.dir, True)
        self.write_json('phobos/hooks.json', HOOKS)
        self.write_json('phobos/feature-status.json', FEATURES)
        self.write_json('phobos/hook-status.json', {'hooks': {
            '0x00001000': {'status': 'implemented', 'note': 'a known site'}}})
        self.write_json('ares/families.json', {'families': [
            {'family': 'ares_combat', 'api': 2}]})
        self.write_json('ares/fixups-summary.json', {
            'revision': 'b' * 40, 'total': 0, 'files': {}})
        for rel, text in SOURCES.items():
            self.write(os.path.join('phobos-src', rel), text)
        self.write('tests/demo_test.cpp', '')

    # ---- helpers

    def path(self, rel):
        return os.path.join(self.dir, rel)

    def write(self, rel, text):
        full = self.path(rel)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)

    def write_json(self, rel, data):
        self.write(rel, json.dumps(data))

    def run_tool(self, *args):
        return subprocess.run([sys.executable, '-B', TOOL, *args], cwd=self.dir,
                              capture_output=True, text=True, encoding='utf-8')

    def args(self, *extra):
        return ('--phobos', 'phobos-src', '--inventory', 'phobos/hooks.json',
                '--features', 'phobos/feature-status.json',
                '--status', 'phobos/hook-status.json',
                '--ares-families', 'ares/families.json',
                '--ares-summary', 'ares/fixups-summary.json',
                '--out', 'out/matrix.json', '--md', 'out/matrix.md') + extra

    def generate(self, *extra):
        result = self.run_tool(*self.args(*extra))
        self.assertEqual(result.returncode, 0, result.stderr)
        with open(self.path('out/matrix.json'), encoding='utf-8') as f:
            return json.load(f)

    # ---- the matrix

    def test_matrix_covers_hooks_keys_dependencies_tests_and_status(self):
        matrix = self.generate()
        self.assertEqual(matrix['summary']['hooks'], 2)
        self.assertEqual(matrix['pins']['phobos'], PIN)
        caps = {row['id']: row for row in matrix['capabilities']}
        self.assertEqual(caps['src/Ext/Demo']['status'], 'host_tested')
        self.assertEqual(caps['src/Ext/Base']['status'], 'remaining')
        self.assertEqual(caps['src/Ext/Demo']['hooks'], 1)
        self.assertGreaterEqual(caps['src/Ext/Demo']['ini_keys'], 2)
        self.assertIn('src/Ext/Base', caps['src/Ext/Demo']['dependencies'])
        hooks = {(row['address'], row['name']): row for row in matrix['hooks']}
        self.assertEqual(hooks[('0x00001000', 'Demo_Hook')]['status'], 'implemented')
        self.assertEqual(hooks[('0x00002000', 'Base_Hook')]['status'], 'mapped')
        keys = {row['key']: row for row in matrix['ini_keys']}
        self.assertIn('Demo.Count', keys)
        self.assertIn('Demo_Count', keys)
        self.assertEqual(keys['Demo.Count']['status'], 'host_tested')
        self.assertEqual(keys['Base.Flag']['status'], 'remaining')
        tests = {row['path']: row for row in matrix['tests']}
        self.assertTrue(tests['tests/demo_test.cpp']['exists'])
        self.assertEqual(tests['tests/demo_test.cpp']['features'], ['Demo feature'])
        # An upstream row is relative to the pinned tree, not to this repository.
        self.assertTrue(tests['src/Ext/Demo/TestDemo.cpp']['exists'])
        self.assertEqual(tests['src/Ext/Demo/TestDemo.cpp']['kind'], 'upstream')
        ares = {row['id']: row for row in matrix['capabilities'] if row['layer'] == 'ares'}
        self.assertIn('ares_combat', ares)

    def test_without_the_upstream_tree_hooks_and_features_still_emit(self):
        matrix = self.generate('--phobos', 'missing-tree')
        self.assertFalse(matrix['inputs']['phobos_tree'])
        self.assertEqual(matrix['summary']['hooks'], 2)
        self.assertEqual(matrix['summary']['ini_keys'], 0)

    def test_output_is_deterministic(self):
        self.generate()
        with open(self.path('out/matrix.json'), 'rb') as f:
            first = f.read()
        with open(self.path('out/matrix.md'), 'rb') as f:
            first_md = f.read()
        self.generate()
        with open(self.path('out/matrix.json'), 'rb') as f:
            self.assertEqual(f.read(), first)
        with open(self.path('out/matrix.md'), 'rb') as f:
            self.assertEqual(f.read(), first_md)

    # ---- --check

    def test_check_is_fresh_after_generation_and_stale_after_an_edit(self):
        self.generate()
        result = self.run_tool(*self.args('--check'))
        self.assertEqual(result.returncode, 0, result.stderr)
        with open(self.path('out/matrix.md'), 'a', encoding='utf-8') as f:
            f.write('\n')
        result = self.run_tool(*self.args('--check'))
        self.assertEqual(result.returncode, 1)
        self.assertIn('stale', result.stderr)


if __name__ == '__main__':
    unittest.main(verbosity=2)
