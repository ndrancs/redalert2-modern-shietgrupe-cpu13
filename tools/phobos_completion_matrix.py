#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Emit one feature-completion matrix for the whole Phobos extension surface.

The matrix joins the four things the port tracks separately:

  capabilities  every Phobos source family (and Ares family) with the features
                of ours that cover it, its hooks, INI keys, dependencies and
                status;
  hooks         every hook site of phobos/hooks.json with its per-site state
                from phobos/hook-status.json;
  INI keys      every key the pinned tree reads (.Read(..., "Key")) and every
                extension field it declares (Valueable<T>/Nullable<T>/...);
  dependencies  the Phobos source families a family includes, plus the pinned
                tree's external build dependencies;
  tests         the host tests our feature rows name, with whether they exist.

The parsing is tools/phobos_map.py's: this tool imports it rather than
re-implementing the hook scanner, the inventory loader, the sidecar state
merge or the feature matrix validation.  It never writes PHOBOS-HOOK-STATUS.md
and does not change that generator's output.

Statuses are the same ladder as phobos_map: remaining < mapped < implemented <
integrated < host_tested < gameplay_validated, or unsupported with a reason and
an impact.  A capability's status is the most specific matching feature row,
chosen conservatively (ties take the worst state); it is never a claim that the
whole upstream family is implemented.

Usage:
  python -B tools/phobos_completion_matrix.py
  python -B tools/phobos_completion_matrix.py --phobos .reference/Phobos
  python -B tools/phobos_completion_matrix.py --check
"""
import argparse
import collections
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import phobos_map  # noqa: E402  (the shared parser, by design)

SCHEMA = 1
SOURCE_EXT = ('.cpp', '.h', '.hpp', '.cxx', '.c')
PHOBOS_INCLUDE_ROOTS = ('Ext', 'New', 'Misc', 'Utilities', 'Interop', 'Locomotion',
                       'Commands', 'Blowfish')

# Valueable<int> Name;  Nullable<ColorStruct> Colour[3];  ValueableVector<...> Names;
DECL = re.compile(r'\b((?:Valueable|Nullable)\w*|Promotable)\s*<([^;]*?)>\s+'
                  r'([A-Za-z_]\w*)\s*(\[[^\]]*\])?\s*;', re.S)
# this->Key.Read(exINI, pSection, "INI.Key");  .Read<true>(..., "Key")
READ = re.compile(r'\.Read(?:<[^>]*>)?\s*\(\s*[^;]+?,\s*[^;]+?,\s*"([^"]+)"', re.S)
INCLUDE = re.compile(r'#\s*include\s*[<"]([^">]+)[">]')


class MatrixError(Exception):
    """A bad input: reported as one line, not a traceback."""


def read_sources(root):
    """(relative path, text) of every Phobos source file, comments stripped for
    matching.  The same walk and '//' rule as phobos_map.scan, without the hook
    patterns."""
    out = []
    for folder, folders, files in os.walk(root):
        folders[:] = [d for d in folders if not d.startswith('.')]
        for name in files:
            if not name.endswith(SOURCE_EXT):
                continue
            path = os.path.join(folder, name)
            rel = os.path.relpath(path, root).replace('\\', '/')
            try:
                with open(path, encoding='utf-8', errors='replace') as f:
                    text = f.read()
            except OSError:
                continue
            out.append((rel, '\n'.join(line.split('//')[0] for line in text.split('\n'))))
    out.sort()
    return out


def line_of(text, offset):
    return text.count('\n', 0, offset) + 1


def parse_ini_keys(sources):
    """key -> {read: [...], declared: [...]} from the pinned tree."""
    keys = {}

    def entry(key):
        return keys.setdefault(key, {'read': [], 'declared': []})

    for rel, text in sources:
        for match in READ.finditer(text):
            entry(match.group(1))['read'].append('%s:%d' % (rel, line_of(text, match.start())))
        if not rel.endswith(('.h', '.hpp')):
            continue  # a local temporary in a .cpp is not an INI field
        for match in DECL.finditer(text):
            wrapper, inner, field, bounds = match.groups()
            entry(field)['declared'].append({
                'file': rel, 'line': line_of(text, match.start()),
                'type': '%s<%s>' % (wrapper, ' '.join(inner.split())),
                'field': field + (bounds or '')})
    return keys


def parse_dependencies(sources):
    """Phobos include root (`src/Ext/Techno`) -> set of capabilities that include it."""
    deps = collections.defaultdict(set)
    for rel, text in sources:
        capability = phobos_map.module_of(rel)
        for match in INCLUDE.finditer(text):
            parts = match.group(1).replace('\\', '/').split('/')
            if parts[0] not in PHOBOS_INCLUDE_ROOTS:
                continue
            if parts[0] in ('Ext', 'New') and len(parts) >= 2:
                root = 'src/%s/%s' % (parts[0], parts[1])
            else:
                root = 'src/%s' % parts[0]
            deps[root].add(capability)
    return deps


def external_dependencies(phobos_root):
    """The pinned tree's non-source build dependencies (only when it exists)."""
    rows = []
    gitmodules = os.path.join(phobos_root, '.gitmodules')
    if os.path.exists(gitmodules):
        with open(gitmodules, encoding='utf-8', errors='replace') as f:
            text = f.read()
        for name, url in re.findall(r'\[submodule "([^"]+)"\][^\[]*?url\s*=\s*(\S+)', text, re.S):
            rows.append({'name': name, 'kind': 'upstream-git', 'source': url})
    props = os.path.join(phobos_root, 'Phobos.props')
    if os.path.exists(props):
        with open(props, encoding='utf-8', errors='replace') as f:
            text = f.read()
        version = re.search(r'SYR_VER=(\d+)', text)
        if version:
            rows.append({'name': 'Syringe', 'kind': 'runtime',
                         'source': 'Phobos.props SYR_VER=%s' % version.group(1)})
        libs = re.search(r'<PhobosExtraLibs>([^<]+)</PhobosExtraLibs>', text)
        if libs:
            for lib in libs.group(1).split(';'):
                if lib.strip():
                    rows.append({'name': lib.strip(), 'kind': 'link-library',
                                 'source': 'Phobos.props PhobosExtraLibs'})
    return rows


def capability_matches(feature, capability, layer, family=''):
    if feature['layer'] != layer:
        return False
    if layer == 'ares':
        return family in feature['families']
    for module in feature['modules']:
        if capability == module or capability.startswith(module + '/') \
                or module.startswith(capability + '/'):
            return True
    return False


def resolve_capability(path, capabilities):
    """The capability a file belongs to: exact, else the longest prefix match.

    module_of() keeps a file name for the grab-bag folders (src/Phobos.cpp,
    src/Utilities/TemplateDef.h), while a feature may cover a whole folder
    (src/Utilities).  The longest matching capability is the honest owner."""
    if path in capabilities:
        return path
    matches = [c for c in capabilities
               if path.startswith(c + '/') or c.startswith(path + '/')]
    return max(matches, key=len) if matches else ''


def worst_status(features):
    """The conservative state of a set of features: unsupported, else the lowest."""
    if not features:
        return 'remaining'
    rank = phobos_map.FEATURE_RANK
    return sorted(features, key=lambda f: (rank.get(f['status'], 0), f['name']))[0]['status']


def build(args):
    inventory_revision = ''
    if os.path.exists(args.inventory):
        sites, inventory_revision = phobos_map.load_inventory(args.inventory)
    else:
        raise MatrixError('no hook inventory at %s' % args.inventory)
    features_data, features = phobos_map.load_features(args.features)
    entries, status_revision = phobos_map.load_sidecar(args.status)
    ares_data, ares_families = phobos_map.load_ares_families(args.ares_families)
    ares_summary = None
    if os.path.exists(args.ares_summary):
        ares_summary = phobos_map.read_json(args.ares_summary, 'Ares summary')
    if inventory_revision and features_data.get('phobos_revision') \
            and inventory_revision != features_data['phobos_revision']:
        raise MatrixError('the Phobos pin differs between %s (%s) and %s (%s)'
                          % (args.inventory, inventory_revision, args.features,
                             features_data['phobos_revision']))
    tree = os.path.isdir(args.phobos)
    sources = read_sources(args.phobos) if tree else []

    # ---- capabilities: every hook family, every feature-only module, every Ares family
    capabilities = {}

    def add_capability(cap_id, layer, family=''):
        row = capabilities.setdefault(cap_id, {
            'id': cap_id, 'layer': layer, 'family': family, 'hooks': 0,
            'ini_keys': 0, 'dependencies': set(), 'features': []})
        return row

    hook_families = collections.Counter(phobos_map.module_of(s[1]) for s in sites)
    for family in hook_families:
        add_capability(family, 'phobos')
    for feature in features:
        if feature['layer'] == 'phobos':
            for module in feature['modules']:
                if not any(module == c or module.startswith(c + '/') or c.startswith(module + '/')
                           for c in capabilities):
                    add_capability(module, 'phobos')
    for family in ares_families:
        add_capability(family, 'ares', family=family)

    for cap_id, row in capabilities.items():
        matches = [f for f in features if capability_matches(
            f, cap_id, row['layer'], row['family'])]
        row['features'] = sorted(
            [{'name': f['name'], 'status': f['status']} for f in matches],
            key=lambda f: (f['status'], f['name']))
        chosen = phobos_map.feature_status_of(matches) if matches else None
        row['status'] = chosen['status'] if chosen else 'remaining'
        row['inherited'] = (chosen or {}).get('inherited', '')
        row['seam_owner'] = (chosen or {}).get('seam_owner', '')
        row['reason'] = (chosen or {}).get('reason', '')
        row['impact'] = (chosen or {}).get('impact', '')
        row['limitations'] = (chosen or {}).get('limitations', '')

    # ---- hooks: phobos_map's identity and inheritance rules
    hooks = []
    exclusive = collections.Counter()
    for site in sites:
        address, rel, line, kind, name = site
        address_key = '0x%08X' % address
        key = phobos_map.site_key(site)
        state = phobos_map.merged(entries.get(address_key), entries.get(key))
        status = state.get('status', 'mapped')
        phobos_map.check_unsupported(status, state, 'site %s' % key)
        capability = phobos_map.module_of(rel)
        hooks.append({
            'site': key, 'address': address_key, 'kind': kind, 'name': name,
            'file': rel, 'line': line, 'capability': capability, 'status': status,
            'reason': state.get('reason') or state.get('blocker', ''),
            'impact': state.get('impact', ''),
            'inherited': state.get('inherited', ''),
            'seam_owner': state.get('seam_owner', ''),
            'note': state.get('note', '')})
        exclusive[status] += 1
        if capability in capabilities:
            capabilities[capability]['hooks'] += 1

    # ---- INI keys (read sites are authoritative; declared fields are joined
    # only on the exact same string, never guessed)
    ini_raw = parse_ini_keys(sources)
    ini_keys = []
    for key in sorted(ini_raw):
        evidence = ini_raw[key]
        capabilities_of = set()
        for where in evidence['read']:
            owner = resolve_capability(phobos_map.module_of(where.rsplit(':', 1)[0]),
                                       capabilities)
            if owner:
                capabilities_of.add(owner)
        for where in evidence['declared']:
            owner = resolve_capability(phobos_map.module_of(where['file']), capabilities)
            if owner:
                capabilities_of.add(owner)
        statuses = [capabilities[c]['status'] for c in capabilities_of if c in capabilities]
        ini_keys.append({
            'key': key, 'template': '%' in key,
            'read': sorted(evidence['read']),
            'declared': sorted(evidence['declared'], key=lambda d: (d['file'], d['line'])),
            'capabilities': sorted(capabilities_of),
            'status': worst_status([{'name': '', 'status': s} for s in statuses]) if statuses
            else 'remaining'})
        for capability in capabilities_of:
            if capability in capabilities:
                capabilities[capability]['ini_keys'] += 1

    # ---- dependencies
    source_deps = parse_dependencies(sources)
    for root, users in source_deps.items():
        for user in users:
            if user in capabilities:
                capabilities[user]['dependencies'].add(root)
    dependencies = [{'name': name, 'kind': 'source', 'used_by': sorted(users)}
                    for name, users in sorted(source_deps.items())]
    dependencies += external_dependencies(args.phobos)
    dependencies.sort(key=lambda d: (d['kind'], d['name']))

    # ---- tests: our host tests named by feature rows, plus upstream test files
    tests = {}
    for feature in features:
        for path in feature['tests']:
            row = tests.setdefault(path, {'path': path, 'kind': 'host',
                                          'features': set()})
            row['features'].add(feature['name'])
    if tree:
        for rel, _ in sources:
            if 'test' in os.path.basename(rel).lower():
                tests.setdefault(rel, {'path': rel, 'kind': 'upstream',
                                       'features': set()})
    test_rows = []
    for path, row in sorted(tests.items()):
        # Upstream rows are relative to the pinned tree, ours to this repository.
        exists = os.path.exists(os.path.join(args.phobos, path)) if row['kind'] == 'upstream' \
            else os.path.exists(path)
        test_rows.append({'path': path, 'kind': row['kind'],
                          'exists': exists,
                          'features': sorted(row['features'])})

    # ---- the matrix
    feature_counts = collections.Counter(f['status'] for f in features)
    capability_rows = []
    for cap_id, row in capabilities.items():
        capability_rows.append({
            'id': cap_id, 'layer': row['layer'], 'family': row['family'],
            'hooks': row['hooks'], 'ini_keys': row['ini_keys'],
            'dependencies': sorted(row['dependencies']),
            'status': row['status'], 'inherited': row['inherited'],
            'seam_owner': row['seam_owner'], 'features': row['features'],
            'reason': row['reason'], 'impact': row['impact'],
            'limitations': row['limitations']})
    capability_rows.sort(key=lambda r: (r['layer'], r['id']))
    return {
        'schema': SCHEMA,
        'generated_by': 'tools/phobos_completion_matrix.py',
        'about': 'One feature-completion matrix over the pinned Phobos tree, the '
                 'Ares family inventory, our hook status and our feature evidence. '
                 'Statuses: remaining < mapped < implemented < integrated < '
                 'host_tested < gameplay_validated, or unsupported with a reason '
                 'and an impact. A capability status is the most specific matching '
                 'feature row, chosen conservatively; it is not a claim that the '
                 'whole family is implemented.',
        'pins': {'phobos': inventory_revision or features_data.get('phobos_revision', ''),
                 'ares': features_data.get('ares_revision')
                 or (ares_summary or {}).get('revision', '')},
        'inputs': {'phobos_tree': tree, 'phobos': args.phobos,
                   'inventory': args.inventory, 'features': args.features,
                   'hook_status': args.status, 'ares_families': args.ares_families,
                   'ares_summary': args.ares_summary},
        'summary': {
            'capabilities': len(capability_rows),
            'hooks': len(hooks),
            'ini_keys': len(ini_keys),
            'features': len(features),
            'dependencies': len(dependencies),
            'tests': len(test_rows),
            'hook_states': {state: exclusive[state] for state in phobos_map.HOOK_STATES},
            'feature_states': {state: feature_counts[state]
                               for state in phobos_map.FEATURE_STATES}},
        'capabilities': capability_rows,
        'hooks': hooks,
        'ini_keys': ini_keys,
        'dependencies': dependencies,
        'tests': test_rows,
        'features': features,
    }


def render_markdown(matrix):
    out = []
    add = lambda text='': out.append(text)  # noqa: E731
    add('# Phobos + Ares feature-completion matrix')
    add()
    add('Generated by `tools/phobos_completion_matrix.py` from `phobos/hooks.json`,')
    add('`phobos/hook-status.json`, `phobos/feature-status.json`, `ares/families.json`')
    add('and the pinned `.reference/Phobos` tree. Never edit it by hand; the full')
    add('per-hook and per-key detail is in `docs/phobos-completion-matrix.json`.')
    add()
    pins = matrix['pins']
    add('Phobos: `%s`  ' % (pins['phobos'] or '?'))
    add('Ares: `%s`' % (pins['ares'] or '?'))
    add()
    add('The upstream tree is `%s`.' %
        ('present' if matrix['inputs']['phobos_tree'] else 'absent: hooks and features only'))
    add()
    s = matrix['summary']
    add('## Summary')
    add()
    add('| entity | count |')
    add('|---|---:|')
    for name in ('capabilities', 'hooks', 'ini_keys', 'features', 'dependencies', 'tests'):
        add('| %s | %d |' % (name, s[name]))
    add()
    add('| hook state | hooks |')
    add('|---|---:|')
    for state, count in s['hook_states'].items():
        add('| %s | %d |' % (state, count))
    add()
    add('| feature state | features |')
    add('|---|---:|')
    for state, count in s['feature_states'].items():
        add('| %s | %d |' % (state, count))
    add()
    add('## Capabilities')
    add()
    add('A capability is a Phobos source family (or an Ares family). Its status is')
    add('the most specific matching feature row, chosen conservatively: never a')
    add('claim that the whole family is implemented.')
    add()
    add('| capability | layer | hooks | INI keys | dependencies | status | features | reason / impact |')
    add('|---|---|---:|---:|---|---|---|---|')
    for row in matrix['capabilities']:
        reason = '; '.join(x for x in (row['reason'], row['impact']) if x) or '-'
        features = ', '.join('%s (%s)' % (f['name'], f['status'])
                             for f in row['features']) or '-'
        add('| %s | %s | %d | %d | %s | %s | %s | %s |' % (
            row['id'], row['layer'], row['hooks'], row['ini_keys'],
            ' '.join('`%s`' % d for d in row['dependencies']) or '-',
            row['status'], phobos_map.cell(features), phobos_map.cell(reason)))
    add()
    add('## Dependencies')
    add()
    add('| dependency | kind | used by | source |')
    add('|---|---|---|---|')
    for row in matrix['dependencies']:
        add('| %s | %s | %s | %s |' % (
            row['name'], row['kind'],
            ', '.join(row.get('used_by', [])) or '-', row.get('source', '-')))
    add()
    add('## Tests')
    add()
    add('| test | kind | exists | features |')
    add('|---|---|---|---|')
    for row in matrix['tests']:
        add('| `%s` | %s | %s | %s |' % (
            row['path'], row['kind'], 'yes' if row['exists'] else 'no',
            ', '.join(row['features']) or '-'))
    return '\n'.join(out) + '\n'


def write_text(path, text):
    folder = os.path.dirname(path)
    if folder and not os.path.isdir(folder):
        os.makedirs(folder)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--phobos', default=os.path.join('.reference', 'Phobos'))
    ap.add_argument('--inventory', default=os.path.join('phobos', 'hooks.json'))
    ap.add_argument('--features', default=os.path.join('phobos', 'feature-status.json'))
    ap.add_argument('--status', default=os.path.join('phobos', 'hook-status.json'))
    ap.add_argument('--ares-families', default=os.path.join('ares', 'families.json'))
    ap.add_argument('--ares-summary', default=os.path.join('ares', 'fixups-summary.json'))
    ap.add_argument('--out', default=os.path.join('docs', 'phobos-completion-matrix.json'))
    ap.add_argument('--md', default=os.path.join('docs', 'phobos-completion-matrix.md'))
    ap.add_argument('--check', action='store_true',
                    help='exit 1 if --out or --md differs from the generated text (CI)')
    args = ap.parse_args()
    matrix = build(args)
    text = json.dumps(matrix, indent=1, sort_keys=False) + '\n'
    markdown = render_markdown(matrix)
    if args.check:
        stale = []
        for path, want in ((args.out, text), (args.md, markdown)):
            try:
                with open(path, encoding='utf-8') as f:
                    if f.read() != want:
                        stale.append(path)
            except OSError:
                stale.append(path)
        if stale:
            raise MatrixError('%s stale: rerun tools/phobos_completion_matrix.py'
                              % ', '.join(stale))
        print('the completion matrix is up to date')
        return 0
    write_text(args.out, text)
    write_text(args.md, markdown)
    print('capabilities %d' % matrix['summary']['capabilities'])
    print('hooks        %d' % matrix['summary']['hooks'])
    print('ini keys     %d' % matrix['summary']['ini_keys'])
    print('features     %d' % matrix['summary']['features'])
    print('written: %s, %s' % (args.out, args.md))
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (MatrixError, phobos_map.TrackerError) as error:
        print('error: %s' % error, file=sys.stderr)
        sys.exit(1)
