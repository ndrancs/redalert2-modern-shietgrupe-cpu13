#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline coverage for mod inventory and Android benchmark receipts."""
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "bench"), str(ROOT / "tools")]
import analyze
import device
import mod_compat as mod


def archive(files):
    payload = b""
    entries = b""
    for name, data in files:
        entries += struct.pack("<III", mod.crc(name), len(payload), len(data))
        payload += data
    return struct.pack("<IHI", 0, len(files), len(payload)) + entries + payload


class ModTest(unittest.TestCase):
    def test_archive(self):
        self.assertEqual(mod.crc("rulesmd.ini"), 0x8218F9F4)
        self.assertEqual(mod.crc("artmd.ini"), 0x5B47D8D5)
        self.assertEqual(mod.crc("ab.map"), 0xB2BD8398)
        for data in (b"bad", struct.pack("<IHI", 0x20000, 1, 0),
                     archive([("a", b"x")])[:-1], archive([("a", b"1"), ("A", b"2")])):
            with self.assertRaises(ValueError):
                mod.mix_index(io.BytesIO(data), len(data))

    def test_art(self):
        shp = struct.pack("<4H20xI", 0, 1, 1, 1, 32) + b"x"
        vxl = struct.pack("<16x4I", 0, 1, 1, 0) + bytes(28 + 92)
        hva = struct.pack("<16x2I", 1, 1) + bytes(16 + 48)
        pal = bytes(768)
        for ext, data in ((".shp", shp), (".vxl", vxl), (".hva", hva), (".pal", pal)):
            mod.check_stream(io.BytesIO(data), 0, len(data), ext)
            with self.assertRaises(ValueError):
                mod.check_stream(io.BytesIO(data), 0, len(data) - 1, ext)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "archive.mix").write_bytes(archive([
                ("artmd.ini", b"[vehicle]\nImage=custom\nCameo=icon.shp\nPalette=tint\n"),
                ("custom.vxl", vxl), ("icon.shp", shp), ("tint.pal", pal)]))
            (root / "custom.HVA").write_bytes(hva)
            result = mod.audit(root)
            self.assertFalse(result["issues"])
            self.assertEqual(result["files"]["indexed.shp"], 1)
            self.assertEqual(result["files"]["indexed.vxl"], 1)
            self.assertEqual(result["files"]["indexed.pal"], 1)
            (root / "custom.HVA").unlink()
            self.assertIn("companion", mod.audit(root)["issues"][0][1])
            (root / "custom.HVA").write_bytes(struct.pack("<16x2I", 1, 2) + bytes(128))
            self.assertIn("mismatch", mod.audit(root)["issues"][0][1])

    def test_inventory(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "rules.ini").write_text(
                "[ArmorTypes]\n[example]\nPrerequisite.List3=x\nversus.Test=20%\n"
                "SW.Example=yes\n;SW.Ignored=no\nCURSOR.FRAME=3\nConvert.Water=test\n")
            result = mod.audit(root)
            keys = {row["key"]: row["status"] for row in result["keys"]}
            self.assertEqual(keys["Prerequisite.List*"], "supported")
            self.assertEqual(keys["ArmorTypes"], "supported")
            self.assertEqual(keys["Versus.*"], "supported")
            self.assertEqual(keys["Convert.Water"], "partial")
            self.assertEqual(keys["Cursor.Frame"], "missing")
            self.assertEqual(result["unclassified"], {"sw.example": 1})


class BenchTest(unittest.TestCase):
    launch = "mod: direct skirmish launch -> Maps\\Test.map (scen=2, side=0, ai=1, credits=10000, units=0)\n"
    window = "perf: fps=48.0 low1=24.0 resolution=800x600 rss_mb=450 samples=240\n"
    start = "bench: STARTED resolution=800x600\n"
    end = "bench: DONE fps=50.0 low1=21.0 p95_ms=30 worst_ms=80 frames=500 resolution=800x600\n"

    def test_receipt(self):
        phase = "phase: logic calls=3 total_ms=12.1 peak_ms=7.1\n"
        log = self.launch + phase + self.start + self.window + phase * 2 + self.end
        result = device.summary(log, "maps/test.map")
        self.assertEqual(result["fps"], 50)
        self.assertEqual(result["window_fps"], 48)
        self.assertEqual(result["phases"]["logic"]["calls"], 6)
        self.assertEqual(analyze.summarize(log, 15)["receipt"]["low1"], 21)
        for invalid in (log + "bench: INVALID", log + log, log.replace(self.start, ""),
                        log.replace(self.end, ""), log.replace("Test.map", "other.map"),
                        log.replace(self.window, "progress: dialog x"),
                        log.replace("800x600", "1024x768", 1)):
            with self.assertRaises(ValueError):
                device.summary(invalid, "maps/test.map")

    def test_population_targets(self):
        self.assertEqual(device.parse_target("all"), "all")
        self.assertEqual(device.parse_target("2500"), "2500")
        self.assertEqual(device.target_orders("2500"),
                         "+1 mixbegin 2500 10; +280 mixstatus; +310 hunt all; +1200 mixstatus")
        for invalid in ("0", "5001", "lots"):
            with self.assertRaises(device.argparse.ArgumentTypeError):
                device.parse_target(invalid)

    def test_trend(self):
        late = self.window.replace("48.0", "28.0")
        log = self.window + self.launch + self.window * 12 + late * 12 + "progress: dialog x\n" + self.window
        result = analyze.summarize(log, 0)
        self.assertEqual(result["windows"], 24)
        self.assertEqual(result["trend"]["last12"]["fps"], 28)
        self.assertEqual(result["trend"]["first12"]["fps"], 48)

    def test_baseline(self):
        log = self.launch + self.window.replace("48.0", "2.0") + self.window * 2
        data = device.summary(log, "maps/test.map", True, 5, 10)
        self.assertEqual(data["windows"], 2)
        self.assertNotIn("fps", data)
        self.assertEqual(data["window_fps"], 48)
        with self.assertRaises(ValueError):
            device.summary(log, "maps/test.map", True, 10, 10)
        self.assertEqual(device.scenario("test.map", 7, 50000, 14).count("_diff=1"), 7)
        prior = dict(data, complete=True, start={"thermal": 0}, model="M", screen="size",
                     device_sha256="device", settings_sha256="s", scenario_sha256="x",
                     seconds=10, warmup=5)
        self.assertEqual(device.compare(prior, dict(prior, window_fps=52))["window_fps"], 4)
        for changed in (dict(model="other"), dict(start={"thermal": 1}), dict(settings_sha256="other")):
            with self.assertRaises(ValueError):
                device.compare(prior, dict(prior, **changed))


if __name__ == "__main__":
    unittest.main()
