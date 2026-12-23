# Boot for the FIDES-on-QEMU platform (RV64G, machine mode, QEMU virt).
  .option norelax
  .section .text.init,"ax"
  .globl _start
_start:
  la    sp, _stack_top
  la    t0, _trap_stack_top
  csrw  mscratch, t0
  la    t0, fides_trap_entry
  csrw  mtvec, t0
  li    t0, 0x6000              # mstatus.FS: enable the FPU
  csrs  mstatus, t0
  csrwi fcsr, 0
  la    t0, __bss_start         # zero .bss (includes the bounds table)
  la    t1, __bss_end
1:bgeu  t0, t1, 2f
  sd    zero, 0(t0)
  addi  t0, t0, 8
  j     1b
2:la    t5, __fides_bounds_table  # as startup_1.S: tell the hardware where the table is
  csrw  0x7fe, t5
  call  boot_main
3:j     3b
