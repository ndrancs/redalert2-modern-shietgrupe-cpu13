#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Map every Phobos hook site onto this port's reconstructed engine, and report the
progress across the whole extension surface - Phobos and the Ares tree.

A hook is identified by its *site*: (address, Phobos file, line, kind, name). Two
hooks may share one address (a hook and a runtime patch, or two different hooks in
the same function); a status or an IDA note therefore belongs to the site, never to
the bare address. A status entry keyed by an address is still accepted (the older
sidecar rows) and applies to every site at that address; a site entry overrides
it field by field, so an address-level note is never lost.

Inputs (all local, read-only):
  phobos/hooks.json            the hook sites scanned from the Phobos checkout
                               (--scan regenerates it; the generator reads it so CI
                               can check the tracker without the checkout)
  phobos/feature-status.json   the evidence matrix: our features, their status, the
                               Phobos modules they touch, our source and tests
  ares/fixups-summary.json     the pinned Ares tree's fixup rows by file and the rows
                               our shared seams own (--ares-tree verifies it)
  ares/families.json           the Ares feature families derived from ares_hooks.h
                               (--ares-hooks regenerates it)
  vendor/ra2-decomp/data/manifest.csv   gamemd address, size, symbol, source file
  yr/data/globals.tsv          the YR globals by name and address
  yr/ext_overlap.json          the shared rows and the seam that owns each
  phobos/hook-status.json      the per-site implementation state (kept by us)

Output:
  PHOBOS-HOOK-STATUS.md        the metrics, the subsystem and feature tables, the
                               complete family inventory and the full hook table

--check compares the generated text with the committed file instead of writing it
(CI fails a batch that did not regenerate the tracker).
"""
import argparse
import bisect
import collections
import hashlib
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

# The hook states, in the order a hook passes through them. "host_tested" is a
# host/CI regression test; "gameplay_validated" is a real gameplay run.
HOOK_STATES = ('mapped', 'implemented', 'integrated', 'host_tested', 'gameplay_validated',
               'unsupported')
HOOK_LADDER = HOOK_STATES[:-1]
# A feature's states: the same ladder, plus "remaining" (nothing of ours).
FEATURE_STATES = ('remaining',) + HOOK_STATES
# Older sidecar and feature rows used other words for the same states.
STATUS_ALIASES = {'discovered': 'mapped', 'manual': 'mapped',
                  'tested': 'host_tested', 'validated': 'gameplay_validated'}
# How far a hook got: used for the cumulative milestones.
RANK = {name: i for i, name in enumerate(HOOK_LADDER)}
# A feature row's status, worst first for matching a family conservatively.
FEATURE_RANK = {'unsupported': -1, 'remaining': 0}
FEATURE_RANK.update(RANK)

ADDRESS_KEY = re.compile(r'^0x[0-9A-Fa-f]+$')
ARES_MODULE = re.compile(r'(ares_[a-z0-9_]+)\.cpp')


class TrackerError(Exception):
    """A bad input or a stale generated file: reported as one line, not a traceback."""


# --------------------------------------------------------------------------- reading

def read_json(path, what):
    try:
        with open(path, encoding='utf-8') as f:
            return json.load(f)
    except OSError as e:
        raise TrackerError('cannot read %s %s: %s' % (what, path, e))
    except json.JSONDecodeError as e:
        raise TrackerError('%s %s is not valid JSON: %s' % (what, path, e))


def load_manifest(path):
    """The gamemd functions: a list sorted by address of (start, end, symbol, source)."""
    functions = []
    try:
        with open(path, newline='', encoding='utf-8', errors='replace') as f:
            for row in f:
                parts = row.rstrip('\n').split(',')
                if len(parts) < 4 or not parts[0].startswith('0x'):
                    continue
                start = int(parts[0], 16)
                size = int(parts[1])
                functions.append((start, start + size, parts[2], parts[3]))
    except OSError as e:
        raise TrackerError('cannot read the manifest %s: %s' % (path, e))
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
    """Every hook site (address, relative file, line, kind, name) of a Phobos checkout."""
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
            rel = os.path.relpath(path, phobos_root).replace('\\', '/')
            try:
                with open(path, encoding='utf-8', errors='replace') as f:
                    text = f.read()
            except OSError:
                continue
            # '//' comments out: a commented hook is not a hook (block comments are left).
            lines = [line.split('//')[0] for line in text.split('\n')]
            text = '\n'.join(lines)
            def line_of(offset):
                return text.count('\n', 0, offset) + 1
            for pattern, kind, named in ((HOOK, 'hook', True), (JUMP, 'jump', False),
                                         (PATCH, 'patch', False), (FUNC_JUMP, 'function_jump', False),
                                         (NAKED, 'naked_hook', False), (DYNAMIC, 'dynamic', False),
                                         (APPLY, 'apply', False)):
                for match in pattern.finditer(text):
                    sites.append((int(match.group(1), 16), rel, line_of(match.start()), kind,
                                  match.group(2) if named else ''))
    sites.sort(key=lambda s: (s[0], s[1], s[2], s[3], s[4]))
    return sites


def load_inventory(path):
    """The committed hook inventory: (sites, phobos revision)."""
    data = read_json(path, 'hook inventory')
    if not isinstance(data, dict):
        raise TrackerError('hook inventory %s must be an object' % path)
    rows = data.get('sites')
    if not isinstance(rows, list):
        raise TrackerError('hook inventory %s: "sites" must be a list' % path)
    sites = []
    seen = set()
    for i, row in enumerate(rows):
        where = 'hook inventory %s site %d' % (path, i)
        if not isinstance(row, (list, tuple)) or len(row) != 5:
            raise TrackerError('%s: expected [address, kind, name, file, line]' % where)
        address, kind, name, rel, line = row
        if not isinstance(address, int) or isinstance(address, bool) or address < 0:
            raise TrackerError('%s: the address must be a non-negative integer' % where)
        if not isinstance(kind, str) or not kind:
            raise TrackerError('%s: the kind must be a non-empty string' % where)
        if not isinstance(name, str):
            raise TrackerError('%s: the name must be a string' % where)
        if not isinstance(rel, str) or not rel:
            raise TrackerError('%s: the file must be a non-empty string' % where)
        rel = rel.replace('\\', '/')
        if rel.startswith('/') or '..' in rel.split('/'):
            raise TrackerError('%s: the file must be relative to the checkout (%r)' % (where, rel))
        if not isinstance(line, int) or isinstance(line, bool) or line < 1:
            raise TrackerError('%s: the line must be a positive integer' % where)
        site = (address, rel, line, kind, name)
        key = site_key(site)
        if key in seen:
            raise TrackerError('%s: duplicate site %s' % (where, key))
        seen.add(key)
        sites.append(site)
    sites.sort(key=lambda s: (s[0], s[1], s[2], s[3], s[4]))
    return sites, data.get('phobos_revision', '')


# --------------------------------------------------------------------------- identity

def site_key(site):
    """The canonical identity of a hook site, as a sidecar key."""
    address, rel, line, kind, name = site
    return '0x%08X|%s|%d|%s|%s' % (address, rel, line, kind, name)


def parse_sidecar_key(key):
    """('address', '0x006F7D31', None) or ('site', canonical key, site tuple)."""
    text = key.strip()
    if ADDRESS_KEY.match(text):
        return 'address', '0x%08X' % int(text, 16), None
    parts = text.split('|', 4)
    if len(parts) != 5:
        raise TrackerError('hook status key %r is neither an address nor an '
                           '"address|file|line|kind|name" site key' % key)
    address_text, rel, line_text, kind, name = parts
    if not ADDRESS_KEY.match(address_text):
        raise TrackerError('hook status key %r: the address must look like 0x006F7D31' % key)
    try:
        line = int(line_text)
    except ValueError:
        raise TrackerError('hook status key %r: the line must be an integer' % key)
    if line < 1:
        raise TrackerError('hook status key %r: the line must be positive' % key)
    if not rel or not kind:
        raise TrackerError('hook status key %r: the file and the kind are required' % key)
    site = (int(address_text, 16), rel.replace('\\', '/'), line, kind, name)
    return 'site', site_key(site), site


def normalize_status(value, where, allowed, aliases):
    if not isinstance(value, str) or not value.strip():
        raise TrackerError('%s: the status must be a non-empty string' % where)
    status = value.strip().lower()
    status = aliases.get(status, status)
    if status not in allowed:
        raise TrackerError('%s: unknown status %r (expected one of: %s)'
                           % (where, value, ', '.join(allowed)))
    return status


ENTRY_TEXT_FIELDS = ('note', 'blocker', 'reason', 'impact', 'inherited', 'seam_owner')


def normalize_entry(raw, where):
    if not isinstance(raw, dict):
        raise TrackerError('%s: an entry must be an object' % where)
    out = {}
    if raw.get('status') not in (None, ''):
        out['status'] = normalize_status(raw['status'], where, HOOK_STATES, STATUS_ALIASES)
    for field in ENTRY_TEXT_FIELDS:
        value = raw.get(field)
        if value is None:
            continue
        if not isinstance(value, str):
            raise TrackerError('%s: %s must be a string' % (where, field))
        value = value.strip()
        if value:
            out[field] = value
    return out


def load_sidecar(path):
    """The per-site (and legacy per-address) state entries and their recorded pin."""
    if not os.path.exists(path):
        return {}, ''
    data = read_json(path, 'hook status')
    if not isinstance(data, dict):
        raise TrackerError('hook status %s must be an object' % path)
    raw = data.get('hooks', {})
    if not isinstance(raw, dict):
        raise TrackerError('hook status %s: "hooks" must be an object' % path)
    entries = {}
    for key, value in raw.items():
        _, normalized, _ = parse_sidecar_key(key)
        if normalized in entries:
            raise TrackerError('hook status key %r duplicates %r after normalization'
                               % (key, normalized))
        entries[normalized] = normalize_entry(value, 'hook status %r' % key)
    revision = data.get('phobos_revision', '')
    if revision and not isinstance(revision, str):
        raise TrackerError('hook status %s: phobos_revision must be a string' % path)
    return entries, revision


def merged(base, over):
    """A site's state: the address entry, then the site entry's fields override it."""
    out = dict(base or {})
    for field, value in (over or {}).items():
        if value:
            out[field] = value
    return out


def check_unsupported(status, state, where):
    if status != 'unsupported':
        return
    reason = state.get('reason') or state.get('blocker')
    impact = state.get('impact')
    if not reason:
        raise TrackerError('%s: "unsupported" needs a reason (or a legacy blocker)' % where)
    if not impact:
        raise TrackerError('%s: "unsupported" needs an owner-visible impact' % where)


# --------------------------------------------------------------------------- features

def string_list(value, where, field):
    if value is None:
        return []
    if not isinstance(value, list) or any(not isinstance(x, str) or not x for x in value):
        raise TrackerError('%s: %s must be a list of non-empty strings' % (where, field))
    return value


def load_features(path):
    """The evidence matrix rows, normalized, and the raw file (for its pin fields)."""
    if not os.path.exists(path):
        return {'features': []}, []
    data = read_json(path, 'feature matrix')
    if not isinstance(data, dict):
        raise TrackerError('feature matrix %s must be an object' % path)
    rows = data.get('features', [])
    if not isinstance(rows, list):
        raise TrackerError('feature matrix %s: "features" must be a list' % path)
    features = []
    for i, row in enumerate(rows):
        if not isinstance(row, dict):
            raise TrackerError('feature %d must be an object' % i)
        name = row.get('name')
        if not isinstance(name, str) or not name.strip():
            raise TrackerError('feature %d: a name is required' % i)
        where = 'feature %r' % name
        layer = row.get('layer', 'phobos')
        if layer not in ('phobos', 'ares'):
            raise TrackerError('%s: the layer must be phobos or ares' % where)
        status = normalize_status(row.get('status', 'remaining'), where, FEATURE_STATES,
                                  STATUS_ALIASES)
        feature = {
            'name': name.strip(), 'layer': layer, 'status': status,
            'modules': string_list(row.get('modules'), where, 'modules'),
            'families': string_list(row.get('families'), where, 'families'),
            'inherited': row.get('inherited', '') or '',
            'seam_owner': row.get('seam_owner', '') or '',
            'evidence': string_list(row.get('evidence'), where, 'evidence'),
            'tests': string_list(row.get('tests'), where, 'tests'),
            'limitations': row.get('limitations', '') or '',
            'reason': row.get('reason', '') or '',
            'impact': row.get('impact', '') or '',
        }
        for field in ('inherited', 'seam_owner', 'limitations', 'reason', 'impact'):
            if not isinstance(feature[field], str):
                raise TrackerError('%s: %s must be a string' % (where, field))
        if status == 'unsupported':
            check_unsupported(status, {'reason': feature['reason'],
                                       'impact': feature['impact'] or feature['limitations']}, where)
        features.append(feature)
    return data, features


def load_ares_families(path):
    if not os.path.exists(path):
        return {}, {}
    data = read_json(path, 'Ares family inventory')
    if not isinstance(data, dict):
        raise TrackerError('Ares family inventory %s must be an object' % path)
    rows = data.get('families', [])
    if not isinstance(rows, list):
        raise TrackerError('Ares family inventory %s: "families" must be a list' % path)
    families = {}
    for i, row in enumerate(rows):
        where = 'Ares family inventory %s row %d' % (path, i)
        if not isinstance(row, dict):
            raise TrackerError('%s: an entry must be an object' % where)
        family = row.get('family')
        api = row.get('api')
        if not isinstance(family, str) or not family:
            raise TrackerError('%s: a family name is required' % where)
        if not isinstance(api, int) or isinstance(api, bool) or api < 0:
            raise TrackerError('%s: api must be a non-negative integer' % where)
        if family in families:
            raise TrackerError('%s: duplicate family %r' % (where, family))
        families[family] = api
    return data, families


def ares_hook_families(text):
    """The Ares families of ares_hooks.h: its declarations grouped by the module each
    comment block names (ares_*.cpp), with a count of API entries per family."""
    family = 'ares core'
    counts = collections.Counter()
    for line in text.split('\n'):
        stripped = line.strip()
        if stripped.startswith('//'):
            match = ARES_MODULE.search(stripped)
            if match:
                family = match.group(1)
            continue
        if not stripped or stripped.startswith('#if') or stripped.startswith('#endif') \
                or stripped.startswith('#include') or stripped.startswith('#pragma'):
            continue
        if stripped.startswith('#define') or stripped.endswith(';') \
                or stripped.endswith('{') or stripped.endswith('}'):
            counts[family] += 1
    return counts


# --------------------------------------------------------------------------- mapping

def module_of(rel):
    """The Phobos subsystem a hook's file belongs to: src/Ext/<Type> and src/New/<Kind>
    by their three components (a whole extension family), any other source by its file
    (src/Misc/Hooks.BugFixes.cpp), so a big grab-bag file is not hidden in one bucket."""
    parts = rel.split('/')
    return '/'.join(parts[:3]) if len(parts) >= 3 else rel


def read_ares_tree(tree):
    """The pinned Ares tree's fixup rows by file (one row is one source-level hook)."""
    path = os.path.join(tree, 'fixups.json')
    data = read_json(path, 'Ares fixups')
    rows = data.get('fixups') if isinstance(data, dict) else None
    if not isinstance(rows, list):
        raise TrackerError('Ares fixups %s: "fixups" must be a list' % path)
    files = collections.Counter()
    for row in rows:
        if not isinstance(row, dict):
            raise TrackerError('Ares fixups %s: every row must be an object' % path)
        files[row.get('file', '?')] += 1
    with open(path, 'rb') as f:
        digest = hashlib.sha256(f.read().replace(b'\r\n', b'\n')).hexdigest()
    revision = ''
    try:
        revision = subprocess.run(['git', '-C', tree, 'rev-parse', 'HEAD'], capture_output=True,
                                  text=True, check=True).stdout.strip()
    except Exception:
        pass
    return len(rows), dict(sorted(files.items())), digest, revision


def load_ext_overlap(path):
    """The shared rows our seams own: owners -> file -> row count, and the pin fields."""
    if not os.path.exists(path):
        return {}, {}
    data = read_json(path, 'seam ownership')
    if not isinstance(data, dict):
        raise TrackerError('seam ownership %s must be an object' % path)
    rows = data.get('rows', [])
    if not isinstance(rows, list):
        raise TrackerError('seam ownership %s: "rows" must be a list' % path)
    owners = collections.OrderedDict()
    for i, row in enumerate(rows):
        where = 'seam ownership %s row %d' % (path, i)
        if not isinstance(row, dict):
            raise TrackerError('%s: an entry must be an object' % where)
        owner = row.get('owner')
        name = row.get('file')
        indices = row.get('indices')
        if not isinstance(owner, str) or not owner:
            raise TrackerError('%s: an owner is required' % where)
        if not isinstance(name, str) or not name:
            raise TrackerError('%s: a file is required' % where)
        if not isinstance(indices, list) or any(not isinstance(x, int) or isinstance(x, bool)
                                               for x in indices):
            raise TrackerError('%s: indices must be integers' % where)
        entry = owners.setdefault(owner, {'files': collections.Counter(), 'rows': 0})
        entry['files'][name] += len(indices)
        entry['rows'] += len(indices)
    return owners, data


# --------------------------------------------------------------------------- report

def cell(text):
    """One Markdown table cell: no pipe or newline can break the table."""
    return str(text).replace('|', '\\|').replace('\n', ' ')


def shown(path):
    """A path as the report shows it: one spelling on every platform (so --check
    compares the same text on a Windows and a Linux checkout)."""
    return path.replace('\\', '/')


def feature_status_of(features):
    """The most specific matching feature, conservatively: ties take the worst state."""
    if not features:
        return None
    return sorted(features, key=lambda f: (FEATURE_RANK.get(f['status'], 0), f['name']))[0]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--phobos', default=os.path.join('.reference', 'Phobos'))
    ap.add_argument('--inventory', default=os.path.join('phobos', 'hooks.json'))
    ap.add_argument('--scan', action='store_true',
                    help='scan --phobos and rewrite --inventory instead of reading it')
    ap.add_argument('--features', default=os.path.join('phobos', 'feature-status.json'))
    ap.add_argument('--ares-summary', default=os.path.join('ares', 'fixups-summary.json'))
    ap.add_argument('--ares-families', default=os.path.join('ares', 'families.json'))
    ap.add_argument('--ares-hooks', default='',
                    help='the pinned src/ares_hooks.h: rewrite --ares-families from it')
    ap.add_argument('--overlap', default=os.path.join('yr', 'ext_overlap.json'))
    ap.add_argument('--ares-tree', default='',
                    help='the pinned Ares checkout: verify --ares-summary against it')
    ap.add_argument('--write', action='store_true',
                    help='with --ares-tree: rewrite --ares-summary (never with --check)')
    ap.add_argument('--ares-audit', default=os.path.join('docs', 'ares-row-audit.json'),
                    help='the per-row Ares classification, when it exists')
    ap.add_argument('--manifest', default=os.path.join('vendor', 'ra2-decomp', 'data', 'manifest.csv'))
    ap.add_argument('--globals', default=os.path.join('yr', 'data', 'globals.tsv'))
    ap.add_argument('--status', default=os.path.join('phobos', 'hook-status.json'))
    ap.add_argument('--out', default='PHOBOS-HOOK-STATUS.md')
    ap.add_argument('--check', action='store_true',
                    help='exit 1 if --out differs from the generated text (CI)')
    a = ap.parse_args()
    if a.check and a.write:
        raise TrackerError('--check and --write cannot be combined')

    # ---- the hook inventory
    inventory_revision = ''
    if a.scan:
        if not os.path.isdir(a.phobos):
            raise TrackerError('no Phobos checkout at %s' % a.phobos)
        sites = scan(a.phobos)
        inventory_revision = phobos_revision(a.phobos)
        with open(a.inventory, 'w', encoding='utf-8', newline='\n') as f:
            json.dump({'about': 'The hook sites scanned from the pinned Phobos checkout '
                                '(tools/phobos_map.py --scan). Regenerate it with --scan after a '
                                'Phobos pin change; the generator reads it so CI can check the '
                                'tracker without the checkout.',
                       'phobos_revision': inventory_revision,
                       'sites': [[s[0], s[3], s[4], s[1], s[2]] for s in sites]}, f, indent=0)
            f.write('\n')
    elif os.path.exists(a.inventory):
        sites, inventory_revision = load_inventory(a.inventory)
    else:
        if not os.path.isdir(a.phobos):
            raise TrackerError('no hook inventory at %s and no Phobos checkout at %s'
                               % (a.inventory, a.phobos))
        sites = scan(a.phobos)
        inventory_revision = phobos_revision(a.phobos)

    functions = load_manifest(a.manifest)
    starts = [f[0] for f in functions]
    globals_by_address = load_globals(a.globals)
    entries, status_revision = load_sidecar(a.status)
    features_data, features = load_features(a.features)
    if inventory_revision and features_data.get('phobos_revision') \
            and inventory_revision != features_data['phobos_revision']:
        raise TrackerError('the Phobos pin differs between %s (%s) and %s (%s): rerun --scan'
                           % (a.inventory, inventory_revision, a.features,
                              features_data['phobos_revision']))

    # ---- one state per site: the address entry, overridden by the site entry
    hook_rows = []
    used_addresses = set()
    used_sites = set()
    for site in sites:
        address, rel, line, kind, name = site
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
        address_key = '0x%08X' % address
        key = site_key(site)
        address_entry = entries.get(address_key)
        site_entry = entries.get(key)
        if address_entry is not None:
            used_addresses.add(address_key)
        if site_entry is not None:
            used_sites.add(key)
        state = merged(address_entry, site_entry)
        if state.get('note'):
            detail = state['note']   # what we established about it (e.g. an IDA finding)
        status = state.get('status', 'mapped')
        check_unsupported(status, state, 'site %s' % key)
        hook_rows.append({
            'site': site, 'address': address_key, 'kind': kind, 'name': name,
            'file': rel, 'line': line, 'mapped': mapped, 'detail': detail, 'offset': offset,
            'check': check, 'status': status,
            'reason': state.get('reason') or state.get('blocker', ''),
            'impact': state.get('impact', ''),
            'inherited': state.get('inherited', ''),
            'seam_owner': state.get('seam_owner', ''),
            'note': state.get('note', ''),
        })

    # ---- mutually exclusive states, then the cumulative milestones
    exclusive = collections.Counter(r['status'] for r in hook_rows)
    total = len(hook_rows)
    if sum(exclusive.values()) != total:
        raise TrackerError('a hook has no state: %d states for %d hooks'
                           % (sum(exclusive.values()), total))
    cumulative = collections.Counter()
    for r in hook_rows:
        if r['status'] in RANK:
            for state in HOOK_LADDER:
                if RANK[r['status']] >= RANK[state]:
                    cumulative[state] += 1
    addresses = {r['address'] for r in hook_rows}
    shared = collections.Counter(r['address'] for r in hook_rows)
    shared = {address: n for address, n in shared.items() if n > 1}
    metrics = {
        'total': total,
        'addresses': len(addresses),
        'shared_addresses': len(shared),
        'hooks_at_shared_addresses': sum(shared.values()),
        'mapped_by_tool': sum(1 for r in hook_rows if r['mapped'] != 'manual'),
        'unresolved_by_tool': sum(1 for r in hook_rows if r['mapped'] == 'manual'),
        'remaining': exclusive['mapped'],
    }
    agrees = sum(1 for r in hook_rows if r['check'] == 'agree')
    differs = sum(1 for r in hook_rows if r['check'] == 'differ')

    # ---- per module: the hook states and the features that touch it
    modules = {}
    for r in hook_rows:
        m = modules.setdefault(module_of(r['file']), {'total': 0, 'mapped': 0, 'manual': 0,
                                                      'states': collections.Counter()})
        m['total'] += 1
        m['mapped' if r['mapped'] != 'manual' else 'manual'] += 1
        m['states'][r['status']] += 1
    module_features = collections.defaultdict(list)
    for feature in features:
        if feature['layer'] != 'phobos':
            continue
        for wanted in feature['modules']:
            for module in modules:
                if module == wanted or module.startswith(wanted + '/'):
                    module_features[module].append(feature)

    # ---- the complete family inventory
    phobos_families = collections.Counter(module_of(r['file']) for r in hook_rows)
    ares_families_data, ares_families = load_ares_families(a.ares_families)
    if a.ares_hooks:
        try:
            with open(a.ares_hooks, encoding='utf-8', errors='replace') as f:
                ares_text = f.read()
        except OSError as e:
            raise TrackerError('cannot read the Ares hooks header %s: %s' % (a.ares_hooks, e))
        counts = ares_hook_families(ares_text)
        revision = ''
        try:
            revision = subprocess.run(['git', '-C', os.path.dirname(os.path.abspath(a.ares_hooks)),
                                       'rev-parse', 'HEAD'], capture_output=True, text=True,
                                      check=True).stdout.strip()
        except Exception:
            pass
        with open(a.ares_families, 'w', encoding='utf-8', newline='\n') as f:
            json.dump({'about': 'The Ares feature families of the pinned src/ares_hooks.h, '
                                'grouped by the ares_*.cpp module each comment block names '
                                '(tools/phobos_map.py --ares-hooks regenerates it). "api" counts '
                                'the declarations, macros and definitions of that group.',
                       'source': os.path.basename(a.ares_hooks),
                       'revision': revision,
                       'families': [{'family': name, 'api': counts[name]}
                                    for name in sorted(counts)]}, f, indent=1)
            f.write('\n')
        ares_families_data, ares_families = load_ares_families(a.ares_families)

    def phobos_family_features(family):
        found = []
        for feature in features:
            if feature['layer'] != 'phobos':
                continue
            for wanted in feature['modules']:
                if family == wanted or family.startswith(wanted + '/') or wanted.startswith(family + '/'):
                    found.append(feature)
                    break
        return found

    def ares_family_features(family):
        return [f for f in features if f['layer'] == 'ares' and family in f['families']]

    def feature_names(matches):
        return '; '.join('%s (%s)' % (f['name'], f['status'])
                         for f in sorted(matches, key=lambda f: f['name']))

    # ---- the Ares tree and the seams that own its shared rows
    ares = None
    if os.path.exists(a.ares_summary):
        ares = read_json(a.ares_summary, 'Ares summary')
        if not isinstance(ares, dict):
            raise TrackerError('Ares summary %s must be an object' % a.ares_summary)
    owners, overlap = load_ext_overlap(a.overlap)
    if ares and overlap:
        for field in ('revision', 'fixups_sha256'):
            if ares.get(field) and overlap.get(field) and ares[field] != overlap[field]:
                raise TrackerError('the Ares pin %s differs between %s and %s'
                                   % (field, a.ares_summary, a.overlap))
    audit = None
    if os.path.exists(a.ares_audit):
        audit = read_json(a.ares_audit, 'Ares row audit')
        if not isinstance(audit, dict):
            raise TrackerError('Ares row audit %s must be an object' % a.ares_audit)
        for field, key in (('revision', 'revision'), ('fixups_sha256_lf', 'fixups_sha256')):
            if ares and audit.get(field) and ares.get(key) and audit[field] != ares[key]:
                raise TrackerError('the Ares pin %s differs between %s and %s'
                                   % (field, a.ares_audit, a.ares_summary))
    seam_by_file = collections.Counter()
    for owner in owners.values():
        seam_by_file.update(owner['files'])
    if ares and ares.get('seam_owned'):
        declared = {name: int(n) for name, n in ares['seam_owned'].items()}
        if declared != dict(seam_by_file):
            raise TrackerError('%s: seam_owned %s disagrees with %s: %s'
                               % (a.ares_summary, declared, a.overlap, dict(seam_by_file)))
    if a.ares_tree:
        if not os.path.isdir(a.ares_tree):
            raise TrackerError('no Ares checkout at %s' % a.ares_tree)
        tree_total, tree_files, tree_sha, tree_revision = read_ares_tree(a.ares_tree)
        if ares and (tree_total != ares.get('total') or tree_files != ares.get('files')):
            message = ('%s is stale: %d rows in %s, not %s'
                       % (a.ares_summary, tree_total, a.ares_tree, ares.get('total')))
            if not a.write:
                raise TrackerError(message + '; rerun with --write')
        if ares and ares.get('fixups_sha256') and tree_sha != ares['fixups_sha256']:
            message = ('%s: fixups.json SHA-256 is %s, not %s'
                       % (a.ares_summary, tree_sha, ares['fixups_sha256']))
            if not a.write:
                raise TrackerError(message + '; rerun with --write')
        if ares and ares.get('revision') and tree_revision and tree_revision != ares['revision']:
            message = ('%s: revision is %s, not %s' % (a.ares_summary, tree_revision, ares['revision']))
            if not a.write:
                raise TrackerError(message + '; rerun with --write')
        if a.write:
            if not tree_revision:
                raise TrackerError('cannot record the Ares revision: %s is not a git checkout'
                                   % a.ares_tree)
            written = {'about': ares.get('about', '') if ares else '',
                       'revision': tree_revision,
                       'fixups_sha256': tree_sha,
                       'total': tree_total,
                       'files': tree_files,
                       'seam_owned': dict(sorted(seam_by_file.items()))}
            with open(a.ares_summary, 'w', encoding='utf-8', newline='\n') as f:
                json.dump(written, f, indent=1)
                f.write('\n')
            ares = written

    # ---- the report
    out = []
    def line(text=''):
        out.append(text)

    line('# Extension hook status')
    line()
    line('Generated by `tools/phobos_map.py` from `phobos/hooks.json` (the pinned Phobos checkout\'s')
    line('hook sites), `phobos/hook-status.json` (per-site evidence), `phobos/feature-status.json`')
    line('(the feature evidence matrix) and `ares/fixups-summary.json` (the pinned Ares tree).')
    line('Rerun it after every batch; never edit this file by hand.')
    line()
    line('Phobos revision: `%s`' % phobos_revision(a.phobos, features_data.get('phobos_revision')
                                                    or inventory_revision))
    if ares and ares.get('revision'):
        line()
        line('Ares revision: `%s`' % ares['revision'])
    line()
    line('## Summary')
    line()
    line('| metric | hooks |')
    line('|---|---:|')
    for label in ('total', 'addresses', 'shared_addresses', 'hooks_at_shared_addresses',
                  'mapped_by_tool', 'unresolved_by_tool', 'remaining'):
        line('| %s | %d |' % (label, metrics[label]))
    line('| name agrees with the mapped symbol | %d |' % agrees)
    line('| name differs (needs a look) | %d |' % differs)
    line()
    line('### Exclusive states (each hook is in exactly one; they sum to the total)')
    line()
    line('| state | hooks |')
    line('|---|---:|')
    for state in HOOK_STATES:
        line('| %s | %d |' % (state, exclusive[state]))
    line('| **total** | **%d** |' % total)
    line()
    line('### Cumulative milestones (at least this state)')
    line()
    line('| milestone | hooks |')
    line('|---|---:|')
    for state in HOOK_LADDER:
        line('| %s or better | %d |' % (state, cumulative[state]))
    line()
    line('The states are mutually exclusive; the milestones are cumulative and nest. A mapped')
    line('address is a known location, not progress: `implemented` needs our code for that hook\'s')
    line('behaviour, `integrated` that it is wired into the generated engine, `host_tested` a host')
    line('regression test, and `gameplay_validated` a real gameplay run. Compilation never counts')
    line('past integrated. `remaining` is the hooks still at `mapped` only; `unsupported` is its')
    line('own state and is not remaining.')
    line()
    line('Blocked: %d (see the reason/impact columns)' % sum(1 for r in hook_rows if r['reason']))
    line()
    line('## Shared addresses (several hook sites at one address)')
    line()
    if shared:
        line('A status or note attaches to a site; a legacy address entry is inherited by every')
        line('site at that address and a site entry overrides it field by field.')
        line()
        by_address = collections.defaultdict(list)
        for r in hook_rows:
            by_address[r['address']].append(r)
        for address in sorted(by_address, key=lambda x: (-len(by_address[x]), x)):
            rows = by_address[address]
            if len(rows) < 2:
                continue
            line('### %s (%d sites)' % (address, len(rows)))
            line()
            for r in rows:
                line('- `%s:%d` %s `%s` - %s' % (r['file'], r['line'], r['kind'],
                                                 r['name'] or '(unnamed)', r['status']))
            address_entry = entries.get(address, {})
            if address_entry:
                line('- inherited address entry: status `%s`%s' % (
                    address_entry.get('status', '-'),
                    '; note: %s' % address_entry['note'] if address_entry.get('note') else ''))
            line()
    else:
        line('None.')
        line()
    line('## Subsystems (Phobos source modules)')
    line()
    line('| module | hooks | mapped | manual | implemented | integrated | host tested | gameplay validated | unsupported | remaining | features of ours |')
    line('|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|')
    for module, m in sorted(modules.items(), key=lambda kv: (-kv[1]['total'], kv[0])):
        states = m['states']
        names = [f['status'] for f in module_features.get(module, [])]
        counts = []
        for state in FEATURE_STATES:
            n = names.count(state)
            if n:
                counts.append('%d %s' % (n, state))
        line('| %s | %d | %d | %d | %d | %d | %d | %d | %d | %d | %s |' % (
            module, m['total'], m['mapped'], m['manual'], states['implemented'],
            states['integrated'], states['host_tested'], states['gameplay_validated'],
            states['unsupported'], states['mapped'], ', '.join(counts) if counts else '-'))
    line()
    line('## Features (evidence matrix)')
    line()
    feature_exclusive = collections.Counter(f['status'] for f in features)
    line('| feature state | features |')
    line('|---|---:|')
    for state in FEATURE_STATES:
        line('| %s | %d |' % (state, feature_exclusive[state]))
    line()
    line('| layer | feature | status | inherited | seam owner | Phobos/Ares modules | our source | tests | limitations |')
    line('|---|---|---|---|---|---|---|---|---|')
    for feature in sorted(features, key=lambda f: (f['layer'], f['name'])):
        line('| %s | %s | %s | %s | %s | %s | %s | %s | %s |' % (
            feature['layer'], cell(feature['name']), feature['status'],
            feature['inherited'] or '-', feature['seam_owner'] or '-',
            ' '.join('`%s`' % x for x in feature['modules']) or '-',
            ' '.join('`%s`' % x for x in feature['evidence']) or '-',
            ' '.join('`%s`' % x for x in feature['tests']) or '-',
            cell(feature['limitations']) or '-'))
    line()
    line('A feature state is not a hook count: it says what a subsystem can do, while the hook')
    line('table below says what is known about each individual site. No feature is')
    line('`gameplay_validated` until a real gameplay run proves it. `inherited` names the')
    line('upstream layer whose behaviour a row relies on (Ares functionality is tracked')
    line('separately from what we implement); `seam owner` names the shared seam that owns a')
    line('row both extensions would otherwise patch.')
    line()
    line('## Upstream family inventory (complete, from the pinned sources)')
    line()
    line('Every family of the pinned upstream sources is listed, with its hook count and our')
    line('status for it (default: `remaining`). A family status is the most specific matching')
    line('feature row; it is never a claim that the whole family is implemented.')
    line()
    line('### Phobos families (%d)' % len(phobos_families))
    line()
    line('| family | hooks | status | inherited | feature |')
    line('|---|---:|---|---|---|')
    for family, count in sorted(phobos_families.items(), key=lambda kv: (-kv[1], kv[0])):
        matches = phobos_family_features(family)
        feature = feature_status_of(matches)
        line('| %s | %d | %s | %s | %s |' % (
            family, count, feature['status'] if feature else 'remaining',
            (feature['inherited'] or '-') if feature else '-',
            cell(feature_names(matches)) if matches else '-'))
    line()
    line('Total: %d hooks in %d Phobos families.' % (total, len(phobos_families)))
    line()
    line('### Ares families (src/ares_hooks.h, %d)' % len(ares_families))
    line()
    if ares_families:
        line('`api` counts the declarations, macros and definitions of that family in')
        line('ares_hooks.h (an API surface, not a hook count); the fixup rows are counted by')
        line('source file in the Ares section below.')
        line()
        line('| family | api | status | inherited | seam owner |')
        line('|---|---:|---|---|---|')
        for family, api in sorted(ares_families.items(), key=lambda kv: (-kv[1], kv[0])):
            matches = ares_family_features(family)
            feature = feature_status_of(matches)
            line('| %s | %d | %s | %s | %s |' % (
                family, api, feature['status'] if feature else 'remaining',
                (feature['inherited'] or 'ares') if feature else 'ares',
                (feature['seam_owner'] or '-') if feature else '-'))
        line()
        line('Total: %d Ares families.' % len(ares_families))
    else:
        line('No Ares family inventory at `%s`.' % a.ares_families)
    line()
    line('## Ares (the pinned extension tree)')
    line()
    if ares:
        seam = sum(seam_by_file.values())
        line('Ares revision: `%s` (fixups.json SHA-256 `%s`)' % (ares.get('revision', '?'),
                                                                ares.get('fixups_sha256', '?')))
        line()
        line('| metric | rows |')
        line('|---|---:|')
        line('| source-level fixup rows | %d |' % ares.get('total', 0))
        line('| source files | %d |' % len(ares.get('files', {})))
        line('| rows owned by our shared seams | %d |' % seam)
        line('| remaining (not ported) | %d |' % (ares.get('total', 0) - seam))
        if audit:
            counts = audit.get('counts', {})
            line('| rows classified as inherited (Ares implements the behaviour) | %d |'
                 % counts.get('inherited', 0))
            line('| rows classified as seam-owned | %d |' % counts.get('seam-owned', 0))
            line('| rows classified as missing integration | %d |' % counts.get('missing-integration', 0))
            line('| rows classified as behavioural failure | %d |' % counts.get('behavioural-failure', 0))
        line()
        line('| Ares source file | rows | owned by our seams |')
        line('|---|---:|---:|')
        for name, count in sorted(ares.get('files', {}).items(), key=lambda kv: (-kv[1], kv[0])):
            line('| %s | %d | %d |' % (name, count, seam_by_file.get(name, 0)))
        line()
        if owners:
            line('| seam owner | rows | files |')
            line('|---|---:|---|')
            for owner, entry in owners.items():
                line('| %s | %d | %s |' % (
                    cell(owner), entry['rows'],
                    ', '.join('%s (%d)' % (name, n) for name, n in
                              sorted(entry['files'].items(), key=lambda kv: (-kv[1], kv[0])))))
            line()
        line('Ownership is `yr/ext_overlap.json`: one seam owns each shared row, so the Ares tree\'s')
        line('row is dropped and ours applies instead. Owning a row is integration, not test:')
        line('the Ares feature rows above carry what has actually been exercised.')
    else:
        line('No Ares summary at `%s`.' % shown(a.ares_summary))
    line()
    line('## Sidecar entries that match no site')
    line()
    unmatched = []
    for key in sorted(entries):
        if '|' in key:
            if key not in used_sites:
                unmatched.append(key)
        elif key not in used_addresses:
            unmatched.append(key)
    if unmatched:
        line('These entries (a pin changed, or a site was renamed) are kept visible so their')
        line('notes are not lost:')
        line()
        for key in unmatched:
            state = entries[key]
            line('- `%s`: status `%s`%s%s' % (
                key, state.get('status', '-'),
                '; note: %s' % state['note'] if state.get('note') else '',
                '; reason: %s' % state['reason'] if state.get('reason') else ''))
        line()
    else:
        line('None: every sidecar entry matches a site.')
        line()
    line('## Hooks')
    line()
    line('| address | kind | name | phobos file:line | mapped to | offset | check | status | inherited | seam owner | reason | impact |')
    line('|---|---|---|---|---|---:|---|---|---|---|---|---|')
    for r in hook_rows:
        line('| %s | %s | %s | %s:%d | %s | %d | %s | %s | %s | %s | %s | %s |' % (
            r['address'], r['kind'], cell(r['name']), r['file'], r['line'],
            cell(r['detail'] or '-'), r['offset'], r['check'], r['status'],
            r['inherited'] or '-', cell(r['seam_owner']) or '-', cell(r['reason']) or '-',
            cell(r['impact']) or '-'))
    text = '\n'.join(out) + '\n'

    if a.check:
        try:
            with open(a.out, encoding='utf-8') as f:
                committed = f.read()
        except OSError:
            committed = None
        if committed != text:
            raise TrackerError('%s is stale: rerun tools/phobos_map.py and commit it' % a.out)
        print('%s is up to date' % a.out)
        return 0
    with open(a.out, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    for label in ('total', 'addresses', 'shared_addresses', 'mapped_by_tool',
                  'unresolved_by_tool', 'implemented', 'integrated', 'host_tested',
                  'gameplay_validated', 'unsupported', 'remaining'):
        print('%-16s %d' % (label, metrics.get(label, exclusive[label] if label in exclusive else 0)))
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
    try:
        sys.exit(main())
    except TrackerError as error:
        print('error: %s' % error, file=sys.stderr)
        sys.exit(1)
