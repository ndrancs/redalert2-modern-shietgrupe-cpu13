#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Regression checks for host-specific llvm-mingw header rewrites."""
import importlib.util
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("yr_sdk", ROOT / "yr/tools/yr_sdk.py")
yr_sdk = importlib.util.module_from_spec(spec)
spec.loader.exec_module(yr_sdk)


def main():
    comutil = "  unsigned __LONG32 m_RefCount;\n  _variant_t(__LONG32 lSrc);\n  _variant_t(int iSrc);\n"
    rewritten = yr_sdk.rewrite(comutil, "comutil.h")
    assert "  unsigned long m_RefCount;" in rewritten
    assert "#if !defined(__ANDROID__)\n  _variant_t(long lSrc);\n#endif" in rewritten
    assert "  _variant_t(int iSrc);" in rewritten

    exception = "  unsigned long __cdecl _exception_code(void);\n"
    rewritten = yr_sdk.rewrite(exception, "excpt.h")
    assert "#if !defined(__ANDROID__)\n  RA2_ULONG __cdecl _exception_code(void);\n#endif" in rewritten

    print("yr sdk rewrites: all checks passed")


if __name__ == "__main__":
    main()
