#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Class-C converter: function-entry/return hooks.

For every class-C site (phobos/hooks.json, classified by
tools/phobos_census.py: kind jump, function_jump or apply) this reads the
Phobos source around the site, extracts the jump/patch macro and its arguments,
resolves the target function in the reconstructed engine (vendor/ra2-decomp)
from the hook name, and checks the anchor against the pinned Ares rows.

It never guesses: a site whose macro or anchor cannot be read is masked and
listed. It never edits yr/fixups.json - the proposed rows are in the JSON.

Outputs (deterministic):
  yr/generated/function_hooks.json
  yr/generated/function_hooks.md

Local/agent tool: needs the pinned Phobos checkout (.reference/Phobos).

    python3 tools/function_hooks_converter.py [--check]
"""
import argparse
import bisect
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ext_lifecycle_converter  # noqa: E402
import ini_converter  # noqa: E402
import phobos_census  # noqa: E402

ROOT = ini_converter.ROOT
PHOBOS = ini_converter.PHOBOS
OUT_JSON = ROOT / 'yr/generated/function_hooks.json'
OUT_MD = ROOT / 'yr/generated/function_hooks.md'

# DEFINE_JUMP(LJMP, 0x..., 0x...);  DEFINE_FUNCTION_JUMP(CALL, 0x..., Func);
MACRO = re.compile(r'DEFINE_(JUMP|FUNCTION_JUMP|HOOK\w*|NAKED_HOOK|PATCH\w*)\s*\(([^;]*)\)\s*;', re.S)


def load_symbol_regions():
    """([addresses], [source files]) from vendor/ra2-rebuild/symbols.tsv."""
    addresses, sources = [], []
    path = ROOT / 'vendor/ra2-rebuild/symbols.tsv'
    if not path.exists():
        return addresses, sources
    for line in path.read_text(encoding='utf-8', errors='replace').splitlines():
        if not line or line.startswith('#'):
            continue
        parts = line.split('\t')
        if parts[0] != 'region' or len(parts) < 5:
            continue
        try:
            addresses.append(int(parts[1], 16))
        except ValueError:
            continue
        sources.append(parts[4])
    order = sorted(range(len(addresses)), key=lambda i: addresses[i])
    return [addresses[i] for i in order], [sources[i] for i in order]


def enclosing_function(source, address, starts_cache):
    """(decomp file, function) holding `address`, from its FUNCTION markers."""
    name = Path(source).name
    path = ini_converter.DECOMP / name
    if not path.exists():
        matches = sorted(ini_converter.DECOMP.glob('**/' + name))
        if not matches:
            return None
        path = matches[0]
    if path not in starts_cache:
        text = ini_converter.source_text(str(path))
        starts_cache[path] = [(int(m.group(1), 16), m.group(2).strip())
                              for m in re.finditer(r'// FUNCTION: GAMEMD 0x([0-9A-Fa-f]+)(?: SYMBOL)?\n([^\n]*)', text)]
    best = None
    for start, declaration in starts_cache[path]:
        if start <= address:
            best = (start, declaration)
        else:
            break
    if not best or '::' not in best[1]:
        return None
    function = best[1].split('(')[0].split('::')[-1].strip().lstrip('~')
    if not function:
        return None
    try:
        name = str(path.relative_to(ROOT)).replace('\\', '/')
    except ValueError:
        name = path.name
    return (name, function)
    """{address: (decomp file, function name)} from the `// FUNCTION: GAMEMD`
    comments, so a jump's engine location resolves to the real function."""
def load_decomp_functions():
    mapping = {}
    for source in ini_converter.decomp_source_paths(str(ini_converter.DECOMP)):
        text = ini_converter.source_text(str(source))
        for match in re.finditer(r'// FUNCTION: GAMEMD 0x([0-9A-Fa-f]+)(?: SYMBOL)?\n([^\n]*)', text):
            address = int(match.group(1), 16)
            declaration = match.group(2).strip()
            function = ''
            if '::' in declaration:
                head = declaration.split('(')[0]
                function = head.split('::')[-1].strip().lstrip('~')
            mapping[address] = (str(source.relative_to(ROOT)).replace('\\', '/'), function)
    return mapping


def macro_near(text, line, address):
    """The macro whose arguments name the site's address, near the line."""
    lines = text.split('\n')
    wanted = ('0x%X' % address).upper()
    for width in (0, 1, 2):
        chunk = '\n'.join(lines[max(0, line - 1 - width):line + width])
        for match in MACRO.finditer(chunk):
            args = [part.strip() for part in match.group(2).split(',')]
            if any(arg.upper() == wanted for arg in args):
                return match.group(1), args
    return None, []


def classify_macro(macro, args):
    """entry / return / apply, or None when the macro says nothing certain."""
    if macro == 'JUMP':
        kind = args[0].upper() if args else ''
        return 'return' if kind in ('RET', 'RETN') else 'entry'
    if macro == 'FUNCTION_JUMP':
        return 'entry'
    if macro in ('NAKED_HOOK',) or (macro or '').startswith('HOOK'):
        return 'return'
    if (macro or '').startswith('PATCH'):
        return 'apply'
    return None


def convert(ares_rows):
    results = []
    decomp_functions = load_decomp_functions()
    region_addresses, region_sources = load_symbol_regions()
    starts_cache = {}
    for site in phobos_census.load_sites():
        if phobos_census.classify(site) != 'C':
            continue
        _address, kind, name, phobos_file, line = site
        source = PHOBOS / phobos_file
        entry = {'hook': name, 'phobos_file': phobos_file, 'line': line, 'site_kind': kind,
                 'macro': '', 'macro_kind': None, 'target': '', 'anchor': None,
                 'ares_collisions': [], 'masked': []}
        if not source.exists():
            entry['masked'].append('the Phobos source is missing')
            results.append(entry)
            continue
        macro, args = macro_near(source.read_text(encoding='latin-1'), line, _address)
        entry['macro'] = macro or ''
        entry['macro_kind'] = classify_macro(macro, args)
        if macro:
            # The address argument, and the target when the macro names one.
            addresses = [arg for arg in args if arg.lower().startswith('0x')]
            if addresses:
                entry['target'] = addresses[-1]
                entry['engine_location'] = addresses[0]
            if entry['macro_kind'] is None:
                entry['masked'].append('the macro kind is not certain (%s)' % macro)
        else:
            entry['masked'].append('no jump/patch macro around the site')
        anchor = None
        location = entry.get('engine_location', '')
        if location:
            try:
                address = int(location, 16)
            except ValueError:
                address = None
            if address is not None:
                source = None
                if region_addresses:
                    index = bisect.bisect_right(region_addresses, address) - 1
                    if index >= 0:
                        source = region_sources[index]
                if source:
                    anchor = enclosing_function(source, address, starts_cache)
                if not anchor:
                    anchor = decomp_functions.get(address)
            if anchor and not anchor[1]:
                entry['masked'].append('the decomp function at %s has no parsed name' % location)
                anchor = None
        if not anchor and name:
            anchor = ext_lifecycle_converter.engine_anchor(name)
        if anchor:
            entry['anchor'] = {'file': anchor[0], 'function': anchor[1]}
            entry['ares_collisions'] = ext_lifecycle_converter.ares_collisions(anchor, ares_rows)
        else:
            entry['masked'].append('no unique anchor in vendor/ra2-decomp')
        results.append(entry)
    return results


def render(results):
    counts = {}
    for entry in results:
        key = entry['macro_kind'] or 'unknown'
        counts[key] = counts.get(key, 0) + 1
    anchored = sum(1 for r in results if r['anchor'])
    colliding = sum(1 for r in results if r['ares_collisions'])
    masked = sum(len(r['masked']) for r in results)
    lines = ['# Class-C converter report (function-entry/return hooks)', '',
             'Generated by `tools/function_hooks_converter.py` from the pinned Phobos',
             'source and `phobos/hooks.json`.', '',
             '| sites | anchored | colliding with Ares | masked inputs | entry | return | apply | unknown |',
             '|---:|---:|---:|---:|---:|---:|---:|---:|',
             '| %d | %d | %d | %d | %d | %d | %d | %d |'
             % (len(results), anchored, colliding, masked, counts.get('entry', 0), counts.get('return', 0),
                counts.get('apply', 0), counts.get('unknown', 0)), '',
             'A masked input is never guessed: the feature waits for the missing input.', '']
    for entry in results:
        if not entry['masked'] and not entry['ares_collisions']:
            continue
        lines.append('## %s' % entry['hook'])
        lines.append('')
        lines.append('Phobos `%s:%d` - kind `%s`, macro `%s`'
                     % (entry['phobos_file'], entry['line'], entry['site_kind'], entry['macro'] or '?'))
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
        raise SystemExit('function_hooks_converter: the pinned Phobos checkout is missing (.reference/Phobos)')
    ares_rows = []
    if Path(args.ares_fixups).exists():
        ares_rows = json.loads(Path(args.ares_fixups).read_text(encoding='utf-8'))['fixups']
    results = convert(ares_rows)
    payload = json.dumps({'about': 'yr/generated/function_hooks.json; regenerate with tools/function_hooks_converter.py',
                          'sites': results}, indent=1, ensure_ascii=False) + '\n'
    report = render(results)
    if args.check:
        if not OUT_JSON.exists() or OUT_JSON.read_text(encoding='utf-8') != payload:
            raise SystemExit('function_hooks_converter: %s is stale' % OUT_JSON.relative_to(ROOT))
        if not OUT_MD.exists() or OUT_MD.read_text(encoding='utf-8') != report:
            raise SystemExit('function_hooks_converter: %s is stale' % OUT_MD.relative_to(ROOT))
        print('function_hooks_converter: up to date')
        return
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(payload, encoding='utf-8')
    OUT_MD.write_text(report, encoding='utf-8')
    print('function_hooks_converter: %d class-C sites, %d anchored, %d masked'
          % (len(results), sum(1 for r in results if r['anchor']), sum(len(r['masked']) for r in results)))


if __name__ == '__main__':
    main()
