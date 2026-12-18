#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Defer the YR units' static initialisers until the YR globals hold their values (lane Y2).

The original's _initterm runs every static initialiser with gamemd.exe's data already in
place (it is part of the image). Natively the YR globals the tree only declares are filled
from the user's gamemd.exe by the port (load_original_data, before WinMain), so an
initialiser that reads one (MapClass's TabClass reads a sidebar name) must run after that,
not while dyld loads the program. This pre-link step renames each YR object's initialiser
pointer section (__DATA,__mod_init_func, S_MOD_INIT_FUNC_POINTERS) to an ordinary data
section __DATA,__yr_init_func: dyld no longer calls the pointers, the linker keeps them in
link order (the units' order) with their relocations, and yr/glue/yr_original_data.cpp
calls them, in that order, once the data is loaded (ra2_native_original_records). Object files
already renamed are left as they are.

    python3 yr/tools/defer_initializers.py --inputs <link_inputs.txt>

The arm64 Android build (ELF): each unit object's .init_array (SHT_INIT_ARRAY) is renamed
ra2_init_array by llvm-objcopy (--objcopy): lld places it by name, so no DT_INIT_ARRAY is made,
and the linker's __start_/__stop_ra2_init_array markers let ra2/glue/rb_host_glue.cpp call the
pointers once the original data is loaded (verified: the renamed section is not merged into
.init_array and the markers are defined).
"""
import argparse
import struct
import subprocess
from pathlib import Path

MH_MAGIC_64 = 0xFEEDFACF
LC_SEGMENT_64 = 0x19
S_MOD_INIT_FUNC_POINTERS = 0x9


IMAGE_FILE_MACHINE_AMD64 = 0x8664
COFF_SECTION = b'.yrini$m'
ELF_MAGIC = b'\x7fELF'
SHT_INIT_ARRAY = 14


def section_names(data, shoff, shentsize, shnum):
    """The section names of an ELF64 object."""
    shstrndx = struct.unpack_from('<H', data, 0x3E)[0]
    if shstrndx == 0xFFFF or shstrndx >= shnum:
        return []
    base = shoff + shstrndx * shentsize
    str_off = struct.unpack_from('<Q', data, base + 0x18)[0]
    str_size = struct.unpack_from('<Q', data, base + 0x20)[0]
    table = bytes(data[str_off:str_off + str_size])
    names = []
    for i in range(shnum):
        name_off = struct.unpack_from('<I', data, shoff + i * shentsize)[0]
        end = table.find(b'\0', name_off)
        names.append(table[name_off:end].decode('latin-1') if end >= 0 else '')
    return names


def defer_elf(path, data, section, objcopy):
    """The arm64 Android build: .init_array renamed to section (a C identifier: lld then defines
    __start_/__stop_<section>). The object is renamed through llvm-objcopy, which rebuilds the
    section-name table; the section keeps its type but lld places it by name, so it is no longer
    the loader's initialiser array. An object already renamed by the linker script
    (yr/tools/defer_init.ld) has no .init_array name and is left alone - this also keeps
    llvm-objcopy away from the oversized engine object (docs/subsystems/objcopy-limit.md)."""
    if not objcopy:
        return 0
    shoff = struct.unpack_from('<Q', data, 0x28)[0]
    shentsize = struct.unpack_from('<H', data, 0x3A)[0]
    shnum = struct.unpack_from('<H', data, 0x3C)[0]
    if shnum == 0 and shoff != 0:
        # ELF64 extended section numbering (>= 0xFF00 sections, e.g. RelWithDebInfo
        # -ffunction-sections/-fdata-sections with Ares): real count is shdr[0].sh_size.
        shnum = struct.unpack_from('<Q', data, shoff + 0x20)[0]
    names = section_names(data, shoff, shentsize, shnum)
    if section in names:
        return 0
    if '.init_array' not in names:
        return 0
    tmp = path.with_name(path.name + '.ra2tmp')
    subprocess.run([objcopy, '--rename-section', '.init_array=%s' % section, str(path), str(tmp)], check=True)
    tmp.replace(path)
    return 1


def defer_coff(path, data, coff_section=COFF_SECTION):
    """The x86_64 Windows build (lane Y13): each COFF object's .ctors section (the mingw-w64
    runtime's initialiser list) is renamed .yrini$m: the runtime no longer runs the pointers, lld
    keeps them in link order, grouped between yr_host_glue.cpp's .yrini$a and .yrini$z markers
    (lld sorts grouped sections by the part after the $), relocations and all."""
    nsects = struct.unpack_from('<H', data, 2)[0]
    optsize = struct.unpack_from('<H', data, 16)[0]
    changed = 0
    for i in range(nsects):
        s = 20 + optsize + 40 * i
        if bytes(data[s:s + 8]).rstrip(b'\0') == b'.ctors':
            data[s:s + 8] = coff_section.ljust(8, b'\0')
            changed += 1
    if changed:
        path.write_bytes(bytes(data))
    return changed


def defer(path, section=b'__yr_init_func', coff_section=COFF_SECTION, objcopy=''):
    data = bytearray(path.read_bytes())
    if data[:4] == ELF_MAGIC:
        return defer_elf(path, data, section.decode(), objcopy)
    if len(data) >= 20 and struct.unpack_from('<H', data, 0)[0] == IMAGE_FILE_MACHINE_AMD64:
        return defer_coff(path, data, coff_section)
    if struct.unpack_from('<I', data, 0)[0] != MH_MAGIC_64:
        return 0
    ncmds = struct.unpack_from('<I', data, 16)[0]
    off, changed = 32, 0
    for _ in range(ncmds):
        cmd, size = struct.unpack_from('<II', data, off)
        if cmd == LC_SEGMENT_64:
            nsects = struct.unpack_from('<I', data, off + 64)[0]
            s = off + 72
            for _ in range(nsects):
                name = bytes(data[s:s + 16]).rstrip(b'\0')
                flags = struct.unpack_from('<I', data, s + 64)[0]
                if name == b'__mod_init_func' and (flags & 0xFF) == S_MOD_INIT_FUNC_POINTERS:
                    data[s:s + 16] = section.ljust(16, b'\0')
                    struct.pack_into('<I', data, s + 64, flags & ~0xFF)   # S_REGULAR
                    changed += 1
                s += 80
        off += size
    if changed:
        path.write_bytes(bytes(data))
    return changed


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--inputs', type=Path)
    ap.add_argument('--object', type=Path, help='one object (an engine\'s ld -r output, lane Y8) instead of --inputs')
    ap.add_argument('--section', default='__yr_init_func', help='the section the pointers move to')
    ap.add_argument('--coff-section', default=COFF_SECTION.decode(), help='COFF: the section .ctors becomes (8 bytes at most)')
    ap.add_argument('--only', default='/gen-yr/units/', help='objects whose path contains this')
    ap.add_argument('--objcopy', default='', help='ELF objects (Android): the toolchain\'s llvm-objcopy')
    a = ap.parse_args()
    if a.object:
        paths = [a.object]
    else:
        paths = [Path(l.strip()) for l in a.inputs.read_text().splitlines() if l.strip() and a.only in l]
    n = sum(defer(p, a.section.encode(), a.coff_section.encode(), a.objcopy) for p in paths)
    print('defer_initializers: %d initialiser sections deferred in %d objects' % (n, len(paths)))


if __name__ == '__main__':
    main()
