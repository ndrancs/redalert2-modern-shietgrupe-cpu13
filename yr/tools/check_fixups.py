# SPDX-License-Identifier: GPL-3.0-or-later
# Checks every fixup's 'old' against its vendor source: it must match, and say
# how many times (a fixup replaces every occurrence).
import json
import re
from pathlib import Path

# Keep the audit's source view aligned with yr_units.py: VC6 for-init
# declarations are hoisted before anchors are applied. Without this, an anchor
# such as "int p = ...; for(; ..." is falsely reported missing even though the
# YR generator applies it successfully to "for (int p = ...; ...".
FOR_INIT = re.compile(r'([;{}](?:[ \t]*(?://[^\n]*)?\n)*[ \t]*)for[ \t]*\([ \t]*'
                      r'((?:const[ \t]+)?(?:unsigned[ \t]+|signed[ \t]+)?[A-Za-z_][\w:]*(?:<[^;()]*?>)?[ \t*&]+'
                      r'[A-Za-z_]\w*[ \t]*=[^;()]*(?:\([^;()]*\)[^;()]*)*);')


def normalized_source(text):
    return FOR_INIT.sub(lambda match: '%s%s; for(;' % (match.group(1), match.group(2)), text)


def main():
    fixups = json.loads(Path('yr/fixups.json').read_text(encoding='utf-8'))['fixups']
    texts = {}
    for r in fixups:
        if 'old' not in r or 'append' in r:
            continue
        path = r['file']
        if path == '*':
            continue
        if path.startswith('hdr/'):
            path = 'vendor/ra2-decomp/include/' + path[4:]
        else:
            path = 'vendor/ra2-decomp/' + path
        if path not in texts:
            try:
                texts[path] = normalized_source(Path(path).read_text(encoding='latin-1'))
            except FileNotFoundError:
                print('skip      %s (not in vendor/ra2-decomp)' % r['file'])
                continue
        n = len(re.findall(r['old'] if r.get('regex') else re.escape(r['old']), texts[path]))
        flag = 'ok ' if n else 'MISSING'
        print('%s %2d  %s  %s' % (flag, n, r['file'], r['old'][:60].replace('\n', '\\n')))


if __name__ == '__main__':
    main()
