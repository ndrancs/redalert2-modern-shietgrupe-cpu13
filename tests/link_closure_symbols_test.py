# SPDX-License-Identifier: GPL-3.0-or-later
"""Target-aware nm symbol normalization for the native link-closure generator."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import link_closure


class NmSymbolTest(unittest.TestCase):
    def test_android_strips_host_elf_version_suffix(self):
        link_closure.ELF = True
        self.assertEqual(link_closure.nm_name('sqrtf@GLIBC_2.2.5'), 'sqrtf')
        self.assertEqual(link_closure.nm_name('memcpy@@GLIBC_2.14'), 'memcpy')

    def test_other_targets_keep_symbol_spelling(self):
        link_closure.ELF = False
        self.assertEqual(link_closure.nm_name('sqrtf@GLIBC_2.2.5'), 'sqrtf@GLIBC_2.2.5')
        self.assertEqual(link_closure.nm_name('_Z3foov'), '_Z3foov')


if __name__ == '__main__':
    unittest.main()
