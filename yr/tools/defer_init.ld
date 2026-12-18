/* Moves the YR units' initialiser pointers out of .init_array at the partial
 * link, so lld does not turn them into DT_INIT_ARRAY. The host glue calls them
 * (__start_/__stop_<section>) once the original game data is loaded.
 * Replaces the llvm-objcopy rename, which rejects the oversized yr-engine-one.o
 * (extended section numbering, .symtab_shndx) - see
 * docs/subsystems/objcopy-limit.md. INSERT keeps .init_array's position, so the
 * initialiser order is unchanged. */
SECTIONS {
  __yre_init : { KEEP(*(.init_array)) }
}
INSERT AFTER .init_array;
