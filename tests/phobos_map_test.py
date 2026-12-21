#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for tools/phobos_map.py on small synthetic inputs.

Run: python -B tests/phobos_map_test.py   (or unittest discover)
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(ROOT, 'tools', 'phobos_map.py')

# The same address twice (a hook and a runtime patch would look like this), and
# one site at another address.
SITES = [
    [0x1000, 'hook', 'A_First', 'src/Ext/A/Hooks.cpp', 10],
    [0x1000, 'apply', '', 'src/Phobos.cpp', 5],
    [0x2000, 'hook', 'B_Second', 'src/Ext/B/Hooks.cpp', 20],
]
MANIFEST = '0x1000,256,AlphaClass,src/alpha.cpp\n0x2000,80,BetaClass,src/beta.cpp\n'


class PhobosMapTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix='phobos-map-')
        self.addCleanup(shutil.rmtree, self.dir, True)
        self.write_json('phobos/hooks.json', {'phobos_revision': 'a' * 40, 'sites': SITES})
        self.write('vendor/ra2-decomp/data/manifest.csv', MANIFEST)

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

    def read(self, rel):
        with open(self.path(rel), encoding='utf-8') as f:
            return f.read()

    def run_tool(self, *args):
        return subprocess.run([sys.executable, '-B', TOOL, *args], cwd=self.dir,
                              capture_output=True, text=True, encoding='utf-8')

    def generate(self):
        result = self.run_tool()
        self.assertEqual(result.returncode, 0, result.stderr)
        return self.read('PHOBOS-HOOK-STATUS.md')

    @staticmethod
    def metric(report, label):
        match = re.search(r'^\| %s \| (\d+) \|$' % re.escape(label), report, re.M)
        if not match:
            raise AssertionError('no %r metric in the report' % label)
        return int(match.group(1))

    @staticmethod
    def hook_rows(report, address):
        return [line for line in report.splitlines() if line.startswith('| %s |' % address)]

    # ---- identity and inheritance

    def test_address_entries_apply_to_every_site_and_count_shared(self):
        self.write_json('phobos/hook-status.json', {'hooks': {
            '0x00001000': {'note': 'IDA: .rdata data pointer', 'status': 'mapped'}}})
        report = self.generate()
        self.assertEqual(self.metric(report, 'total'), 3)
        self.assertEqual(self.metric(report, 'addresses'), 2)
        self.assertEqual(self.metric(report, 'shared_addresses'), 1)
        self.assertEqual(self.metric(report, 'hooks_at_shared_addresses'), 2)
        self.assertIn('### 0x00001000 (2 sites)', report)
        rows = self.hook_rows(report, '0x00001000')
        self.assertEqual(len(rows), 2)
        for row in rows:
            self.assertIn('IDA: .rdata data pointer', row)
        # Two hook rows plus the inherited-entry line of the shared address.
        self.assertEqual(report.count('IDA: .rdata data pointer'), 3)

    def test_site_entry_overrides_status_but_keeps_the_address_note(self):
        self.write_json('phobos/hook-status.json', {'hooks': {
            '0x00001000': {'note': 'IDA: .rdata data pointer', 'status': 'mapped'},
            '0x00001000|src/Ext/A/Hooks.cpp|10|hook|A_First': {'status': 'implemented'}}})
        report = self.generate()
        self.assertEqual(self.metric(report, 'implemented'), 1)
        rows = self.hook_rows(report, '0x00001000')
        first = [row for row in rows if 'A_First' in row][0]
        second = [row for row in rows if '| apply |' in row][0]
        self.assertIn('| implemented |', first)
        self.assertIn('IDA: .rdata data pointer', first)
        self.assertIn('| mapped |', second)
        self.assertIn('IDA: .rdata data pointer', second)

    def test_legacy_status_words_are_read_as_the_new_states(self):
        self.write_json('phobos/hook-status.json', {'hooks': {
            '0x00002000': {'status': 'tested'},
            '0x00001000': {'status': 'validated'}}})
        report = self.generate()
        self.assertEqual(self.metric(report, 'host_tested'), 1)
        self.assertEqual(self.metric(report, 'gameplay_validated'), 2)
        self.assertEqual(self.metric(report, 'remaining'), 0)

    def test_unmatched_entries_stay_visible(self):
        key = '0x00009000|src/Gone/Hooks.cpp|7|hook|Gone'
        self.write_json('phobos/hook-status.json', {'hooks': {
            key: {'note': 'kept IDA finding'},
            '0x00009000': {'note': 'kept address finding'}}})
        report = self.generate()
        self.assertIn(key, report)
        self.assertIn('kept IDA finding', report)
        self.assertIn('kept address finding', report)

    # ---- validation

    def test_unknown_status_fails_clearly(self):
        self.write_json('phobos/hook-status.json', {'hooks': {'0x00001000': {'status': 'banana'}}})
        result = self.run_tool()
        self.assertEqual(result.returncode, 1)
        self.assertIn('unknown status', result.stderr)
        self.assertNotIn('Traceback', result.stderr)

    def test_unsupported_needs_a_reason_and_an_impact(self):
        self.write_json('phobos/hook-status.json', {'hooks': {
            '0x00002000': {'status': 'unsupported', 'reason': 'the engine has no such table'}}})
        result = self.run_tool()
        self.assertEqual(result.returncode, 1)
        self.assertIn('impact', result.stderr)
        self.write_json('phobos/hook-status.json', {'hooks': {
            '0x00002000': {'status': 'unsupported', 'reason': 'the engine has no such table',
                           'impact': 'mods using that key run without it'}}})
        report = self.generate()
        self.assertEqual(self.metric(report, 'unsupported'), 1)
        self.assertEqual(self.metric(report, 'remaining'), 2)
        self.assertIn('the engine has no such table', report)
        self.assertIn('mods using that key run without it', report)

    def test_bad_inventory_fails_without_a_traceback(self):
        self.write_json('phobos/hooks.json', {'sites': [[4096, 'hook']]})
        result = self.run_tool()
        self.assertEqual(result.returncode, 1)
        self.assertIn('expected [address, kind, name, file, line]', result.stderr)
        self.assertNotIn('Traceback', result.stderr)

    def test_inventory_and_feature_pin_must_agree(self):
        self.write_json('phobos/feature-status.json', {
            'phobos_revision': 'b' * 40, 'features': []})
        result = self.run_tool()
        self.assertEqual(result.returncode, 1)
        self.assertIn('Phobos pin differs', result.stderr)

    def test_feature_unknown_status_fails(self):
        self.write_json('phobos/feature-status.json', {'features': [
            {'layer': 'phobos', 'name': 'X', 'status': 'banana', 'modules': []}]})
        result = self.run_tool()
        self.assertEqual(result.returncode, 1)
        self.assertIn('unknown status', result.stderr)

    def test_unsupported_feature_needs_an_impact(self):
        self.write_json('phobos/feature-status.json', {'features': [
            {'layer': 'phobos', 'name': 'X', 'status': 'unsupported', 'reason': 'impossible'}]})
        result = self.run_tool()
        self.assertEqual(result.returncode, 1)
        self.assertIn('impact', result.stderr)

    # ---- --check

    def test_check_is_fresh_after_generation_and_stale_after_an_edit(self):
        self.generate()
        result = self.run_tool('--check')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('up to date', result.stdout)
        with open(self.path('PHOBOS-HOOK-STATUS.md'), 'a', encoding='utf-8') as f:
            f.write('\n')
        result = self.run_tool('--check')
        self.assertEqual(result.returncode, 1)
        self.assertIn('stale', result.stderr)

    def test_check_fails_when_the_report_is_missing(self):
        result = self.run_tool('--check')
        self.assertEqual(result.returncode, 1)
        self.assertIn('stale', result.stderr)

    # ---- --scan

    def test_scan_writes_the_inventory_and_keeps_shared_addresses(self):
        self.write('phobos-src/src/Ext/A/Hooks.cpp',
                   'DEFINE_HOOK(0x1000, A_First, 5)\nDEFINE_HOOK(0x1000, A_Second, 6)\n')
        result = self.run_tool('--scan', '--phobos', 'phobos-src', '--inventory', 'scanned.json',
                               '--out', 'scanned.md')
        self.assertEqual(result.returncode, 0, result.stderr)
        with open(self.path('scanned.json'), encoding='utf-8') as f:
            inventory = json.load(f)
        self.assertEqual(len(inventory['sites']), 2)
        self.assertEqual(inventory['sites'][0][0], 0x1000)
        result = self.run_tool('--inventory', 'scanned.json')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.metric(self.read('PHOBOS-HOOK-STATUS.md'), 'shared_addresses'), 1)

    # ---- families and the Ares tree

    def test_complete_family_inventory_defaults_to_remaining(self):
        self.write_json('ares/families.json', {'families': [
            {'family': 'ares_combat', 'api': 3}, {'family': 'ares_misc', 'api': 1}]})
        self.write_json('phobos/feature-status.json', {'features': [
            {'layer': 'ares', 'name': 'Combat rows', 'status': 'integrated',
             'families': ['ares_combat'], 'modules': [], 'seam_owner': 'Seam'}]})
        report = self.generate()
        self.assertIn('| ares_combat | 3 | integrated | ares | Seam |', report)
        self.assertIn('| ares_misc | 1 | remaining | ares | - |', report)
        # Every Phobos family from the inventory is listed, not only the ones with a feature.
        self.assertIn('### Phobos families (3)', report)
        self.assertIn('| src/Ext/A | 1 | remaining | - | - |', report)
        self.assertIn('| src/Ext/B | 1 | remaining | - | - |', report)
        self.assertIn('| src/Phobos.cpp | 1 | remaining | - | - |', report)

    def test_ares_tree_mismatch_is_refused(self):
        self.write('ares-tree/fixups.json', json.dumps({'fixups': [
            {'file': 'src/a.cpp'}, {'file': 'src/a.cpp'}, {'file': 'src/b.cpp'}]}))
        self.write_json('ares/fixups-summary.json', {'total': 2, 'files': {'src/a.cpp': 2}})
        result = self.run_tool('--ares-tree', 'ares-tree')
        self.assertEqual(result.returncode, 1)
        self.assertIn('stale', result.stderr)

    @unittest.skipUnless(shutil.which('git'), 'git is needed for --write')
    def test_ares_tree_matches_and_can_be_written(self):
        self.write('ares-tree/fixups.json', json.dumps({'fixups': [
            {'file': 'src/a.cpp'}, {'file': 'src/a.cpp'}, {'file': 'src/b.cpp'}]}))
        subprocess.run(['git', 'init'], cwd=self.path('ares-tree'), check=True,
                       capture_output=True)
        subprocess.run(['git', '-c', 'user.email=t@example.com', '-c', 'user.name=t',
                        'commit', '--allow-empty', '-m', 'tree'], cwd=self.path('ares-tree'),
                       check=True, capture_output=True)
        self.write_json('ares/fixups-summary.json', {'total': 2, 'files': {'src/a.cpp': 2}})
        result = self.run_tool('--ares-tree', 'ares-tree', '--write')
        self.assertEqual(result.returncode, 0, result.stderr)
        summary = json.loads(self.read('ares/fixups-summary.json'))
        self.assertEqual(summary['total'], 3)
        self.assertEqual(summary['files'], {'src/a.cpp': 2, 'src/b.cpp': 1})
        self.assertTrue(summary['revision'])
        result = self.run_tool('--ares-tree', 'ares-tree')
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == '__main__':
    unittest.main(verbosity=2)
