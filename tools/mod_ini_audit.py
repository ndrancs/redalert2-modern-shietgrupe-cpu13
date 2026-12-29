#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Static mod INI & map validator to catch mod-compatibility crashes early.

Usage:
    python tools/mod_ini_audit.py <mod_dir> [more_mod_dirs...]
"""

import os
import sys


def read_ini(path):
    sections = {}
    cur = ""
    try:
        with open(path, "r", encoding="latin-1", errors="replace") as f:
            for raw in f:
                line = raw.split(";", 1)[0].strip()
                if not line:
                    continue
                if line.startswith("[") and line.endswith("]"):
                    cur = line[1:-1].strip()
                    sections.setdefault(cur.lower(), {})
                    continue
                if "=" in line:
                    k, v = line.split("=", 1)
                    sections.setdefault(cur.lower(), {})[k.strip().lower()] = v.strip()
    except OSError:
        return {}
    return sections


def find_ci(root, rel):
    cur = root
    for part in rel.replace("\\", "/").strip("/").split("/"):
        if not part:
            continue
        if not os.path.isdir(cur):
            return None
        low = part.lower()
        hit = None
        try:
            for name in os.listdir(cur):
                if name.lower() == low:
                    hit = os.path.join(cur, name)
                    break
        except OSError:
            return None
        if hit is None:
            return None
        cur = hit
    return cur if os.path.isfile(cur) else None


def find_rules_files(mod_dir):
    found = []
    for name in ("rulesmd.ini", "rulesmo.ini", "rules.ini", "Resources/ClientDefinitions.ini"):
        p = find_ci(mod_dir, name)
        if p:
            found.append(p)
    return found


def audit_mod(mod_dir):
    print(f"=== Auditing mod: {mod_dir} ===")
    issues = {"missing_map": 0, "missing_preview": 0, "missing_sec": 0, "bad_maxp": 0, "bad_rules": 0}
    samples = []

    defs_path = find_ci(mod_dir, "Resources/ClientDefinitions.ini")
    maps_rel = "INI/MPMaps.ini"
    if defs_path:
        defs = read_ini(defs_path)
        mp_val = defs.get("settings", {}).get("mpmapspath", "")
        if mp_val:
            maps_rel = mp_val.replace("\\", "/")

    maps_path = find_ci(mod_dir, maps_rel) or find_ci(mod_dir, "INI/MPMaps.ini")
    if maps_path:
        mp = read_ini(maps_path)
        multi = mp.get("multimaps", {})
        for _, raw_rel in multi.items():
            rel = raw_rel.strip().replace("\\", "/").strip("/")
            if not rel or ".." in rel:
                continue
            has_ext = rel.lower().endswith((".map", ".yrm", ".mpr"))
            map_file = find_ci(mod_dir, rel if has_ext else rel + ".map")
            if not map_file and not has_ext:
                map_file = find_ci(mod_dir, rel + ".yrm") or find_ci(mod_dir, rel + ".mpr")
            if not map_file:
                issues["missing_map"] += 1
                if len(samples) < 12:
                    samples.append(f"  MISSING MAP: {rel}")
                continue
            stem = rel[:-4] if has_ext else rel
            if not (find_ci(mod_dir, stem + ".png") or find_ci(mod_dir, stem + ".jpg")):
                issues["missing_preview"] += 1
            sec = mp.get(raw_rel.strip().lower()) or mp.get(rel.lower()) or mp.get(rel.replace("/", "\\").lower())
            if not sec:
                issues["missing_sec"] += 1
            else:
                raw_mp = sec.get("maxplayers", "")
                if raw_mp:
                    try:
                        val = int(raw_mp)
                        if val < 2 or val > 8:
                            issues["bad_maxp"] += 1
                    except ValueError:
                        issues["bad_maxp"] += 1
        print(f"  Maps INI: {os.path.relpath(maps_path, mod_dir)} ({len(multi)} entries)")
    else:
        print("  Maps INI: not found")

    # Rules sanity checks (negative Strength, zero ROF, broken Rubble.Destroyed refs)
    rules_path = find_ci(mod_dir, "rulesmd.ini") or find_ci(mod_dir, "rulesmo.ini") or find_ci(mod_dir, "rules.ini")
    if rules_path:
        rules = read_ini(rules_path)
        all_secs = set(rules.keys())
        for sname, sdata in rules.items():
            st = sdata.get("strength", "")
            if st:
                try:
                    if int(float(st)) < 0:
                        issues["bad_rules"] += 1
                        if len(samples) < 12:
                            samples.append(f"  NEGATIVE Strength in [{sname}]: {st}")
                except ValueError:
                    pass
            rub = sdata.get("rubble.destroyed", "")
            if rub and rub.lower() not in ("none", "<none>") and rub.lower() not in all_secs:
                issues["bad_rules"] += 1
                if len(samples) < 12:
                    samples.append(f"  MISSING Rubble.Destroyed [{rub}] ref from [{sname}]")
            rof = sdata.get("rof", "")
            if rof:
                try:
                    if int(float(rof)) < 0:
                        issues["bad_rules"] += 1
                        if len(samples) < 12:
                            samples.append(f"  NEGATIVE ROF in [{sname}]: {rof}")
                except ValueError:
                    pass
        print(f"  Rules INI: {os.path.relpath(rules_path, mod_dir)} ({len(all_secs)} sections)")
    else:
        print("  Rules INI: not found as loose file (likely inside MIX)")

    print("  Summary:", ", ".join(f"{k}={v}" for k, v in issues.items()))
    for s in samples:
        print(s)
    return 0


def main(argv):
    if len(argv) < 2:
        print("Usage: python tools/mod_ini_audit.py <mod_dir> [more_mod_dirs...]")
        return 1
    rc = 0
    for d in argv[1:]:
        if not os.path.isdir(d):
            print(f"Not a directory: {d}")
            rc = 1
            continue
        rc |= audit_mod(d)
    return rc


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
