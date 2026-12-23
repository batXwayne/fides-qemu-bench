#!/bin/sh -e
# Build the uninstrumented platform pieces once: model, boot, nolibc, dlmalloc, fides_wrappers, linker script.
. "$(dirname "$0")/env.sh"
L=$BENCH/lib; mkdir -p $L; P=$BENCH/platform
sed -n '/^struct fides_global_record {/,/^}$/p' "$BOOT/src/startup_2_org.c" > $P/_init_globals.inc
sed -n '/FIDES: one record per tagged global/,/__stop_fides_global_relocs = . );/p' \
    "$BOOT/compartment_testcases/hardware_tests/linker.x" > $P/_sections.inc
echo "  }" >> $P/_sections.inc
for f in _init_globals _sections; do [ -s $P/$f.inc ] || { echo "EXTRACT FAILED: $f"; exit 1; }; done
{ printf '#include <errno.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n#include <unistd.h>\n\n'
  sed -n '/^static uintptr_t sbrk_start;$/,/^#include "dlmalloc.i"$/p' "$NL/sysdeps_riscv.c"; } > $L/dl.c
grep -q '#include "dlmalloc.i"' $L/dl.c || { echo "EXTRACT FAILED: dl.c"; exit 1; }

$BIN/clang-11 --target=riscv64-unknown-elf -march=rv64g -mabi=lp64d -c $P/start.S -o $L/start.o
$BIN/clang-11 --target=riscv64-unknown-elf -march=rv64g -mabi=lp64d -c $P/trap.S -o $L/fides_trap.o
$BIN/clang-11 $CF -fno-builtin -c $P/fides_model.c -o $L/fides_model.o
$BIN/clang-11 $CF -I$P -c $P/boot.c -o $L/boot.o
$BIN/clang-11 $CF -I$P -DFIDES_INJECT=1 -c $P/boot.c -o $L/boot_inj1.o
$BIN/clang-11 $CF -I$P -DFIDES_INJECT=2 -c $P/boot.c -o $L/boot_inj2.o
$BIN/clang-11 $CF -I$P -DFIDES_DUMP_HEX -c $P/boot.c -o $L/boot_hex.o
$BIN/clang-11 $CF -c $P/stubs.c -o $L/stubs.o
$BIN/clang-11 $CF -include stdint.h -Wall -Wno-parentheses -Werror -Wno-void-pointer-to-int-cast -c "$NL/fides_wrappers.c" -o $L/fides_wrappers.o
$BIN/clang-11 $CF -I$NL -w -c $L/dl.c -o $L/dl.o
for f in memchr memcmp memcpy memmove memset strchr strchrnul strcmp strcspn strlen strncmp strncpy strrchr strstr stpncpy ctype strtol; do
  $BIN/clang-11 $CF -include stdint.h -w -c "$NL/$f.c" -o $L/nl_$f.o
done
$BIN/clang-11 $CF -c $P/extras.c -o $L/nl_extras.o
rm -f $L/libnolibc.a; $BIN/llvm-ar rcs $L/libnolibc.a $L/nl_*.o

{ printf 'OUTPUT_ARCH( "riscv" )\nENTRY( _start )\nSECTIONS\n{\n  . = 0x80000000;\n'
  printf '  .text : {\n    KEEP(*(.text.init))\n    . = ALIGN(16); __model_start = .;\n    *(.text.model)\n    *fides_model.o(.text .text.* .rodata .rodata.*)\n    __model_end = .;\n    *(.text .text.*)\n  }\n'
  printf '  . = ALIGN(16);\n  .rodata : { *(.rodata .rodata.*) *(.srodata .srodata.*) }\n\n'
  cat $P/_sections.inc
  printf '\n  . = ALIGN(16);\n  .data : { *(.data .data.*) *(.sdata .sdata.*) }\n'
  printf '  . = ALIGN(16); __bss_start = .;\n  .bss : { *(.bss .bss.*) *(.sbss .sbss.*) *(COMMON) }\n  . = ALIGN(16); __bss_end = .;\n'
  printf '  . = ALIGN(4096); _heap_start = .; . = . + 0x1000000; _heap_end = .;\n'
  printf '  . = ALIGN(16); . = . + 0x100000; _stack_top = .;\n  . = . + 0x10000; _trap_stack_top = .;\n'
  printf '  . = ALIGN(8);\n  .dumplist : { PROVIDE(__dumplist_start = .); KEEP(*(.dumplist)) PROVIDE(__dumplist_end = .); }\n}\n'; } > $L/link.x
echo "lib OK: $(ls $L/*.o | wc -l | tr -d ' ') objects"
