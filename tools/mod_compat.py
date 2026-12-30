#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Inventory native extension keys and check loose and indexed MIX art."""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path
import re
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]
ART = {".shp", ".vxl", ".hva", ".pal"}
SECTIONS = {"armortypes", "genericprerequisites"}


def matrix():
    with (ROOT / "docs/mod-keys.csv").open(encoding="utf8") as source:
        rows = list(csv.DictReader(source))
    keys = {}
    for row in rows:
        key = row["key"].casefold()
        status, evidence = row["status"], row["evidence"]
        if key in keys or status not in ("supported", "partial", "missing"):
            raise ValueError("Bad matrix row " + key)
        if status == "supported":
            evidence = "tests/" + evidence + "_test.cpp"
        if status != "missing" and (not evidence or not (ROOT / evidence).is_file()):
            raise ValueError("Missing evidence for " + key)
        keys[key] = row
    return keys


def crc(name):
    raw = name.upper().encode("ascii")
    tail = len(raw) % 4
    if tail:
        raw += bytes([tail]) + bytes([raw[-tail]]) * (3 - tail)
    return zlib.crc32(raw)


def mix_index(stream, length):
    header = stream.read(10)
    if len(header) < 6:
        raise ValueError("short MIX header")
    start = 0
    if header[:2] == b"\0\0":
        flags, = struct.unpack_from("<I", header)
        if flags & 0x20000:
            raise ValueError("encrypted MIX skipped")
        if len(header) < 10 or flags & ~0x10000:
            raise ValueError("unsupported MIX header")
        start = 4
    count, size = struct.unpack_from("<HI", header, start)
    data = start + 6 + count * 12
    if not count or data + size > length:
        raise ValueError("invalid MIX payload length")
    stream.seek(start + 6)
    entries = {}
    for _ in range(count):
        key, offset, n = struct.unpack("<III", stream.read(12))
        if offset + n > size:
            raise ValueError("invalid MIX entry bounds")
        if key in entries:
            raise ValueError("duplicate MIX ID")
        entries[key] = (data + offset, n)
    return entries


def inspect_art(ext, data, size):
    if ext == ".pal":
        if size != 768:
            raise ValueError("expected 256 RGB triples")
    elif ext == ".shp":
        _, width, height, count = struct.unpack_from("<4H", data)
        end = 8 + count * 24
        if not width or not height or not count or end > size:
            raise ValueError("invalid SHP frame table")
        for i in range(count):
            offset, = struct.unpack_from("<I", data, 8 + i * 24 + 20)
            if offset and not end <= offset < size:
                raise ValueError("SHP frame offset outside data")
    elif ext == ".vxl":
        palettes, layers, infos, body = struct.unpack_from("<4I", data, 16)
        if not layers or not infos or 32 + palettes * 770 + 28 * layers + body + infos * 92 > size:
            raise ValueError("invalid VXL layer table or body")
        return layers
    elif ext == ".hva":
        frames, layers = struct.unpack_from("<2I", data, 16)
        if not frames or not layers or 24 + 16 * layers + 48 * frames * layers > size:
            raise ValueError("invalid HVA matrices")
        return layers


def check_stream(stream, offset, size, ext):
    stream.seek(offset)
    data = stream.read(min(32, size))
    if ext == ".shp" and len(data) >= 8:
        frames, = struct.unpack_from("<H", data, 6)
        end = min(size, 8 + 24 * frames)
        if end > len(data):
            data += stream.read(end - len(data))
    return inspect_art(ext, data, size)


def inventory(data, counts, candidates):
    def candidate(value):
        if re.fullmatch(r"[a-zA-Z0-9_~-]{1,64}(?:\.(?:shp|vxl|hva|pal))?", value, re.I):
            candidates.add(value.split(".")[0].lower())

    for raw in data.decode("latin1").splitlines():
        line = raw.partition(";")[0].strip()
        if line.startswith("[") and line.endswith("]"):
            name = line[1:-1].strip().casefold()
            candidate(name)
            if name in SECTIONS:
                counts[name] += 1
        elif "=" in line:
            key, _, value = line.partition("=")
            key = key.strip().casefold()
            counts[key] += 1
            if key in ("image", "cameo", "altcameo", "palette", "voxelanim", "anim"):
                candidate(value.strip())


def audit(root):
    keys = matrix()
    counts, files, layers, issues = Counter(), Counter(), {}, []
    candidates, archives = set(), []
    names = {crc(n): n for n in ("rulesmd.ini", "artmd.ini", "rules.ini", "art.ini")}
    for path in sorted(root.rglob("*")):
        ext = path.suffix.lower()
        if ext not in ART | {".mix", ".rff", ".ini"} or path.is_symlink() or not path.is_file():
            continue
        rel = path.relative_to(root).as_posix()
        files[ext] += 1
        try:
            size = path.stat().st_size
            with path.open("rb") as stream:
                if ext == ".mix":
                    index = mix_index(stream, size)
                    archives.append((path, index))
                    for key in names.keys() & index.keys():
                        offset, n = index[key]
                        if n > 16 << 20:
                            raise ValueError("oversized embedded INI skipped")
                        stream.seek(offset)
                        inventory(stream.read(n), counts, candidates)
                        files["embedded_ini"] += 1
                elif ext == ".ini":
                    if size > 16 << 20:
                        raise ValueError("oversized INI skipped")
                    inventory(stream.read(size), counts, candidates)
                elif ext == ".rff":
                    raise ValueError("opaque RFF file, no engine archive reader")
                else:
                    if path.stem.isascii():
                        candidates.add(path.stem.lower())
                    n = check_stream(stream, 0, size, ext)
                    if n:
                        layers[rel.casefold()] = n
        except (OSError, ValueError, struct.error) as e:
            issues.append([rel, str(e)])
    # MIX indexes contain IDs only. Test filenames suggested by the mod's own INIs.
    guesses = {crc(base + ext): base + ext for base in sorted(candidates) for ext in sorted(ART)}
    for path, index in archives:
        rel = path.relative_to(root).as_posix()
        try:
            with path.open("rb") as stream:
                for key in sorted(guesses.keys() & index.keys()):
                    offset, size = index[key]
                    name = guesses[key]
                    ext = name[-4:]
                    label = rel + "/" + name
                    files["indexed" + ext] += 1
                    try:
                        n = check_stream(stream, offset, size, ext)
                        if n:
                            layers[label.casefold()] = n
                    except (ValueError, struct.error) as e:
                        issues.append([label, str(e)])
        except OSError as e:
            issues.append([rel, str(e)])
    motions = {}
    for name, count in layers.items():
        if name.endswith(".hva"):
            motions.setdefault(Path(name).name, set()).add(count)
    for name, count in layers.items():
        if name.endswith(".vxl"):
            other = name[:-4] + ".hva"
            companions = {layers[other]} if other in layers else motions.get(Path(other).name)
            if not companions:
                issues.append([name, "no valid companion HVA found in scanned files"])
            elif count not in companions:
                issues.append([name, "VXL/HVA layer count mismatch"])
    found, unknown = Counter(), Counter()
    for key, n in counts.items():
        tag = key
        if re.fullmatch(r"prerequisite\.list\d+", key):
            tag = "prerequisite.list*"
        elif key.startswith("versus.") and key.count(".") == 1:
            tag = "versus.*"
        if tag in keys:
            found[tag] += n
        elif key.startswith(("sw.", "attacheffect.", "versus.", "prerequisite.", "autodeath.", "convert.", "initialpayload.")):
            unknown[key] += n
    return {"mod": root.name, "files": files, "issues": issues, "unclassified": unknown,
            "keys": [dict(keys[k], occurrences=found[k]) for k in sorted(found)]}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mods", nargs="+", type=Path)
    args = parser.parse_args()
    if any(not root.is_dir() for root in args.mods):
        parser.error("Provide existing unpacked mod directories")
    print(json.dumps([audit(root) for root in args.mods], indent=2))
