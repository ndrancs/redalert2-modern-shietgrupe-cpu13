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
    yr_sdk.KEEP_ALL_LONG = True  # Windows hosts keep LLP64's 32-bit long.
    rewritten = yr_sdk.rewrite(comutil, "comutil.h", android=True)
    assert "  unsigned long m_RefCount;" in rewritten
    assert "  _variant_t(long lSrc);" in rewritten
    assert "  _variant_t(int iSrc);" in rewritten

    exception = "  unsigned long __cdecl _exception_code(void);\n"
    rewritten = yr_sdk.rewrite(exception, "excpt.h", android=True)
    assert "#if !defined(__ANDROID__)\n  RA2_ULONG __cdecl _exception_code(void);\n#endif" in rewritten

    timeb = yr_sdk.rewrite("struct timespec { long tv_sec; };\n", "sys/timeb.h", android=True)
    assert "struct timespec" not in timeb
    assert "NDK sys/time.h owns timespec" in timeb

    prelude = (ROOT / "port/include/ra2port/prelude.hpp").read_text(encoding="utf-8")
    assert prelude.index("#define _LIBCPP_HAS_NO_WIDE_CHARACTERS") < prelude.index("#include <stddef.h>")
    yr_prelude = (ROOT / "yr/sdk/yr_prelude.h").read_text(encoding="utf-8")
    # Android NDK r27 libc++ disables wide characters, so the prelude provides wint_t/WEOF
    # directly instead of including <wchar.h> (which would #error on that libc++). The wide-char
    # setup (wchar.h or the wint_t typedef) must appear before the 64-bit interlocked guards.
    interlocked = yr_prelude.index("#define __INTRINSIC_DEFINED__interlockedbittestandset64")
    android_block = yr_prelude[:interlocked]
    assert ("#include <wchar.h>" in android_block) or ("typedef unsigned int wint_t;" in android_block)
    crt = (ROOT / "yr/sdk/yr_crt.h").read_text(encoding="utf-8")
    assert "#define ra2_wcsdup ra2__wcsdup" in crt
    fixups = (ROOT / "yr/fixups.json").read_text(encoding="utf-8")
    assert "Wstring_Narrow(name.get()).c_str()" in fixups

    print("yr sdk rewrites: all checks passed")


if __name__ == "__main__":
    main()
