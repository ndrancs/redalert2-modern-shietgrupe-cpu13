# llvm-objcopy and the oversized YR engine object

## Symptom (run 50309925041, ares-phobos lane)

```
llvm-objcopy: error: Link field value 0 in section .symtab_shndx is invalid
  llvm-objcopy --rename-section .init_array=yre_init yr-engine-one.o yr-engine-one.o.ra2tmp
subprocess.CalledProcessError ...
```

The YR one-executable partial link (`yr-engine-one.o`) has more sections than
the ELF16 section count holds, so it uses the extended numbering
(`e_shnum = 0`, the real count in `shdr[0].sh_size`) and a `.symtab_shndx`
section. llvm-objcopy (NDK 27, LLVM 18) refuses that object.

## Where it comes from

- `yr/combined.cmake:247-252`: `ld -r` makes `${out}`, then
  `yr/tools/defer_initializers.py --object ${out} --section __${engine}e_init`.
- `yr/tools/defer_initializers.py:40-59` (`defer_elf`): reads the extended
  section count correctly (`shnum == 0` -> `shdr[0].sh_size`, lines 50-53), then
  calls llvm-objcopy to rename `.init_array` (line 57).
- The rename is what keeps lld from turning the pointers into `DT_INIT_ARRAY`;
  `__start_/__stop_<section>` are then called by the host glue after the
  original data is loaded.

## Candidate fixes (not applied yet)

1. **Rename at link time instead of objcopy.** Give the `ld -r` step a tiny
   linker script that assigns the input `.init_array` to the output section
   `yre_init`, e.g. `SECTIONS { yre_init : { *(.init_array) } }` with `-T`.
   lld supports scripts for relocatable links; no objcopy on the giant object.
   Risk: the script must not disturb the other orphan sections - scope it to
   the one section with `INSERT` or a `--rename-section`-like assignment.
2. **Rename per input object before the partial link.** `defer_initializers.py
   --inputs <filelist>` already supports the per-unit path (docstring line 16),
   but the input objects are shared with other targets, so in-place mutation is
   unsafe (PLAN A08 notes exactly this); it would need copies.
3. **Own ELF rewrite.** Append the new name to `.shstrtab` and update
   `e_shoff`/`sh_name`/`sh_size`; no external tool. Most code, no build risk.

### Fix 1 validated locally (2026-12-18)

With NDK 27 `ld.lld` on three real YR unit objects:

```
ld.lld -r -T defer_init.ld -o defer_test.o a.o b.o c.o      -> exit 0
llvm-readelf -S defer_test.o:
  __yre_init  INIT_ARRAY  0000000000000000 04edf8 000018 00  WA  0 0 8
```

The script was `SECTIONS { __yre_init : { KEEP(*(.init_array)) } }
INSERT AFTER .init_array;`. The output has the renamed INIT_ARRAY section and
no `.init_array`, and lld keeps it where `.init_array` was, so the initialiser
order is unchanged. This is the same section type and name the working
llvm-objcopy path produces, so the host glue's `__start_/__stop_` markers keep
working - only the rename mechanism changes.


## Evidence to collect on the next run

- Whether the rerun of 50309925041 reproduces the objcopy error
  deterministically (the apk job's NDK-install failure in the same run looks
  like runner flakiness and is a separate issue).
- The section count of `yr-engine-one.o` (`readelf -S` in the ares lane), to
  confirm the >65,280 threshold rather than assuming it.

## Status: deterministic, fix applied

The rerun reproduced the objcopy error in the ares-phobos lane (the apk job
passed that time), so it is deterministic. The fix is fix 1 below:
a generated per-engine linker script (`${engine}e_init`) is passed as
`-Wl,-T,...` to the partial link (`yr/combined.cmake`), and
`defer_initializers.py` now skips an object whose section is already renamed
(name-based check), so llvm-objcopy is never run on the oversized object.

One detail the first attempt missed and the final link exposed: a script-created
output section is not an input section, so lld no longer synthesizes
`__start_/__stop_<section>` (the run failed with `undefined symbol:
__start_yre_init`). The generated script therefore defines both markers itself:

```
SECTIONS {
  yre_init : {
    __start_yre_init = .;
    KEEP(*(.init_array))
    __stop_yre_init = .;
  }
}
INSERT AFTER .init_array;
```

Validated locally with the NDK clang++ on real YR unit objects: the partial link
exits 0, `llvm-readelf -s` shows `__start_yre_init`/`__stop_yre_init` as GLOBAL
in section `yre_init`, and the defer step prints "0 initialiser sections
deferred".



## Measured locally (2026-12-18)

`llvm-readelf -h` on a sample of 10 YR unit objects in
`build/android-ares-2bbe99d`: section counts 533, 1836, 353, 970, 238, 864,
1087, 168, 39, 93 (average 618). With ~435 units in the YR one-executable
partial link that is on the order of 2.7e5 sections, far past the ELF16 limit,
so the extended numbering and `.symtab_shndx` are certainly present. Whether
llvm-objcopy rejects the object can then depend on the exact symbol-table
contents, which fits "passed many runs, failed this one" - the rerun decides.

