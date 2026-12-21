#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Class-B converter: the Ext object create/destroy/save/load hooks.

For every class-B site (phobos/hooks.json, classified by
tools/phobos_census.py) this reads the Phobos hook block, finds the
`<Ext>::ExtMap.<operation>(...)` calls it makes (following the functions it
forwards to), and reports for each site:

  ext_class     the Ext class the side table belongs to
  action        create / destroy / load / save / read / unknown
  engine_class  the engine class from the hook name
  anchor        the reconstructed engine function (vendor/ra2-decomp), if unique
  ares          the pinned Ares fixup indices that edit the anchor's text

It never guesses: a site with no ExtMap operation, no unique anchor, or an
unrecognised operation is masked and listed. It never edits yr/fixups.json: the
proposed rows are in the JSON for the lead.

Outputs (deterministic):
  yr/generated/ext_lifecycle.json
  yr/generated/ext_lifecycle.md

Local/agent tool: needs the pinned Phobos checkout (.reference/Phobos).

    python3 tools/ext_lifecycle_converter.py [--check]
"""
import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ini_converter  # noqa: E402
import phobos_census  # noqa: E402

ROOT = ini_converter.ROOT
PHOBOS = ini_converter.PHOBOS
DECOMP = ini_converter.DECOMP
OUT_JSON = ROOT / 'yr/generated/ext_lifecycle.json'
OUT_MD = ROOT / 'yr/generated/ext_lifecycle.md'

EXTMAP = re.compile(r'(\w+Ext)::ExtMap\.(\w+)\s*\(')

ACTIONS = {
    'Find': 'read',
    'Add': 'create',
    'Remove': 'destroy',
    'Load': 'load',
    'Save': 'save',
    'LoadFromINI': 'load',
    'SaveToStream': 'save',
    'LoadFromStream': 'load',
}

ACTION_CODES = {'create': 0, 'destroy': 1, 'load': 2, 'save': 3, 'read': 4}
LIFECYCLE_DEFINITION = re.compile(r'\bvoid\s+YR_Ext_Lifecycle\s*\([^;{}]*\)\s*\{')

# The engine function a hook suffix names.
SYNONYMS = {
    'CTOR': None,     # Class::Class
    'DTOR': None,     # Class::~Class
}


def engine_anchor(hook):
    """(file, function) of the engine function, or None when not unique."""
    parts = hook.split('_')
    for cut in range(len(parts), 1, -1):
        klass = '_'.join(parts[:cut - 1])
        suffix = '_'.join(parts[cut - 1:])
        candidates = []
        if suffix in ('CTOR', 'Constructor'):
            candidates = ['%s::%s' % (klass, klass)]
        elif suffix in ('DTOR', 'Destructor'):
            candidates = ['%s::~%s' % (klass, klass)]
        else:
            candidates = ['%s::%s' % (klass, suffix),
                          '%s::%s' % (klass, suffix.replace('LoadFromINI', 'Load').replace('SaveToINI', 'Save'))]
        for token in candidates:
            hits = []
            for source in ini_converter.decomp_source_paths(str(DECOMP)):
                if token in ini_converter.source_text(str(source)):
                    hits.append((str(source.relative_to(ROOT)).replace('\\', '/'), token.split('::')[-1]))
            if len(hits) == 1:
                return hits[0]
    return None


def ares_collisions(anchor, ares_rows):
    if not anchor:
        return []
    span = ini_converter.function_span(anchor[0], anchor[1])
    if not span:
        return []
    return [index for index, row in enumerate(ares_rows)
            if row.get('file', '').replace('\\', '/') == anchor[0] and row.get('old') and row['old'] in span]


def host_lifecycle_bridge_present(text):
    """Whether the generated engine call has a real host-side implementation."""
    return bool(LIFECYCLE_DEFINITION.search(text))


def convert(ares_rows):
    results = []
    engine_text = (ROOT / 'yr/glue/yr_ext_engine.cpp').read_text(encoding='utf-8')
    host_bridge = host_lifecycle_bridge_present(engine_text)
    for site in phobos_census.load_sites():
        if phobos_census.classify(site) != 'B':
            continue
        _address, _kind, name, phobos_file, line = site
        source = PHOBOS / phobos_file
        entry = {'hook': name, 'phobos_file': phobos_file, 'line': line, 'ext_class': '', 'action': 'unknown',
                 'engine_class': name.split('_')[0], 'anchor': None, 'ares_collisions': [], 'masked': [],
                 'proposal': None}
        if not source.exists():
            entry['masked'].append('the Phobos source is missing')
            results.append(entry)
            continue
        text = source.read_text(encoding='latin-1')
        block = ini_converter.enclosing_hook(text, line)
        if not block:
            entry['masked'].append('no DEFINE_HOOK block around the site')
            results.append(entry)
            continue
        operations = []
        for chunk in ini_converter.followed_bodies(text, block):
            for match in EXTMAP.finditer(chunk):
                operations.append((match.group(1), match.group(2)))
        if not operations:
            entry['masked'].append('no ExtMap operation in the hook or the functions it calls')
        for ext_class, operation in operations:
            action = ACTIONS.get(operation)
            if action is None:
                entry['masked'].append('unrecognised ExtMap.%s' % operation)
                continue
            entry['ext_class'] = entry['ext_class'] or ext_class
            if entry['action'] == 'unknown':
                entry['action'] = action
            elif entry['action'] != action:
                entry['masked'].append('several actions: %s and %s' % (entry['action'], action))
        anchor = engine_anchor(name)
        if anchor:
            entry['anchor'] = {'file': anchor[0], 'function': anchor[1]}
            entry['ares_collisions'] = ares_collisions(anchor, ares_rows)
            head = ini_converter.function_head(anchor[0], anchor[1])
            code = ACTION_CODES.get(entry['action'])
            if not host_bridge:
                entry['masked'].append('the host side-table lifecycle bridge is not implemented')
            if not head:
                entry['masked'].append('the exact engine function head could not be resolved')
            if code is None or not entry['ext_class']:
                entry['masked'].append('the ExtMap action or class is not recognized')
            if head and code is not None and entry['ext_class'] and host_bridge:
                entry['proposal'] = {
                    'file': anchor[0],
                    'old': head,
                    'new': head + ('\t{ extern void YR_Ext_Lifecycle(void *, int, char const *); '
                                   'YR_Ext_Lifecycle(this, %d, "%s"); }\n' % (code, entry['ext_class'])),
                }
        else:
            entry['masked'].append('no unique anchor in vendor/ra2-decomp')
        results.append(entry)
    return results


def render(results):
    by_action = {}
    for entry in results:
        by_action[entry['action']] = by_action.get(entry['action'], 0) + 1
    anchored = sum(1 for r in results if r['anchor'])
    proposed = sum(1 for r in results if r.get('proposal'))
    colliding = sum(1 for r in results if r['ares_collisions'])
    masked = sum(len(r['masked']) for r in results)
    lines = ['# Class-B converter report (Ext lifecycle)', '',
             'Generated by `tools/ext_lifecycle_converter.py` from the pinned Phobos',
             'source and `phobos/hooks.json`.', '',
             '| sites | anchored | proposed rows | colliding with Ares | masked inputs | create | destroy | load | save | read | unknown |',
             '|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|',
             '| %d | %d | %d | %d | %d | %d | %d | %d | %d | %d | %d |'
             % (len(results), anchored, proposed, colliding, masked, by_action.get('create', 0),
                by_action.get('destroy', 0), by_action.get('load', 0), by_action.get('save', 0),
                by_action.get('read', 0), by_action.get('unknown', 0)), '',
             'A masked input is never guessed: the feature waits for the missing input.', '']
    for entry in results:
        if not entry['masked'] and not entry['ares_collisions']:
            continue
        lines.append('## %s' % entry['hook'])
        lines.append('')
        lines.append('Phobos `%s:%d` - `%s` `%s`' % (entry['phobos_file'], entry['line'], entry['ext_class'] or '?', entry['action']))
        if entry['anchor']:
            lines.append('Anchor `%s` `%s`' % (entry['anchor']['file'], entry['anchor']['function']))
        if entry['ares_collisions']:
            lines.append('Ares collision: fixup indices %s (STOP: owner decision)' % entry['ares_collisions'])
        for reason in entry['masked']:
            lines.append('- masked: %s' % reason)
        lines.append('')
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check', action='store_true', help='fail when the generated files are stale')
    parser.add_argument('--ares-fixups', default=str(ini_converter.ARES_FIXUPS))
    args = parser.parse_args()
    if not PHOBOS.is_dir():
        raise SystemExit('ext_lifecycle_converter: the pinned Phobos checkout is missing (.reference/Phobos)')
    ares_rows = []
    if Path(args.ares_fixups).exists():
        ares_rows = json.loads(Path(args.ares_fixups).read_text(encoding='utf-8'))['fixups']
    results = convert(ares_rows)
    payload = json.dumps({'about': 'yr/generated/ext_lifecycle.json; regenerate with tools/ext_lifecycle_converter.py',
                          'sites': results}, indent=1, ensure_ascii=False) + '\n'
    report = render(results)
    if args.check:
        if not OUT_JSON.exists() or OUT_JSON.read_text(encoding='utf-8') != payload:
            raise SystemExit('ext_lifecycle_converter: %s is stale' % OUT_JSON.relative_to(ROOT))
        if not OUT_MD.exists() or OUT_MD.read_text(encoding='utf-8') != report:
            raise SystemExit('ext_lifecycle_converter: %s is stale' % OUT_MD.relative_to(ROOT))
        print('ext_lifecycle_converter: up to date')
        return
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(payload, encoding='utf-8')
    OUT_MD.write_text(report, encoding='utf-8')
    print('ext_lifecycle_converter: %d class-B sites, %d anchored, %d masked'
          % (len(results), sum(1 for r in results if r['anchor']), sum(len(r['masked']) for r in results)))


if __name__ == '__main__':
    main()
