#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check an engine extension's fixups against yr/ext_overlap.json (PLANTOMODS M1).

The shared seams in yr/fixups.json own the ten source locations that used to be
skip_with_extension rows. yr_units.py drops the extension's duplicate rows only
when the extension's fixups.json is the pinned one; this small front end reports
the result before the full native generation, so a wrong pin fails clearly.

    python3 yr/tools/check_fixup_overlap.py <extension>/fixups.json
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import yr_units  # noqa: E402


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    path = Path(sys.argv[1])
    rows = json.loads(yr_units.OVERLAP_PATH.read_text())
    dropped = yr_units.overlap_rows([path])
    expected = sum(len(row['indices']) for row in rows['rows'])
    if len(dropped) != expected:
        raise SystemExit('check_fixup_overlap: %d rows dropped, %d expected' % (len(dropped), expected))
    # Each pinned index must actually belong to the file named for it.
    fixups = json.loads(path.read_text())['fixups']
    for row in rows['rows']:
        for index in row['indices']:
            if fixups[index]['file'] != row['file']:
                raise SystemExit('check_fixup_overlap: row %d is %s, expected %s'
                                 % (index, fixups[index]['file'], row['file']))
    print('fixup overlap: %d external row(s) owned by %d shared seam(s), pin %s'
          % (len(dropped), len(rows['rows']), rows['revision']))


if __name__ == '__main__':
    main()
