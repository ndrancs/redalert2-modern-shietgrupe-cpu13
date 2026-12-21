#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Resolves an Android device log's module-relative addresses.

The app's fault handler writes addresses as ``module+0xoffset (0xabsolute)``
(platform/sdl/app_mode.hpp) and the modules' load ranges as
``ra2-native: module name start-end``. This reads such a log and runs the NDK's
llvm-symbolizer on the exact offset in the matching unstripped library
(``--libs``: the RA2Native-debug-unstripped artifact's folder), so a crash is
symbolicated with the same binary the device ran.

    python tools/android_log_symbols.py --log ra2-native.log --libs unstripped/
"""
import argparse
import re
import subprocess
from pathlib import Path

MODULE = re.compile(r'module (\S+) (0x[0-9a-f]+)-(0x[0-9a-f]+)')
RELATIVE = re.compile(r'([\w.+\-]+)\+0x([0-9a-f]+) \(0x([0-9a-f]+)\)')


def libraries(root):
    return {p.name: p for p in root.rglob('*.so')}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--log', type=Path, required=True)
    ap.add_argument('--libs', type=Path, required=True)
    ap.add_argument('--symbolizer', default='llvm-symbolizer')
    args = ap.parse_args()
    libs = libraries(args.libs)
    cache = {}

    def symbolicate(module, offset):
        key = (module, offset)
        if key in cache:
            return cache[key]
        text = ''
        lib = libs.get(module)
        if lib:
            # --no-inlines: exactly two lines per address (function, file:line), so the
            # output stays parseable whatever the symbolizer's inline information is.
            out = subprocess.run([args.symbolizer, '--obj', str(lib), '--functions=short', '--demangle',
                                  '--no-inlines', hex(offset)], capture_output=True, text=True).stdout
            lines = [l for l in out.splitlines() if l]
            if len(lines) >= 2 and lines[0] != '??':
                text = '%s at %s' % (lines[0], lines[1])
        else:
            text = '(no unstripped %s)' % module
        cache[key] = text
        return text

    for line in args.log.read_text(errors='replace').splitlines():
        resolved = []
        for match in RELATIVE.finditer(line):
            resolved.append(symbolicate(match.group(1), int(match.group(2), 16)))
        if resolved:
            print(line)
            for text in resolved:
                print('    => ' + text)
        else:
            print(line)


if __name__ == '__main__':
    main()
