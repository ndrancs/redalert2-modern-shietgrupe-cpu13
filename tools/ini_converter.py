#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Class-A converter: the INI reads of the pinned Phobos source.

For every class-A hook site (phobos/hooks.json, classified by
tools/phobos_census.py) this finds the Phobos function body, extracts the
`this->FIELD.Read[<T>](exINI, pSection, "Key")` reads, resolves FIELD's declared
type from the same module's Body.h, resolves an anchor in the reconstructed
engine (vendor/ra2-decomp), and checks the anchor against the pinned Ares fixup
rows. It never guesses: an input it cannot supply masks the feature and is
listed in the report.

Outputs (deterministic):
  yr/generated/ini_fields.json  the machine-readable result, per site
  yr/generated/ini_fields.md    the report: emitted / masked / collisions

This is a local/agent tool: it needs the pinned Phobos checkout
(.reference/Phobos), which CI does not have. It never edits yr/fixups.json -
proposed rows are in the JSON for the lead to apply.

    python3 tools/ini_converter.py [--check]
"""
import argparse
from functools import lru_cache
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import phobos_census  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
PHOBOS = ROOT / '.reference/Phobos'
DECOMP = ROOT / 'vendor/ra2-decomp/src'
DECOMP_INCLUDE = ROOT / 'vendor/ra2-decomp/include'
ARES_FIXUPS = Path(r'E:\Temp\ra2yr-ares-2bbe99d\fixups.json')
OUT_JSON = ROOT / 'yr/generated/ini_fields.json'
OUT_MD = ROOT / 'yr/generated/ini_fields.md'


@lru_cache(maxsize=8)
def decomp_source_paths(root):
    """Sorted native source paths, cached per checkout for one converter run."""
    return tuple(sorted(Path(root).glob('**/*.cpp')))


@lru_cache(maxsize=512)
def source_text(path):
    """Read an immutable pinned source snapshot once across converter passes."""
    return Path(path).read_text(encoding='latin-1')

# this->Field.Read(exINI, pSection, "Key");  (also Read<true>(...))
READ = re.compile(r'this->(\w+)\.Read(?:<([^>]*)>)?\(\s*exINI\s*,\s*pSection\s*,\s*"([^"]+)"\s*\)')
# Valueable<int> FieldName;  Nullable<bool> Field;  Valueable<Vector3D<int>> F;
FIELD_DECL = re.compile(r'\b(Valueable|Nullable|ValueableIdx)\s*<\s*([^;>]+(?:<[^;>]*>)?)\s*>\s*(\w+)\s*;')

# Anchors the generic seam cannot serve: the reason is reported instead of a
# row (found by the NDK compile: ScenarioClass has no Name()).
UNSUPPORTED_ANCHORS = {
    ('vendor/ra2-decomp/src/scenario.cpp', 'Read_INI'): 'ScenarioClass has no Name(): its INI is not one type section',
}


def enclosing_hook(text, line):
    """The DEFINE_HOOK block containing `line` (1-based), or None."""
    starts = [m.start() for m in re.finditer(r'DEFINE_HOOK', text)]
    if not starts:
        return None
    offset = sum(len(part) + 1 for part in text.split('\n')[:line - 1])
    begin = max((s for s in starts if s <= offset), default=None)
    if begin is None:
        return None
    end = text.find('}', offset)
    end = len(text) if end < 0 else end + 1
    return text[begin:end]


def hook_name(block):
    match = re.search(r'DEFINE_HOOK\w*\([^,]+,\s*(\w+)', block)
    return match.group(1) if match else ''


def module_dir(phobos_file):
    """src/Ext/BulletType/Body.cpp -> src/Ext/BulletType."""
    return str(Path(phobos_file).parent).replace('\\', '/')


def field_types(module):
    """{field: 'Valueable<type>'} from the module's Body.h (or any header there)."""
    types = {}
    folder = PHOBOS / module
    if not folder.is_dir():
        return types
    for header in sorted(folder.glob('*.h')):
        text = header.read_text(encoding='latin-1')
        for match in FIELD_DECL.finditer(text):
            types[match.group(3)] = '%s<%s>' % (match.group(1), match.group(2).strip())
    return types


def decomp_anchor(hook):
    """(file, function) of the engine function a hook name maps to, or None.

    Tries Class::Function with the name's segments, and the INI synonyms
    ReadINI/LoadFromINI -> Read_INI, requiring exactly one source match.
    """
    parts = hook.split('_')
    for cut in range(len(parts), 1, -1):
        klass = '_'.join(parts[:cut - 1])
        func = '_'.join(parts[cut - 1:])
        for candidate in (func, func.replace('LoadFromINI', 'Read_INI').replace('ReadINI', 'Read_INI')):
            token = '%s::%s' % (klass, candidate)
            hits = []
            for source in decomp_source_paths(str(DECOMP)):
                text = source_text(str(source))
                if token in text:
                    hits.append((str(source.relative_to(ROOT)).replace('\\', '/'), candidate))
            if len(hits) == 1:
                return hits[0]
    return None


def function_span(source, function):
    text = source_text(str(ROOT / source))
    at = text.find('::' + function)
    if at < 0:
        return ''
    start = text.rfind('\n', 0, at) + 1
    end = text.find('// FUNCTION', at)
    return text[start:] if end < 0 else text[start:end]


def function_head(source, function):
    """The declaration line and opening brace of a decomp function, or None."""
    text = source_text(str(ROOT / source)).replace('\r\n', '\n')
    match = re.search(r'\n([^\n]*::' + re.escape(function) + r'\s*\([^\n]*\))\s*\n\{\n', text)
    return match.group(0)[1:] if match else None


def ares_collisions(source, function, ares_rows):
    span = function_span(source, function)
    if not span:
        return []
    return [index for index, row in enumerate(ares_rows)
            if row.get('file', '').replace('\\', '/') == source and row.get('old') and row['old'] in span]


def function_body(text, open_brace):
    """The text of a function body from its opening brace (brace-counted)."""
    depth = 0
    for at in range(open_brace, len(text)):
        if text[at] == '{':
            depth += 1
        elif text[at] == '}':
            depth -= 1
            if depth == 0:
                return text[open_brace:at + 1]
    return text[open_brace:]


def followed_bodies(text, block, depth=2):
    """The bodies of the functions the block calls (Class::Func -> Func), one
    or two levels deep, so a hook that only forwards to an Ext method is read."""
    found = [block]
    frontier = [block]
    seen = set()
    for _ in range(depth):
        next_frontier = []
        for chunk in frontier:
            for match in re.finditer(r'[.:](\w+)\s*\(', chunk):
                name = match.group(1)
                if name in seen:
                    continue
                seen.add(name)
                definition = re.search(r'\n[\w:<>\s\*&]*::' + re.escape(name) + r'\s*\([^;{]*\)\s*\{', text)
                if not definition:
                    # ExtMap.LoadFromINI forwards to LoadFromINIFile: follow the
                    # INI-load family of the same name prefix.
                    definition = re.search(r'\n[\w:<>\s\*&]*::' + re.escape(name) + r'\w*\s*\([^;{]*\)\s*\{', text)
                if definition:
                    brace = text.index('{', definition.start())
                    body = function_body(text, brace)
                    found.append(body)
                    next_frontier.append(body)
        frontier = next_frontier
    return found


def convert(ares_rows):
    sites = phobos_census.load_sites()
    results = []
    proposed_anchors = {}
    for site in sites:
        if phobos_census.classify(site) != 'A':
            continue
        _address, _kind, name, phobos_file, line = site
        source = PHOBOS / phobos_file
        entry = {'hook': name, 'phobos_file': phobos_file, 'line': line, 'anchor': None,
                 'reads': [], 'masked': [], 'ares_collisions': [], 'proposal': None}
        if not source.exists():
            entry['masked'].append('the Phobos source is missing')
            results.append(entry)
            continue
        block = enclosing_hook(source.read_text(encoding='latin-1'), line)
        if not block:
            entry['masked'].append('no DEFINE_HOOK block around the site')
            results.append(entry)
            continue
        types = field_types(module_dir(phobos_file))
        for chunk in followed_bodies(source.read_text(encoding='latin-1'), block):
            for match in READ.finditer(chunk):
                field, template, key = match.group(1), match.group(2), match.group(3)
                declared = types.get(field)
                if not declared:
                    entry['masked'].append('%s: its declared type is not in the module header' % field)
                    continue
                if any(read['field'] == field and read['key'] == key for read in entry['reads']):
                    continue
                entry['reads'].append({'field': field, 'key': key, 'declared': declared,
                                       'template': template or ''})
        if not entry['reads']:
            entry['masked'].append('no simple this->FIELD.Read(exINI, pSection, "Key") read')
        anchor = decomp_anchor(name)
        if anchor:
            entry['anchor'] = {'file': anchor[0], 'function': anchor[1]}
            entry['ares_collisions'] = ares_collisions(anchor[0], anchor[1], ares_rows)
            key = (anchor[0], anchor[1])
            if key in UNSUPPORTED_ANCHORS:
                entry['masked'].append(UNSUPPORTED_ANCHORS[key])
            elif key in proposed_anchors:
                # One seam dumps the whole INI section: a second row at the same
                # function would be redundant (the first hook already covers it).
                entry['masked'].append('the anchor %s %s is already proposed by %s'
                                       % (anchor[0], anchor[1], proposed_anchors[key]))
            else:
                head = function_head(anchor[0], anchor[1])
                if not head:
                    entry['masked'].append('the anchor function head is not a plain declaration')
                elif ((ROOT / anchor[0]).read_text(encoding='latin-1').replace('\r\n', '\n').count(head) != 1):
                    entry['masked'].append('the anchor function head is not unique')
                else:
                    proposed_anchors[key] = name
                    entry['proposal'] = {
                        'file': anchor[0],
                        'old': head,
                        'new': head + ('\t{ extern void YR_Ext_Ini_Loaded(void *, char const *, void *); '
                                       'YR_Ext_Ini_Loaded(this, Name(), &ini); }\n'),
                    }
        else:
            entry['masked'].append('no unique anchor in vendor/ra2-decomp')
        results.append(entry)
    return results


def render(results):
    emitted = sum(len(r['reads']) for r in results)
    anchored = sum(1 for r in results if r['anchor'])
    colliding = sum(1 for r in results if r['ares_collisions'])
    proposed = sum(1 for r in results if r.get('proposal'))
    masked = sum(len(r['masked']) for r in results)
    lines = ['# Class-A converter report (INI reads)', '',
             'Generated by `tools/ini_converter.py` from the pinned Phobos source',
             '(`.reference/Phobos`, pin 6878a49) and `phobos/hooks.json`.', '',
             '| sites | INI reads emitted | sites with an engine anchor | proposed fixup rows | sites colliding with Ares | masked inputs |',
             '|---:|---:|---:|---:|---:|---:|',
             '| %d | %d | %d | %d | %d | %d |' % (len(results), emitted, anchored, proposed, colliding, masked), '',
             'A masked input is never guessed: the feature waits for the missing input.', '']
    for entry in results:
        if not entry['reads'] and not entry['masked']:
            continue
        lines.append('## %s' % entry['hook'])
        lines.append('')
        lines.append('Phobos `%s:%d`' % (entry['phobos_file'], entry['line']))
        if entry['anchor']:
            lines.append('Anchor `%s` `%s`' % (entry['anchor']['file'], entry['anchor']['function']))
        if entry['ares_collisions']:
            lines.append('Ares collision: fixup indices %s (STOP: owner decision)' % entry['ares_collisions'])
        for read in entry['reads']:
            lines.append('- `%s` <- `%s` (%s)' % (read['key'], read['field'], read['declared']))
        for reason in entry['masked']:
            lines.append('- masked: %s' % reason)
        lines.append('')
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check', action='store_true', help='fail when the generated files are stale')
    parser.add_argument('--ares-fixups', default=str(ARES_FIXUPS))
    args = parser.parse_args()
    if not PHOBOS.is_dir():
        raise SystemExit('ini_converter: the pinned Phobos checkout is missing (.reference/Phobos)')
    ares_rows = []
    if Path(args.ares_fixups).exists():
        ares_rows = json.loads(Path(args.ares_fixups).read_text(encoding='utf-8'))['fixups']
    results = convert(ares_rows)
    payload = json.dumps({'about': 'docs: the class-A INI converter output; regenerate with tools/ini_converter.py',
                          'sites': results}, indent=1, ensure_ascii=False) + '\n'
    report = render(results)
    if args.check:
        if not OUT_JSON.exists() or OUT_JSON.read_text(encoding='utf-8') != payload:
            raise SystemExit('ini_converter: yr/generated/ini_fields.json is stale')
        if not OUT_MD.exists() or OUT_MD.read_text(encoding='utf-8') != report:
            raise SystemExit('ini_converter: yr/generated/ini_fields.md is stale')
        print('ini_converter: up to date')
        return
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(payload, encoding='utf-8')
    OUT_MD.write_text(report, encoding='utf-8')
    print('ini_converter: %d class-A sites, %d reads, %d masked'
          % (len(results), sum(len(r['reads']) for r in results), sum(len(r['masked']) for r in results)))


if __name__ == '__main__':
    main()
