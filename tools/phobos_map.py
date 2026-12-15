#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Map every Phobos hook site onto this port's reconstructed engine, and report the
progress across the whole Phobos surface.

Inputs (all local, read-only):
  .reference/Phobos            the Phobos checkout (hook macros in its sources)
  vendor/ra2-decomp/data/manifest.csv   gamemd address, size, symbol, source file
  yr/data/globals.tsv          the YR globals by name and address
  phobos/hook-status.json      the per-hook implementation state (kept by us)

Output:
  PHOBOS-HOOK-STATUS.md        the metrics summary and the full hook table

The pipeline is reusable: rerun it after any Phobos update or any new status entry.
"""
import argparse
import bisect
import json
import os
import re
import sys

HOOK = re.compile(r'DEFINE_HOOK(?:_AGAIN)?\s*\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z0-9_]+)\s*,')
JUMP = re.compile(r'DEFINE_JUMP\s*\(\s*[A-Z]+\s*,\s*(0x[0-9A-Fa-f]+)')
PATCH = re.compile(r'DEFINE_PATCH\s*\(\s*(0x[0-9A-Fa-f]+)')
FUNC_JUMP = re.compile(r'DEFINE_FUNCTION_JUMP\s*\(\s*[A-Z]+\s*,\s*(0x[0-9A-Fa-f]+)')
NAKED = re.compile(r'DEFINE_NAKED_HOOK\s*\(\s*(0x[0-9A-Fa-f]+)')
SOURCE = ('.cpp', '.h', '.hpp', '.cxx', '.c')

# The status sidecar's states, in the order a hook passes through them.
STATUSES = ('discovered', 'mapped', 'manual', 'implemented', 'integrated', 'validated', 'unsupported')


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
                    lines = f.readlines()
            except OSError:
                continue
            for number, line in enumerate(lines, 1):
                for match in HOOK.finditer(line):
                    sites.append((int(match.group(1), 16), 'hook', match.group(2), path, number))
                for match in JUMP.finditer(line):
                    sites.append((int(match.group(1), 16), 'jump', '', path, number))
                for match in PATCH.finditer(line):
                    sites.append((int(match.group(1), 16), 'patch', '', path, number))
                for match in FUNC_JUMP.finditer(line):
                    sites.append((int(match.group(1), 16), 'function_jump', '', path, number))
                for match in NAKED.finditer(line):
                    sites.append((int(match.group(1), 16), 'naked_hook', '', path, number))
    sites.sort(key=lambda s: (s[0], s[3], s[4]))
    return sites


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--phobos', default=os.path.join('.reference', 'Phobos'))
    ap.add_argument('--manifest', default=os.path.join('vendor', 'ra2-decomp', 'data', 'manifest.csv'))
    ap.add_argument('--globals', default=os.path.join('yr', 'data', 'globals.tsv'))
    ap.add_argument('--status', default=os.path.join('phobos', 'hook-status.json'))
    ap.add_argument('--out', default='PHOBOS-HOOK-STATUS.md')
    a = ap.parse_args()
    if not os.path.isdir(a.phobos):
        print('no Phobos checkout at %s' % a.phobos, file=sys.stderr)
        return 1
    functions = load_manifest(a.manifest)
    starts = [f[0] for f in functions]
    globals_by_address = load_globals(a.globals)
    sites = scan(a.phobos)
    status = {}
    if os.path.exists(a.status):
        with open(a.status, encoding='utf-8') as f:
            status = json.load(f)
    entries = status.get('hooks', {})

    rows = []
    for address, kind, name, path, line in sites:
        function = containing(functions, starts, address)
        data_name = globals_by_address.get(address)
        if function:
            start, end, symbol, source = function
            mapped = 'function'
            detail = source
            offset = address - start
        elif data_name:
            mapped = 'data'
            detail = 'global %s' % data_name
            offset = 0
        else:
            mapped = 'manual'
            detail = ''
            offset = 0
        key = '0x%06X' % address
        state = entries.get(key, {})
        rows.append({
            'address': key, 'kind': kind, 'name': name, 'file': os.path.relpath(path, a.phobos).replace('\\', '/'),
            'line': line, 'mapped': mapped, 'detail': detail, 'offset': offset,
            'status': state.get('status', 'mapped' if mapped != 'manual' else 'manual'),
            'blocker': state.get('blocker', ''),
        })

    metrics = {}
    for state in STATUSES:
        metrics[state] = sum(1 for r in rows if r['status'] == state)
    metrics['total'] = len(rows)
    metrics['addresses'] = len({r['address'] for r in rows})
    metrics['mapped_by_tool'] = sum(1 for r in rows if r['mapped'] != 'manual')
    metrics['manual_analysis'] = sum(1 for r in rows if r['mapped'] == 'manual')

    with open(a.out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# Phobos hook status\n\n')
        f.write('Generated by `tools/phobos_map.py` - rerun it, never edit by hand.\n\n')
        f.write('| metric | hooks |\n|---|---:|\n')
        for label in ('total', 'addresses', 'mapped_by_tool', 'manual_analysis') + STATUSES[2:]:
            f.write('| %s | %d |\n' % (label, metrics[label]))
        f.write('\nBlocked: %d (see the blocker column)\n\n' % sum(1 for r in rows if r['blocker']))
        f.write('## Hooks\n\n')
        f.write('| address | kind | name | phobos file:line | mapped to | offset | status | blocker |\n')
        f.write('|---|---|---|---|---|---:|---|---|\n')
        for r in rows:
            f.write('| %s | %s | %s | %s:%d | %s | %d | %s | %s |\n' % (
                r['address'], r['kind'], r['name'], r['file'], r['line'],
                r['detail'] or '-', r['offset'], r['status'], r['blocker']))
    for label in ('total', 'mapped_by_tool', 'manual_analysis', 'implemented', 'integrated', 'validated', 'unsupported'):
        print('%-16s %d' % (label, metrics[label]))
    print('written: %s' % a.out)
    return 0


if __name__ == '__main__':
    sys.exit(main())
