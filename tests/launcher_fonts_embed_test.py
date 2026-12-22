#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check deterministic portable launcher font-array generation."""
import subprocess
import shutil
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools/embed_launcher_fonts.py"
FILES = ("Oxanium-Bold.ttf", "Oxanium-SemiBold.ttf", "IBMPlexSans-Regular.ttf", "IBMPlexMono-Regular.ttf")


def main() -> None:
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        assets = root / "assets"
        assets.mkdir()
        for index, name in enumerate(FILES):
            (assets / name).write_bytes(bytes((index, 0x7F, 0xFF)))
        output = root / "generated" / "launcher_fonts_data.inc"
        command = [sys.executable, "-B", str(SCRIPT), "--assets", str(assets), "--output", str(output)]
        subprocess.run(command, check=True, capture_output=True, text=True)
        first = output.read_text(encoding="utf-8")
        assert "const unsigned char ra2_launcher_font_oxanium_bold[]" in first
        assert "const unsigned char ra2_launcher_font_plex_mono[]" in first
        assert "0x00, 0x7f, 0xff," in first
        compiler = shutil.which("cc")
        if compiler:
            source = root / "check.c"
            source.write_text('#include "launcher_fonts_data.inc"\nint main(void) { return ra2_launcher_font_oxanium_bold_size == 3 ? 0 : 1; }\n',
                              encoding="utf-8")
            subprocess.run([compiler, "-std=c11", "-fsyntax-only", "-I", str(output.parent), str(source)], check=True)
        subprocess.run(command, check=True, capture_output=True, text=True)
        assert output.read_text(encoding="utf-8") == first
    print("launcher font embedding: all checks passed")


if __name__ == "__main__":
    main()
