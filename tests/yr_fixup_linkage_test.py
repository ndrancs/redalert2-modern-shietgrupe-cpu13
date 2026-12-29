#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify every Yr_Mod_* / YR_Ext_* extern declaration in yr/fixups.json
has a matching definition in yr/glue/*.cpp with identical C vs C++ linkage.

Under RA2_NATIVE_LINK_CLOSURE, an extern "C" vs C++ linkage mismatch causes
the symbol to link silently to an aborting trap at runtime.
"""
import json
import pathlib
import re
import sys


REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
FIXUPS_PATH = REPO_ROOT / "yr" / "fixups.json"
GLUE_DIR = REPO_ROOT / "yr" / "glue"

COMMENT_RE = re.compile(r"//[^\n]*|/\*.*?\*/", re.DOTALL)
STRING_RE = re.compile(r'"(?:\\.|[^"\\])*"')

# Matches extern "C" <ret> <name>( ... ) or extern <ret> <name>( ... )
EXTERN_DECL_RE = re.compile(
    r'\bextern\s+("C"\s+)?(?:const\s+)?[A-Za-z_][\w:<>\s\*&]*?\b((?:Yr_Mod|YR_Ext)_[A-Za-z0-9_]+)\s*\('
)

# Matches function definition header in yr/glue/*.cpp (not ending with ';')
FUNC_DEF_RE = re.compile(
    r'(?m)^[ \t]*(?:(extern\s+"C")\s+)?(?:static\s+|inline\s+)?'
    r'(?:const\s+)?[A-Za-z_][\w:<>\s\*&]*?\b((?:Yr_Mod|YR_Ext)_[A-Za-z0-9_]+)\s*\([^;{}]*?\)\s*(?:const\s*)?\{'
)


def strip_comments(text: str) -> str:
    return COMMENT_RE.sub(lambda m: "\n" * m.group(0).count("\n"), text)


def parse_fixup_decls(fixups_path: pathlib.Path):
    data = json.loads(fixups_path.read_text(encoding="utf-8"))
    rows = data if isinstance(data, list) else data.get("fixups", data.get("patches", []))
    decls = {}  # sym -> set of ("C"|"CPP")
    for idx, row in enumerate(rows):
        new_text = row.get("new")
        if not isinstance(new_text, str):
            continue
        cleaned = strip_comments(new_text)
        # Also detect extern "C" { ... } blocks inside fixup text
        pos = 0
        c_block_ranges = []
        for m in re.finditer(r'extern\s+"C"\s*\{', cleaned):
            start = m.end()
            depth = 1
            i = start
            while i < len(cleaned) and depth > 0:
                if cleaned[i] == "{":
                    depth += 1
                elif cleaned[i] == "}":
                    depth -= 1
                i += 1
            c_block_ranges.append((start, i))
        for m in EXTERN_DECL_RE.finditer(cleaned):
            is_c = bool(m.group(1))
            if not is_c:
                for s, e in c_block_ranges:
                    if s <= m.start() < e:
                        is_c = True
                        break
            sym = m.group(2)
            linkage = "C" if is_c else "CPP"
            decls.setdefault(sym, set()).add((linkage, f"row#{idx} ({row.get('file', '?')})"))
    return decls


def parse_glue_defs(glue_dir: pathlib.Path):
    defs = {}  # sym -> list of (linkage, location)
    for cpp in sorted(glue_dir.glob("*.cpp")):
        raw = cpp.read_text(encoding="utf-8", errors="replace")
        cleaned = strip_comments(raw)
        # Track brace depth and extern "C" { ... } blocks accurately (ignoring strings)
        masked = STRING_RE.sub(lambda m: '"' + " " * (len(m.group(0)) - 2) + '"', cleaned)
        c_block_depths = []
        brace_depth = 0
        # Precompute linkage at each character offset via single pass of tokens
        # Simpler: locate extern "C" { ... } blocks by matching braces outside strings
        c_ranges = []
        for m in re.finditer(r'extern\s+"C"\s*\{', masked):
            start = m.end()
            depth = 1
            i = start
            while i < len(masked) and depth > 0:
                if masked[i] == "{":
                    depth += 1
                elif masked[i] == "}":
                    depth -= 1
                i += 1
            c_ranges.append((start, i))

        for m in FUNC_DEF_RE.finditer(cleaned):
            sym = m.group(2)
            is_c = bool(m.group(1))
            if not is_c:
                for s, e in c_ranges:
                    if s <= m.start() < e:
                        is_c = True
                        break
            line = cleaned.count("\n", 0, m.start()) + 1
            linkage = "C" if is_c else "CPP"
            defs.setdefault(sym, []).append((linkage, f"{cpp.name}:{line}"))
    return defs


def main() -> int:
    decls = parse_fixup_decls(FIXUPS_PATH)
    defs = parse_glue_defs(GLUE_DIR)

    # Also check header-declared extern "C" inside yr/glue/ if a symbol is only in a cpp file
    errors = []
    checked = 0
    for sym in sorted(decls):
        decl_linkages = sorted({lk for lk, _ in decls[sym]})
        decl_locs = ", ".join(sorted({loc for _, loc in decls[sym]}))
        if sym not in defs:
            errors.append(f"MISSING DEF: {sym} declared [{','.join(decl_linkages)}] in {decl_locs}")
            continue
        def_linkages = sorted({lk for lk, _ in defs[sym]})
        def_locs = ", ".join(f"{lk}@{loc}" for lk, loc in defs[sym])
        if set(decl_linkages) != set(def_linkages):
            errors.append(
                f"LINKAGE MISMATCH: {sym} declared [{','.join(decl_linkages)}] in {decl_locs} "
                f"but defined [{def_locs}]"
            )
        checked += 1

    if errors:
        print(f"FAIL: {len(errors)} linkage issue(s) across {len(decls)} fixup extern symbols:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    print(f"OK: {checked}/{len(decls)} Yr_Mod_*/YR_Ext_* fixup extern symbols match yr/glue/*.cpp definitions and linkage.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
