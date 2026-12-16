#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Map every Phobos hook site onto this port's reconstructed engine, and report the
progress across the whole extension surface - Phobos and the Ares tree.

Inputs (all local, read-only):
  phobos/hooks.json            the hook sites scanned from the Phobos checkout
                               (--scan regenerates it; the generator reads it so CI
                               can check the tracker without the checkout)
  phobos/feature-status.json   the evidence matrix: our features, their status, the
                               Phobos modules they touch, our source and tests
  ares/fixups-summary.json     the pinned Ares tree's fixup rows by file and the rows
                               our seams own (--ares-tree regenerates it)
  vendor/ra2-decomp/data/manifest.csv   gamemd address, size, symbol, source file
  yr/data/globals.tsv          the YR globals by name and address
  phobos/hook-status.json      the per-hook implementation state (kept by us)

Output:
  PHOBOS-HOOK-STATUS.md        the metrics, the subsystem tables, the feature
                               matrix and the full hook table

--check compares the generated text with the committed file instead of writing it
(CI fails a batch that did not regenerate the tracker).
"""
import argparse
import bisect
import json
import os
import re
import subprocess
import sys

# Matched on the whole file text (a macro may span lines), after '//' comments are
# stripped: a commented-out hook is not a hook.
HOOK = re.compile(r'DEFINE_HOOK(?:_AGAIN)?\s*\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z0-9_]+)\s*,', re.S)
JUMP = re.compile(r'DEFINE_JUMP\s*\(\s*[A-Z]+\s*,\s*(0x[0-9A-Fa-f]+)', re.S)
PATCH = re.compile(r'DEFINE_PATCH(?:_TYPED)?\s*\(\s*(0x[0-9A-Fa-f]+)', re.S)
FUNC_JUMP = re.compile(r'DEFINE_FUNCTION_JUMP\s*\(\s*[A-Z]+\s*,\s*(0x[0-9A-Fa-f]+)', re.S)
NAKED = re.compile(r'DEFINE_NAKED_HOOK\s*\(\s*(0x[0-9A-Fa-f]+)', re.S)
DYNAMIC = re.compile(r'DEFINE_DYNAMIC_(?:PATCH|JUMP)\s*\(\s*(0x[0-9A-Fa-f]+)', re.S)
# The runtime patches: applied at load or scenario start (Patch::Apply_RAW(0x...)).
APPLY = re.compile(r'Patch::Apply_(?:RAW|LJMP|CALL6?|VTABLE|OFFSET)\s*\(\s*(0x[0-9A-Fa-f]+)', re.S)
SOURCE = ('.cpp', '.h', '.hpp', '.cxx', '.c')

# The status sidecar's states, in the order a hook passes through them. "tested"
# is a host/CI regression test; "validated" is a real gameplay run.
STATUSES = ('discovered', 'mapped', 'manual', 'implemented', 'integrated', 'tested', 'validated', 'unsupported')
# A feature's states, the same ladder (remaining: nothing of ours).
FEATURE_STATES = ('remaining', 'implemented', 'integrated', 'tested', 'validated')
# A hook is done for reporting purposes when it is at or past one of these.
CUMULATIVE = ('implemented', 'integrated', 'tested', 'validated')


def load_manifest(path):
    """The gamemd functions: a list sorted by address of (start, end, symbol, source)."""
    functions = []
    with open(path, newline='', encoding='utf-8', errors='replace') as f:
        for row in f:
            parts = row.rstrip('\n').split(',')
            if len(parts) < 4 or not parts[0].startswith('0x'):
                continue
            start = int(parts[0], 16)
            size = int(parts[1])
            functions.append((start, start + size, parts[2], parts[3]))
    functions.sort()
    return functions


def load_globals(path):
    """The YR globals: address -> name (the data a hook may touch instead of code)."""
    globals_by_address = {}
    if not os.path.exists(path):
        return globals_by_address
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            if not line or line.startswith('#'):
                continue
            parts = line.rstrip('\n').split('\t')
            if len(parts) >= 2 and parts[1].lower().startswith('0x'):
                globals_by_address[int(parts[1], 16)] = parts[0]
    return globals_by_address


def containing(functions, starts, address):
    """The function holding the address, or None."""
    i = bisect.bisect_right(starts, address) - 1
    if i < 0:
        return None
    start, end, symbol, source = functions[i]
    return functions[i] if start <= address < end else None


def scan(phobos_root):
    """Every hook site: address, kind, name, file, line."""
    sites = []
    for folder, folders, files in os.walk(phobos_root):
        # Only Phobos's own code: the dot folders are tooling (.git, .agents' Ares hook
        # lists, .github), not its hook sites.
        folders[:] = [d for d in folders if not d.startswith('.')]
        if os.path.basename(folder).startswith('.'):
            continue
        for name in files:
            if not name.endswith(SOURCE):
                continue
            path = os.path.join(folder, name)
            try:
                with open(path, encoding='utf-8', errors='replace') as f:
                    text = f.read()
            except OSError:
                continue
            # '//' comments out: a commented hook is not a hook (the block comments are left).
            lines = [line.split('//')[0] for line in text.split('\n')]
            text = '\n'.join(lines)
            def line_of(offset):
                return text.count('\n', 0, offset) + 1
            for pattern, kind, named in ((HOOK, 'hook', True), (JUMP, 'jump', False), (PATCH, 'patch', False),
                                         (FUNC_JUMP, 'function_jump', False), (NAKED, 'naked_hook', False),
                                         (DYNAMIC, 'dynamic', False), (APPLY, 'apply', False)):
                for match in pattern.finditer(text):
                    sites.append((int(match.group(1), 16), kind, match.group(2) if named else '', path, line_of(match.start())))
    sites.sort(key=lambda s: (s[0], s[3], s[4]))
    return sites


def inventory_path_sites(phobos_root, rows):
    return [(int(address), kind, name, os.path.join(phobos_root, rel), line)
            for address, kind, name, rel, line in rows]


def module_of(rel):
    """The Phobos subsystem a hook's file belongs to: src/Ext/<Type> and
    src/New/<Kind> by their three components (a whole extension family), any
    other source by its file (src/Misc/Hooks.BugFixes.cpp), so a big grab-bag
    file is not hidden in one bucket."""
    parts = rel.split('/')
    if len(parts) >= 3 and parts[0] == 'src' and parts[1] in ('Ext', 'New'):
        return '/'.join(parts[:3])
    if len(parts) >= 3:
        return '/'.join(parts[:3])
    return rel


def read_ares_tree(tree):
    """The pinned Ares tree's fixup rows by file (one row is one source-level hook)."""
    with open(os.path.join(tree, 'fixups.json'), encoding='utf-8') as f:
        rows = json.load(f)['fixups']
    files = {}
    for row in rows:
        name = row.get('file', '?')
        files[name] = files.get(name, 0) + 1
    return len(rows), dict(sorted(files.items()))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--phobos', default=os.path.join('.reference', 'Phobos'))
    ap.add_argument('--inventory', default=os.path.join('phobos', 'hooks.json'))
    ap.add_argument('--scan', action='store_true',
                    help='scan --phobos and rewrite --inventory instead of reading it')
    ap.add_argument('--features', default=os.path.join('phobos', 'feature-status.json'))
    ap.add_argument('--ares-summary', default=os.path.join('ares', 'fixups-summary.json'))
    ap.add_argument('--ares-tree', default='',
                    help='the pinned Ares checkout: recompute the summary and fail on a mismatch')
    ap.add_argument('--update-ares', action='store_true',
                    help='with --ares-tree, rewrite --ares-summary from the tree and the overlap pin')
    ap.add_argument('--manifest', default=os.path.join('vendor', 'ra2-decomp', 'data', 'manifest.csv'))
    ap.add_argument('--globals', default=os.path.join('yr', 'data', 'globals.tsv'))
    ap.add_argument('--status', default=os.path.join('phobos', 'hook-status.json'))
    ap.add_argument('--out', default='PHOBOS-HOOK-STATUS.md')
    ap.add_argument('--check', action='store_true',
                    help='exit 1 if --out differs from the generated text (CI)')
    a = ap.parse_args()

    # ---- the hook inventory
    rows = []
    if a.scan:
        if not os.path.isdir(a.phobos):
            print('no Phobos checkout at %s' % a.phobos, file=sys.stderr)
            return 1
        sites = scan(a.phobos)
        if a.inventory:
            with open(a.inventory, 'w', encoding='utf-8', newline='\n') as f:
                json.dump({'about': 'The hook sites scanned from the pinned Phobos checkout '
                                    '(tools/phobos_map.py --scan). Regenerate it with --scan after a '
                                    'Phobos pin change; the generator reads it so CI can check the '
                                    'tracker without the checkout.',
                           'phobos_revision': phobos_revision(a.phobos),
                           'sites': [[s[0], s[1], s[2], os.path.relpath(s[3], a.phobos).replace('\\', '/'), s[4]]
                                     for s in sites]}, f, indent=0)
    elif os.path.exists(a.inventory):
        with open(a.inventory, encoding='utf-8') as f:
            inventory = json.load(f)
        sites = inventory_path_sites(a.phobos, inventory['sites'])
    else:
        if not os.path.isdir(a.phobos):
            print('no hook inventory at %s and no Phobos checkout at %s' % (a.inventory, a.phobos),
                  file=sys.stderr)
            return 1
        sites = scan(a.phobos)

    functions = load_manifest(a.manifest)
    starts = [f[0] for f in functions]
    globals_by_address = load_globals(a.globals)
    status = {}
    if os.path.exists(a.status):
        with open(a.status, encoding='utf-8') as f:
            status = json.load(f)
    entries = status.get('hooks', {})
    features = {'features': []}
    if os.path.exists(a.features):
        with open(a.features, encoding='utf-8') as f:
            features = json.load(f)

    # ---- one row per hook
    hook_rows = []
    for address, kind, name, path, line in sites:
        function = containing(functions, starts, address)
        data_name = globals_by_address.get(address)
        check = '-'
        if function:
            start, end, symbol, source = function
            mapped = 'function'
            detail = source
            offset = address - start
            # An address in a function is not yet the right integration point: the
            # hook's own name should agree with the function it landed in.
            token = name.split('_')[0] if name else ''
            if token:
                check = 'agree' if token.lower() in symbol.lower() else 'differ'
        elif data_name:
            mapped = 'data'
            detail = 'global %s' % data_name
            offset = 0
        else:
            mapped = 'manual'
            # The function just before and after: what the address sits between.
            i = bisect.bisect_right(starts, address) - 1
            below = functions[i] if i >= 0 else None
            above = functions[i + 1] if i + 1 < len(functions) else None
            gap_lo = address - below[0] if below else -1
            gap_hi = above[0] - address if above else -1
            detail = 'between %s+%d and %s-%d' % (
                below[2] if below else '?', gap_lo, above[2] if above else '?', gap_hi)
            offset = 0
        key = '0x%08X' % address
        state = entries.get(key, {})
        if state.get('note'):
            detail = state['note']   # what we established about it (e.g. an IDA finding)
        hook_rows.append({
            'address': key, 'kind': kind, 'name': name,
            'file': os.path.relpath(path, a.phobos).replace('\\', '/'),
            'line': line, 'mapped': mapped, 'detail': detail, 'offset': offset, 'check': check,
            'status': state.get('status', 'mapped' if mapped != 'manual' else 'manual'),
            'blocker': state.get('blocker', ''),
        })

    metrics = {}
    for state in STATUSES:
        metrics[state] = sum(1 for r in hook_rows if r['status'] == state)
    metrics['total'] = len(hook_rows)
    metrics['addresses'] = len({r['address'] for r in hook_rows})
    metrics['mapped_by_tool'] = sum(1 for r in hook_rows if r['mapped'] != 'manual')
    metrics['unresolved_by_tool'] = sum(1 for r in hook_rows if r['mapped'] == 'manual')
    metrics['remaining'] = metrics['total'] - sum(metrics[s] for s in CUMULATIVE)

    agrees = sum(1 for r in hook_rows if r['check'] == 'agree')
    differs = sum(1 for r in hook_rows if r['check'] == 'differ')

    # ---- per module: the hook states and the features that touch it
    modules = {}
    for r in hook_rows:
        m = modules.setdefault(module_of(r['file']), {'total': 0, 'mapped': 0, 'manual': 0,
                                                      'states': {s: 0 for s in STATUSES}})
        m['total'] += 1
        m['mapped' if r['mapped'] != 'manual' else 'manual'] += 1
        m['states'][r['status']] += 1
    module_features = {}
    for feature in features.get('features', []):
        if feature.get('layer') != 'phobos':
            continue
        for wanted in feature.get('modules', []):
            for module in modules:
                if module == wanted or module.startswith(wanted + '/'):
                    module_features.setdefault(module, []).append(feature['status'])

    # ---- the Ares tree
    ares = None
    if os.path.exists(a.ares_summary):
        with open(a.ares_summary, encoding='utf-8') as f:
            ares = json.load(f)
    if a.ares_tree:
        if not os.path.isdir(a.ares_tree):
            print('no Ares checkout at %s' % a.ares_tree, file=sys.stderr)
            return 1
        total, files = read_ares_tree(a.ares_tree)
        if a.update_ares:
            with open(os.path.join('yr', 'ext_overlap.json'), encoding='utf-8') as f:
                overlap = json.load(f)
            owned = {}
            for group in overlap['rows']:
                owned[group['file']] = owned.get(group['file'], 0) + len(group['indices'])
            ares = {'about': ares.get('about', '') if ares else '',
                    'revision': overlap['revision'],
                    'fixups_sha256': overlap['fixups_sha256'],
                    'total': total,
                    'files': files,
                    'seam_owned': dict(sorted(owned.items()))}
            with open(a.ares_summary, 'w', encoding='utf-8', newline='\n') as f:
                json.dump(ares, f, indent=1)
                f.write('\n')
        elif ares is None or total != ares.get('total') or files != ares.get('files'):
            print('error: %s is stale: rerun with --update-ares' % a.ares_summary, file=sys.stderr)
            return 1
    if ares and features.get('ares_revision') and ares.get('revision') \
            and features['ares_revision'] != ares['revision']:
        print('error: the Ares pin differs between %s and %s' % (a.features, a.ares_summary), file=sys.stderr)
        return 1

    # ---- the report
    out = []
    def line(text=''):
        out.append(text)
    line('# Extension hook status')
    line()
    line('Generated by `tools/phobos_map.py` from `phobos/hooks.json` (the pinned Phobos checkout\'s')
    line('hook sites), `phobos/hook-status.json` (per-hook evidence), `phobos/feature-status.json`')
    line('(the feature evidence matrix) and `ares/fixups-summary.json` (the pinned Ares tree).')
    line('Rerun it after every batch; never edit this file by hand.')
    line()
    line('Phobos revision: `%s`' % phobos_revision(a.phobos, features.get('phobos_revision', '')))
    line()
    line('## Summary')
    line()
    line('| metric | hooks |')
    line('|---|---:|')
    for label in ('total', 'addresses', 'mapped_by_tool', 'unresolved_by_tool') + STATUSES + ('remaining',):
        line('| %s | %d |' % (label, metrics[label]))
    line('| name agrees with the mapped symbol | %d |' % agrees)
    line('| name differs (needs a look) | %d |' % differs)
    line()
    line('The states are mutually exclusive and sum to the total; `remaining` counts the hooks')
    line('with no implementation evidence (mapped or manual only). A mapped address is a known')
    line('location, not progress: `implemented` needs our code for that hook\'s behaviour,')
    line('`integrated` that it is wired into the generated engine, `tested` a host regression')
    line('test, and `validated` a real gameplay run. Compilation never counts past integrated.')
    line()
    line('Blocked: %d (see the blocker column)' % sum(1 for r in hook_rows if r['blocker']))
    line()
    line('## Subsystems (Phobos source modules)')
    line()
    line('| module | hooks | mapped | manual | implemented | integrated | tested | validated | unsupported | remaining | features of ours |')
    line('|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|')
    for module, m in sorted(modules.items(), key=lambda kv: (-kv[1]['total'], kv[0])):
        states = m['states']
        cumulative = sum(states[s] for s in CUMULATIVE)
        names = module_features.get(module, [])
        counts = []
        for state in FEATURE_STATES:
            n = names.count(state)
            if n:
                counts.append('%d %s' % (n, state) if state != 'remaining' else '%d remaining' % n)
        line('| %s | %d | %d | %d | %d | %d | %d | %d | %d | %d | %s |' % (
            module, m['total'], m['mapped'], m['manual'], states['implemented'], states['integrated'],
            states['tested'], states['validated'], states['unsupported'], m['total'] - cumulative,
            ', '.join(counts) if counts else '-'))
    line()
    line('## Features (evidence matrix)')
    line()
    line('| layer | feature | status | Phobos modules | our source | tests | limitations |')
    line('|---|---|---|---|---|---|---|')
    for feature in sorted(features.get('features', []), key=lambda f: (f.get('layer', ''), f.get('name', ''))):
        line('| %s | %s | %s | %s | %s | %s | %s |' % (
            feature.get('layer', '?'), feature.get('name', '?'), feature.get('status', '?'),
            ' '.join('`%s`' % x for x in feature.get('modules', [])) or '-',
            ' '.join('`%s`' % x for x in feature.get('evidence', [])) or '-',
            ' '.join('`%s`' % x for x in feature.get('tests', [])) or '-',
            feature.get('limitations', '') or '-'))
    line()
    line('A feature state is not a hook count: it says what a subsystem can do, while the hook')
    line('table above says what is known about each individual site. No feature is `validated`')
    line('until a real gameplay run proves it.')
    line()
    line('## Ares (the pinned extension tree)')
    line()
    if ares:
        seam = sum(ares.get('seam_owned', {}).values())
        line('Ares revision: `%s` (fixups.json SHA-256 `%s`)' % (ares.get('revision', '?'),
                                                                ares.get('fixups_sha256', '?')))
        line()
        line('| metric | rows |')
        line('|---|---:|')
        line('| source-level fixup rows | %d |' % ares.get('total', 0))
        line('| source files | %d |' % len(ares.get('files', {})))
        line('| rows owned by our shared seams | %d |' % seam)
        line('| remaining (not ported) | %d |' % (ares.get('total', 0) - seam))
        line()
        line('| Ares source file | rows | owned by our seams |')
        line('|---|---:|---:|')
        for name, count in sorted(ares.get('files', {}).items(), key=lambda kv: (-kv[1], kv[0])):
            line('| %s | %d | %d |' % (name, count, ares.get('seam_owned', {}).get(name, 0)))
        line()
        line('Ownership is `yr/ext_overlap.json`: one seam owns each shared row, so the Ares tree\'s')
        line('row is dropped and ours applies instead. Owning a row is integration, not test:')
        line('the Ares feature rows above carry what has actually been exercised.')
    else:
        line('No Ares summary at `%s`.' % a.ares_summary)
    line()
    line('## Hooks')
    line()
    line('| address | kind | name | phobos file:line | mapped to | offset | check | status | blocker |')
    line('|---|---|---|---|---|---:|---|---|---|')
    for r in hook_rows:
        line('| %s | %s | %s | %s:%d | %s | %d | %s | %s | %s |' % (
            r['address'], r['kind'], r['name'], r['file'], r['line'],
            r['detail'] or '-', r['offset'], r['check'], r['status'], r['blocker']))
    text = '\n'.join(out) + '\n'

    if a.check:
        try:
            with open(a.out, encoding='utf-8') as f:
                committed = f.read()
        except OSError:
            committed = None
        if committed != text:
            print('error: %s is stale: rerun tools/phobos_map.py and commit it' % a.out, file=sys.stderr)
            return 1
        print('%s is up to date' % a.out)
        return 0
    with open(a.out, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    for label in ('total', 'mapped_by_tool', 'unresolved_by_tool', 'implemented', 'integrated',
                  'tested', 'validated', 'unsupported', 'remaining'):
        print('%-16s %d' % (label, metrics[label]))
    print('%-16s %d' % ('name_agrees', agrees))
    print('%-16s %d' % ('name_differs', differs))
    print('written: %s' % a.out)
    return 0


def phobos_revision(phobos_root, recorded=''):
    """The checkout's HEAD (authoritative), else the recorded pin."""
    try:
        return subprocess.run(['git', '-C', phobos_root, 'rev-parse', 'HEAD'], capture_output=True,
                              text=True, check=True).stdout.strip()
    except Exception:
        return recorded


if __name__ == '__main__':
    sys.exit(main())
