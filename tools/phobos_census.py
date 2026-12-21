#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Mechanical census of the pinned Phobos hook sites (docs/census.md).

Classifies every site of phobos/hooks.json into the bulk-converter classes:

  A  INI/rules parsing (LoadFromINI/Read_INI)          - template-generatable
  B  ext object create/destroy/save/load                - template-generatable
  C  function-entry/return hooks reading this/args      - generatable once the
                                                         function and line are known
  D  mid-function hooks (register reads, jump returns)  - agent work
  E  needs an engine function the pinned subset lacks   - STOP list
  F  UI/render/platform                                - separate lane

The state of each site comes from phobos/hook-status.json (site identity, then
address, then "remaining"). Deterministic: the same inputs give the same file.

    python3 tools/phobos_census.py [--check]
"""
import argparse
import collections
import bisect
import csv
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HOOKS = ROOT / 'phobos/hooks.json'
STATUS = ROOT / 'phobos/hook-status.json'
MANIFEST = ROOT / 'vendor/ra2-decomp/data/manifest.csv'
MATRIX = ROOT / 'docs/phobos-completion-matrix.json'
OUTPUT = ROOT / 'docs/census.md'

# A semantic STOP is retained unless the site's address is contained in the
# exact pinned native function that implements the named API. This is kept
# deliberately explicit: containment in an unrelated function is not evidence.
ENGINE_API_EVIDENCE = {
    'DamageArea': {
        'symbol': '?Explosion_Damage@@YIHABVCoord@@HPAVTechnoClass@@PBVWarheadTypeClass@@_NPAVHouseClass@@@Z',
        'source': 'src/combat.cpp',
    },
}
INI = re.compile(r'read_?ini|loadfromini|_ini_|ini_', re.IGNORECASE)
OBJECT = re.compile(r'(^|_)(ctor|dtor|construct|destruct|load|save|create|destroy|unlimbo|limbo)(_|$)|'
                    r'::(Load|Save|Construct|Destruct)\b', re.IGNORECASE)
UI_FILES = ('src/Ext/Sidebar', 'src/Ext/Side/', 'src/Misc/Hooks.UI', 'src/Ext/Gadget',
            'src/Ext/Radar', 'src/Ext/Theme', 'src/Ext/ToolTip', 'src/Ext/Display',
            'src/Ext/Command', 'src/Ext/Message', 'src/Ext/OwnerDraw')
UI_NAMES = re.compile(r'draw|render|tooltip|sidebar|cameo|gadget|dialog|text|font|display|'
                      r'radar|mouse|cursor|sound|speech|audio|video|banner|tab', re.IGNORECASE)


def load_sites():
    data = json.loads(HOOKS.read_text(encoding='utf-8'))
    return data['sites']


def load_status():
    data = json.loads(STATUS.read_text(encoding='utf-8'))
    return data['hooks']


def site_key(site):
    address, kind, name, path, line = site
    return '0x%08X|%s|%d|%s|%s' % (address, path, line, kind, name)


def state_of(site, status):
    entry = status.get(site_key(site)) or status.get('0x%08X' % site[0]) or {}
    return entry.get('status', 'remaining')


def load_manifest(path=MANIFEST):
    functions = []
    with path.open(newline='', encoding='utf-8', errors='replace') as stream:
        for row in csv.reader(stream):
            if len(row) < 4 or not row[0].startswith('0x'):
                continue
            start = int(row[0], 16)
            functions.append((start, start + int(row[1]), row[2], row[3]))
    functions.sort()
    starts = [row[0] for row in functions]
    return functions, starts


def mapped_engine_api(site, functions, starts):
    address, _, name, _, _ = site
    family = next((key for key in ENGINE_API_EVIDENCE if key.lower() in name.lower()), None)
    if family is None:
        return False
    evidence = ENGINE_API_EVIDENCE[family]
    index = bisect.bisect_right(starts, address) - 1
    if index < 0:
        return False
    start, end, symbol, source = functions[index]
    return start <= address < end and symbol == evidence['symbol'] and source == evidence['source']


def classify(site, functions=None, starts=None):
    address, kind, name, path, line = site
    if any(token.lower() in name.lower() for token in ENGINE_API_EVIDENCE):
        if functions is None or starts is None or not mapped_engine_api(site, functions, starts):
            return 'E'
    if INI.search(name) or INI.search(path):
        return 'A'
    if OBJECT.search(name):
        return 'B'
    if path.startswith(UI_FILES) or UI_NAMES.search(name):
        return 'F'
    if kind in ('jump', 'function_jump', 'apply'):
        return 'C'
    return 'D'


NEEDS = {
    'A': 'the Phobos type/entity source and the section name; emits the MODEL field, the HOST cache call and one Read_INI fixup row',
    'B': 'the Ext class source and its engine base; emits the MODEL state, the HOST side table and a ctor/dtor/load/save seam',
    'C': 'the function symbol and line from symbols.tsv plus its decomp source; emits a head/tail call with a typed bridge',
    'D': 'an agent: the decomp body, the registers read and the return address must be understood by hand',
    'E': 'an engine function the pinned subset lacks - STOP until it is reconstructed',
    'F': 'a UI/render lane: the draw surface, shapes and layout, not the simulation',
}

COVERED = {
    'A': 'partly: yr_units.py + the existing Read_INI seams already own many rows; a generator would add the remaining types',
    'B': 'partly: the save stream and the ctor/dtor side tables exist; a generator would template new Ext classes onto them',
    'C': 'yes for the mechanics: fixup rows + ext_overlap; a generator must supply the call text per function',
    'D': 'no: the Ares pipeline only supplies the fixup row, not the logic',
    'E': 'no: blocked before the pipeline',
    'F': 'no: separate lane',
}


def build(sites, status, functions=None, starts=None):
    per_class = collections.OrderedDict((name, {'total': 0, 'states': collections.Counter()})
                                        for name in 'ABCDEF')
    for site in sites:
        cls = classify(site, functions, starts)
        per_class[cls]['total'] += 1
        per_class[cls]['states'][state_of(site, status)] += 1
    return per_class


def render(per_class, total_sites):
    lines = [
        '# Census of the remaining Phobos hook sites',
        '',
        'Generated by `tools/phobos_census.py` from `phobos/hooks.json` and',
        '`phobos/hook-status.json` (never edit by hand; regenerate with',
        '`python3 -B tools/phobos_census.py`).',
        '',
        'Classes (the bulk-converter plan): A INI/rules parsing, B ext object',
        'create/destroy/save/load, C function-entry/return hooks, D mid-function',
        'hooks, E needs a missing engine function (STOP), F UI/render/platform.',
        'Class E requires an exact address-to-function match failure; matching a',
        'name alone is never sufficient. A mapped engine function remains unimplemented',
        'until its Phobos behavior has separate integration and test evidence.',
        'DamageArea sites mapped to Explosion_Damage remain unimplemented Class D',
        'sites pending behavior and ownership review.',
        '',
        '| class | sites | remaining | integrated | host_tested | other | what a generator needs | Ares pipeline covers it |',
        '|---|---:|---:|---:|---:|---:|---|---|',
    ]
    for name, data in per_class.items():
        states = data['states']
        known = states.get('remaining', 0) + states.get('integrated', 0) + states.get('host_tested', 0)
        other = data['total'] - known
        lines.append('| %s | %d | %d | %d | %d | %d | %s | %s |'
                     % (name, data['total'], states.get('remaining', 0), states.get('integrated', 0),
                        states.get('host_tested', 0), other, NEEDS[name], COVERED[name]))
    lines += [
        '',
        'Total sites: %d.' % total_sites,
        '',
        'Ranked by unblocked work (remaining sites a generator could convert):',
        '',
    ]
    ranked = sorted(per_class.items(), key=lambda item: -item[1]['states'].get('remaining', 0))
    for rank, (name, data) in enumerate(ranked, 1):
        lines.append('%d. class %s - %d remaining of %d.' % (rank, name, data['states'].get('remaining', 0), data['total']))
    lines += [
        '',
        'States are the strict ladder remaining < mapped < implemented < integrated',
        '< host_tested < gameplay_validated; nothing here is gameplay_validated.',
        '',
    ]
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check', action='store_true', help='fail when docs/census.md is stale')
    args = parser.parse_args()
    sites = load_sites()
    functions, starts = load_manifest()
    per_class = build(sites, load_status(), functions, starts)
    text = render(per_class, len(sites))
    if args.check:
        if not OUTPUT.exists() or OUTPUT.read_text(encoding='utf-8') != text:
            raise SystemExit('phobos_census: docs/census.md is stale: rerun tools/phobos_census.py')
        print('phobos_census: up to date')
        return
    OUTPUT.write_text(text, encoding='utf-8')
    print('phobos_census: %d sites -> %s' % (len(sites), OUTPUT.relative_to(ROOT)))


if __name__ == '__main__':
    main()
