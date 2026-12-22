# SPDX-License-Identifier: GPL-3.0-or-later
"""The anchor audit must see VC6 for-init text as yr_units.py does."""
import unittest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from yr.tools.check_fixups import normalized_source


class FixupCheckerTest(unittest.TestCase):
    def test_for_initializer_is_hoisted_before_matching(self):
        source = (
            "void Add(void) {\n"
            "\tfor (int p = (int)Buttons; p < (int)(Buttons + 25); ++p) {\n"
            "\t\tUse(p);\n"
            "\t}\n"
            "}\n"
        )
        expected = (
            "void Add(void) {\n"
            "\tint p = (int)Buttons; for(; p < (int)(Buttons + 25); ++p) {\n"
            "\t\tUse(p);\n"
            "\t}\n"
            "}\n"
        )
        self.assertEqual(normalized_source(source), expected)


if __name__ == '__main__':
    unittest.main()
