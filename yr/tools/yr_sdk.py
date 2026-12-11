#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The Win32/DirectX headers for the native YR build (lane Y1), generated at configure time.

ra2-decomp's tree includes the system headers (<windows.h>, <ddraw.h>, <dsound.h>, <comdef.h>, ...).
The native build takes them from the mingw-w64 headers of the local llvm-mingw toolchain (the one
the Windows build uses; read at build time, never copied into the repository), rewritten for
the VC6 widths on LP64 arm64 (long -> RA2_LONG, as the recovered trees) and with the C runtime
pieces that would clash with the host's C library replaced by the host's own (yr/sdk
holds those replacements, searched first). The C library itself is the host's.

    python3 yr/tools/yr_sdk.py --mingw <llvm-mingw>/generic-w64-mingw32/include --out build/yr-native/mingw
           [--host-headers <macOS SDK>/usr/include]   (the Windows build: searched first, -isystem)
"""
import argparse
import re
from pathlib import Path

RULES = [(re.compile(r'\blong\s+long\b'), 'RA2_LL_PH'), (re.compile(r'\blong\s+double\b'), 'RA2_LD_PH'),
         (re.compile(r'\bunsigned\s+long(\s+int)?\b'), 'RA2_ULONG'), (re.compile(r'\bsigned\s+long(\s+int)?\b'), 'RA2_LONG'),
         (re.compile(r'\blong\s+int\b'), 'RA2_LONG'), (re.compile(r'\blong\b'), 'RA2_LONG')]


# Headers whose `long` is an overload of `int` (comutil.h's _variant_t/_bstr_t constructors and
# conversions): rewritten, the two overloads would be one. They keep `long` (64-bit, unused as data).
KEEP_LONG = {'comutil.h'}
# Winsock's BSD types under their own names (the host's <sys/types.h> has a 64-bit u_long and its
# own fd_set and timeval): the Winsock structures keep their 32-bit layout and the port's wsock32
# sees them. The YR tree itself does not name these types.
TOKENS = [(re.compile(r'\bu_long\b'), 'ra2ws_u_long'), (re.compile(r'\bfd_set\b'), 'ra2ws_fd_set'),
          (re.compile(r'\btimeval\b'), 'ra2ws_timeval')]
# The host's <arpa/inet.h> defines the byte-order functions as macros; Winsock declares them.
PREPEND = {name: '#undef htonl\n#undef htons\n#undef ntohl\n#undef ntohs\n' for name in ('winsock.h', 'winsock2.h')}


# After the rewrites, per header:
# - corecrt.h: mbstate_t is the host's (its <wchar.h> declares it first).
# - comip.h: a smart pointer compared with NULL (the host's __null, a long on LP64) has int and
#   long long overloads to choose from; VC6 had int. A long overload decides it as int would.
# - winuser.h: DLGPROC returns BOOL as the YR tree's dialog procedures do (the Win64 header has
#   INT_PTR; an int return zero-extends into the register on arm64, so the port reads it whole).
# - _mingw.h, rpcndr.h, winnt.h: COM interfaces carry their IIDs as __declspec(uuid) and
#   __uuidof is clang's own (-fms-extensions), as under MSVC: the YR tree declares its interfaces
#   with MIDL_INTERFACE("...") and takes __uuidof of them, and comdef.h's smart-pointer typedefs
#   (comdefsp.h) are only made where __uuidof is real.
# - objidlbase.h, objidl.h (lane Y10, saves in gamemd.exe's format): ISequentialStream gains the RA2
#   tree's typed Read and Write overloads (port/fixups.json, lanes C6 and C17) beside the virtual
#   ones: while a save in the original's format is read or written, the buffer's type decides how its
#   i686 image is converted (pointers as 4-byte swizzle ids, objects through the field maps of
#   gen-yr/original_layouts.cpp; port/src/original_save.cpp). Calls with a void * buffer take the
#   virtual Read/Write, so every other stream is unchanged.
# The header sits in extern "C": the interface is wrapped in extern "C++" for its member templates.
STREAM_HEAD = 'MIDL_INTERFACE("0c733a30-2a1c-11ce-ade5-00aa0044773d")\nISequentialStream : public IUnknown\n'
STREAM_HEAD_CXX = 'extern "C++" {\n' + STREAM_HEAD
STREAM_DECL = """        const void *pv,
        ULONG cb,
        ULONG *pcbWritten) = 0;

};
#ifdef __CRT_UUID_DECL
__CRT_UUID_DECL(ISequentialStream,"""
STREAM_DECL_TYPED = """        const void *pv,
        ULONG cb,
        ULONG *pcbWritten) = 0;

#if defined(__LP64__)
    template <class T> HRESULT Read(T *buffer, ULONG size, ULONG *read)
    {
        typedef __remove_cv(__remove_all_extents(T)) Element;
        if (ra2port_original_save_mode == 0) {
            return Read((void *)buffer, size, read);
        }
        return ra2port_original_read(&Original_Stream_Read, this, (void *)buffer, size, (uint32_t *)read,
                                     ra2port::original_read_kind<Element>::value,
                                     ra2port::original_vptr<Element>::get((Element const *)buffer),
                                     ra2port::original_type_name<Element>());
    }
    static int32_t Original_Stream_Read(void *stream, void *buffer, uint32_t size, uint32_t *read)
    {
        return ((ISequentialStream *)stream)->Read(buffer, size, (ULONG *)read);
    }
    template <class T> HRESULT Write(T const *buffer, ULONG size, ULONG *written)
    {
        typedef __remove_cv(__remove_all_extents(T)) Element;
        if (ra2port_original_write_mode == 0) {
            return Write((void const *)buffer, size, written);
        }
        return ra2port_original_write(&Original_Stream_Write, this, (void const *)buffer, size, (uint32_t *)written,
                                      ra2port::original_read_kind<Element>::value,
                                      ra2port::original_vptr<Element>::get((Element const *)buffer),
                                      ra2port::original_type_name<Element>());
    }
    static int32_t Original_Stream_Write(void *stream, void const *buffer, uint32_t size, uint32_t *written)
    {
        return ((ISequentialStream *)stream)->Write(buffer, size, (ULONG *)written);
    }
#endif
};
}
#ifdef __CRT_UUID_DECL
__CRT_UUID_DECL(ISequentialStream,"""
POST = {
    '_mingw.h': [('#ifdef _MSC_VER\n#define USE___UUIDOF\t1', '#if defined(_MSC_VER) || defined(__clang__)\n#define USE___UUIDOF\t1')],
    'rpcndr.h': [('#define MIDL_INTERFACE(x) struct\n', '#define MIDL_INTERFACE(x) struct __declspec(uuid(x)) __declspec(novtable)\n')],
    'winnt.h': [('#ifndef DECLSPEC_UUID\n#define DECLSPEC_UUID(x)\n', '#ifndef DECLSPEC_UUID\n#define DECLSPEC_UUID(x) __declspec(uuid(x))\n')],
    'corecrt.h': [('#ifndef __CYGWIN__ /* Cygwin defines mbstate_t themselves */',
                   '#if !defined(__CYGWIN__) && !defined(__APPLE__) && !defined(__ANDROID__) /* the host defines mbstate_t */')],
    'comip.h': [('bool operator!=(int null) { return !(operator==(null)); }',
                 'bool operator!=(int null) { return !(operator==(null)); }\n'
                 '  bool operator==(__typeof__(0L) null) { return operator==((int)null); }\n'
                 '  bool operator!=(__typeof__(0L) null) { return !(operator==((int)null)); }'),
                ('  _com_ptr_t(int null) : m_pInterface(NULL) {',
                 '  _com_ptr_t(__typeof__(0L) null) : m_pInterface(NULL) { if(null!=0) { _com_issue_error(E_POINTER); } }\n'
                 '  _com_ptr_t(int null) : m_pInterface(NULL) {')],
    'objidlbase.h': [(STREAM_HEAD, STREAM_HEAD_CXX), (STREAM_DECL, STREAM_DECL_TYPED)],
    'objidl.h': [(STREAM_HEAD, STREAM_HEAD_CXX), (STREAM_DECL, STREAM_DECL_TYPED)],
    'winuser.h': [('typedef INT_PTR (CALLBACK *DLGPROC) (HWND, UINT, WPARAM, LPARAM);',
                   'typedef BOOL (CALLBACK *DLGPROC) (HWND, UINT, WPARAM, LPARAM);')],
}


HOST_LIST_HEAD = ('# The llvm-mingw 20261020 headers the x86_64 Windows build leaves out (the macOS SDK has them: the C library),\n'
                  '# for a Windows host, which has no macOS SDK. Written by yr/tools/yr_sdk.py --write-host-list;\n'
                  '# tests/host_paths.py checks it against the Mac SDK. File names only, one per line.\n')

KEEP_ALL_LONG = False   # the Windows build (--host-headers): LLP64's long is VC6's (yr_prelude.h)

# The Android build: clang has the MS intrinsics as builtins (with -fms-extensions), and on LP64 their
# signatures differ from mingw's 64-bit declarations (the builtin takes unsigned long, the header
# unsigned __int64), which clang rejects as conflicting types. Renaming mingw's copies in every
# generated header keeps both consistent; game code that calls one gets clang's builtin.
ANDROID = False
ANDROID_RENAMES = {name: 'ra2sdk' + name for name in (
    '_exception_code', '_rotl64', '_rotr64', '_interlockedbittestandset64', '_interlockedbittestandreset64',
    '_bittest64', '_bittestandset64', '_bittestandreset64', '_bittestandcomplement64')}


def rewrite(text, name=''):
    for rx, rep in TOKENS:
        text = rx.sub(rep, text)
    text = PREPEND.get(name, '') + text
    for old, new in POST.get(name, ()):
        if old not in text:
            raise SystemExit('yr_sdk: %s: patch text not found: %r' % (name, old[:60]))
        text = text.replace(old, new)
    if name == 'winuser.h':
        # Win64 headers withdraw the Win32 window-data names (DWL_USER, GWL_USERDATA, ...): the YR
        # tree uses them and the port rewrites send those calls to pointer-sized storage.
        text = re.sub(r'^[ \t]*#[ \t]*undef[ \t]+(?:DWL|GWL)_\w+[ \t]*$', '', text, flags=re.M)
    if ANDROID:
        for old, new in ANDROID_RENAMES.items():
            text = re.sub(r'\b%s\b' % re.escape(old), new, text)
        if name in ('winsock.h', 'winsock2.h'):
            # Bionic already declares select() with its own fd_set: the Winsock one keeps its name for the port.
            text = text.replace('int WSAAPI select(int nfds,ra2ws_fd_set', 'int WSAAPI ra2ws_select(int nfds,ra2ws_fd_set')
    if KEEP_ALL_LONG:
        return text
    if name in KEEP_LONG:
        # its __LONG32 overloads are unsigned int on LP64, the same as the int ones beside them
        return text.replace('__LONG32', 'long')
    for rx, rep in RULES:
        text = rx.sub(rep, text)
    return text.replace('RA2_LL_PH', 'long long').replace('RA2_LD_PH', 'long double')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--mingw', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--host-headers', default='',
                    help="the x86_64 Windows build (lane Y13): a header folder (the macOS SDK's usr/include) whose "
                         "headers are left out, so the YR units see the rewritten Win32 headers ahead of the "
                         "toolchain's and the toolchain's own C library headers, as the Mac build does; or a list "
                         "of those headers (yr/data/host_c_headers.txt), on a host without the macOS SDK")
    ap.add_argument('--write-host-list', default='',
                    help='write the list of the toolchain headers --host-headers (a folder) has, and stop')
    ap.add_argument('--target', choices=('apple', 'windows', 'android'), default='apple',
                    help='android: also rename the mingw MS intrinsics clang has as builtins (LP64 signatures)')
    a = ap.parse_args()
    src, out = Path(a.mingw), Path(a.out)
    host = Path(a.host_headers) if a.host_headers else None
    if a.write_host_list:
        if host is None or not host.is_dir():
            raise SystemExit('yr_sdk: --write-host-list needs --host-headers <macOS SDK>/usr/include')
        names = sorted(f.relative_to(src).as_posix() for f in src.rglob('*') if f.is_file() and (host / f.relative_to(src)).exists())
        Path(a.write_host_list).write_text(HOST_LIST_HEAD + ''.join(n + '\n' for n in names))
        print('yr_sdk: %d host headers -> %s' % (len(names), a.write_host_list))
        return
    if host is not None and host.is_file():
        listed = set(l.strip() for l in host.read_text().splitlines() if l.strip() and not l.startswith('#'))
        left_out = lambda rel: rel.as_posix() in listed   # noqa: E731
    else:
        left_out = lambda rel: (host / rel).exists()   # noqa: E731
    global KEEP_ALL_LONG, ANDROID
    ANDROID = a.target == 'android'
    # Android is LP64 like the Mac (long rewritten to RA2_LONG); only the Windows build keeps long.
    KEEP_ALL_LONG = host is not None and not ANDROID
    n = 0
    for f in src.rglob('*'):
        if not f.is_file():
            continue
        if host is not None and left_out(f.relative_to(src)):
            continue
        target = out / f.relative_to(src)
        text = rewrite(f.read_text(encoding='latin-1'), f.relative_to(src).as_posix())
        target.parent.mkdir(parents=True, exist_ok=True)
        if not target.exists() or target.read_text(encoding='latin-1') != text:
            target.write_text(text, encoding='latin-1')
        n += 1
    print('yr_sdk: %d headers -> %s' % (n, out))


if __name__ == '__main__':
    main()
