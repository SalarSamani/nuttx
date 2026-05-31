/****************************************************************************
 * arch/risc-v/src/ibex/ibex_head.S
 ****************************************************************************/

#include <nuttx/config.h>
#include "chip.h"

/* Vector table at 0x100000 (boot_addr_i).
 * Ibex resets to {boot_addr_i[31:8], 8'h80}, i.e. offset 0x80 within this
 * section.  Fill the first 0x80 bytes with the default exception handler,
 * then place the reset jump at exactly offset 0x80.
 */
    .section .vectors, "ax", @progbits
    .option  norvc
    .org     0x00
    .rept    32
    jal      x0, __trap_halt      /* default handler for all 32 slots */
    .endr
    /* offset 0x80 — the Ibex reset vector */
    .org     0x80
    jal      x0, __start

    .section .boot.text, "ax", @progbits
    .global  __start
    .global  _start
    .type    __start, @function

__start:
_start:
    /* Set up the initial stack pointer at the top of RAM */
    la    sp, IBEX_IDLESTACK_TOP

    /* MMU is OFF here.  Use physical-address symbols (_sbss_pma/_ebss_pma,
     * _sdata_pma/_edata_pma) from the linker script — the regular
     * _sbss/_sdata/... symbols are VMAs in the still-unmapped kernel
     * virtual window.  _eronly is already a physical LMA in kflash.
     */

    /* Clear .bss (physical ksram) */
    la    t0, _sbss_pma
    la    t1, _ebss_pma
1:
    bgeu  t0, t1, 2f
    sw    zero, 0(t0)
    addi  t0, t0, 4
    j     1b
2:

    /* Copy .data from _eronly (LMA in kflash) to its PMA in ksram */
    la    t0, _eronly
    la    t1, _sdata_pma
    la    t2, _edata_pma
3:
    bgeu  t1, t2, 4f
    lw    t3, 0(t0)
    sw    t3, 0(t1)
    addi  t0, t0, 4
    addi  t1, t1, 4
    j     3b
4:

    /* Sign-of-life: write "BOOT\n" to the output register so we know
     * the reset vector ran even before any C code executes.
     */
    li    t0, 0x00020000      /* IBEX_SIM_CTRL_BASE + IBEX_SIM_CTRL_OUT */
    li    t1, 'B'
    sb    t1, 0(t0)
    li    t1, 'O'
    sb    t1, 0(t0)
    li    t1, 'O'
    sb    t1, 0(t0)
    li    t1, 'T'
    sb    t1, 0(t0)
    li    t1, '\n'
    sb    t1, 0(t0)

    /* Identity-map 0..2MB: write L1 PTE[0] -> l0_table */
    la    t0, l0_table
    ori   t0, t0, 0x01          /* V */
    csrw  0x5C0, t0
    sfence.vma x0, x0

    /* Delegate all exceptions/interrupts to S-mode so traps populate
     * scause/sepc/stval and route through stvec. */
    li    t0, 0xFFFF
    csrw  medeleg, t0
    csrw  mideleg, t0

    /* Same vector table for S-mode (stvec = __trap_halt, direct mode) */
    la    t0, 0x100000
    ori   t0, t0, 0x01          /* vector mode */
    csrw  stvec, t0

    /* Stage satp (Sv32, MODE=1) — takes effect on entry to S-mode */
    la    t0, l0_table
    srli  t0, t0, 12
    li    t1, 0x80000000
    or    t0, t0, t1
    csrw  satp, t0
    sfence.vma x0, x0

    /* mstatus.MPP = 01 (S-mode) */
    csrr  t0, mstatus
    li    t1, ~(3 << 11)
    and   t0, t0, t1
    li    t1, (1 << 11)
    or    t0, t0, t1
    csrw  mstatus, t0

    /* mret -> s_entry in S-mode with MMU on */
    la    t0, s_entry
    csrw  mepc, t0
    mret

s_entry:
    /* Set up a valid S-mode stack. The idle stack lives in ksram; use
     * its kernel VMA so the SP is reachable through the MMU. */
    la    sp, __stack_top

    /* Print "MMU Active\n" via the post-MMU VA to verify translation. */
    li    t0, 0x02000000      /* sim OUT, UART_VIRTUAL_BASE (256B page) */
    li    t1, 'M'
    sb    t1, 0(t0)
    li    t1, 'M'
    sb    t1, 0(t0)
    li    t1, 'U'
    sb    t1, 0(t0)
    li    t1, ' '
    sb    t1, 0(t0)
    li    t1, 'A'
    sb    t1, 0(t0)
    li    t1, 'c'
    sb    t1, 0(t0)
    li    t1, 't'
    sb    t1, 0(t0)
    li    t1, 'i'
    sb    t1, 0(t0)
    li    t1, 'v'
    sb    t1, 0(t0)
    li    t1, 'e'
    sb    t1, 0(t0)
    li    t1, '\n'
    sb    t1, 0(t0)

    call  ibex_start
    call  ibex_sim_halt

    /* Halt the simulator. Use the PHYSICAL sim CTRL address so it works
     * regardless of how the kvma window is mapped.
     */
    li    t0, 0x00020008
    li    t1, 1
    sw    t1, 0(t0)
5:
    j     5b

    .size __start, . - __start

    .balign 256
    .global __trap_halt
    .type   __trap_halt, @function
__trap_halt:
    /* Preserve trapped ra (return-address of the last call) before any
     * jal in this handler overwrites it. */
    mv      t5, ra

    li      t0, 0x00020000      /* physical sim OUT */

    li      t1, 'T'; sb t1, 0(t0)
    li      t1, 'R'; sb t1, 0(t0)
    li      t1, 'A'; sb t1, 0(t0)
    li      t1, 'P'; sb t1, 0(t0)
    li      t1, '\n'; sb t1, 0(t0)

    /* S-mode trap CSRs */
    li      t1, 's'; sb t1, 0(t0)
    li      t1, 'c'; sb t1, 0(t0)
    li      t1, '='; sb t1, 0(t0)
    csrr    t2, scause
    jal     ra, __print_hex32
    li      t1, '\n'; sb t1, 0(t0)

    li      t1, 's'; sb t1, 0(t0)
    li      t1, 'p'; sb t1, 0(t0)
    li      t1, '='; sb t1, 0(t0)
    csrr    t2, sepc
    jal     ra, __print_hex32
    li      t1, '\n'; sb t1, 0(t0)

    li      t1, 's'; sb t1, 0(t0)
    li      t1, 'v'; sb t1, 0(t0)
    li      t1, '='; sb t1, 0(t0)
    csrr    t2, stval
    jal     ra, __print_hex32
    li      t1, '\n'; sb t1, 0(t0)

    li      t1, 's'; sb t1, 0(t0)
    li      t1, 's'; sb t1, 0(t0)
    li      t1, '='; sb t1, 0(t0)
    csrr    t2, sstatus
    jal     ra, __print_hex32
    li      t1, '\n'; sb t1, 0(t0)

    /* (M-mode CSRs cannot be read from S-mode — would re-trap.) */

    /* Trapped ra (= addr after last `call`) and satp */
    li      t1, 'r'; sb t1, 0(t0)
    li      t1, 'a'; sb t1, 0(t0)
    li      t1, '='; sb t1, 0(t0)
    mv      t2, t5
    jal     ra, __print_hex32
    li      t1, '\n'; sb t1, 0(t0)

    li      t1, 'S'; sb t1, 0(t0)
    li      t1, 'P'; sb t1, 0(t0)
    li      t1, '='; sb t1, 0(t0)
    csrr    t2, satp
    jal     ra, __print_hex32
    li      t1, '\n'; sb t1, 0(t0)

    li      t3, 0x00020008
    li      t4, 1
    sw      t4, 0(t3)
1:  j       1b
    .size __trap_halt, . - __trap_halt

    .type   __print_hex32, @function
__print_hex32:
    li      t3, 8
2:  addi    t3, t3, -1
    slli    t4, t3, 2
    srl     t1, t2, t4
    andi    t1, t1, 0xF
    li      t4, 10
    blt     t1, t4, 3f
    addi    t1, t1, 'a' - 10
    j       4f
3:  addi    t1, t1, '0'
4:  sb      t1, 0(t0)
    bnez    t3, 2b
    ret
    .size __print_hex32, . - __print_hex32

    .section .boot.rodata, "a", @progbits
    .balign 256
l0_table:
    /* === PG_256B sub-table (bytes 0..63), indexed by lin0 === */
    .word   exp0_table_lo0  + 0x01   /* lin0=0  identity 0x00000000..0x000000FF */
    .word   0                        /* lin0=1  unused */
    .word   exp0_table_io   + 0x01   /* lin0=2  IO devs 0x02000000..0x020000FF */
    .fill   20, 1, 0                 /* lin0=3..7 unused */
    .word   exp0_table_kvma + 0x01   /* lin0=8  kernel VMA 0x08000000..0x080000FF */
    .fill   28, 1, 0                 /* lin0=9..15 unused */

    /* === PG_4KB sub-table (bytes 64..127), indexed by lin0 === */
    .word   exp1_table_lo0  + 0x01   /* lin0=0  identity 0x00001000..0x0000FFFF */
    .word   0                        /* lin0=1  unused */
    .word   exp1_table_lo0  + 0x01   /* lin0=2  IO win 0x02001000..0x0200FFFF  */
    .fill   20, 1, 0                 /* lin0=3..7 unused */
    .word   exp1_table_kvma + 0x01   /* lin0=8  kernel VMA 0x08001000..0x0800FFFF */
    .fill   28, 1, 0                 /* lin0=9..15 unused */

    /* === PG_64KB sub-table (bytes 128..191), indexed by lin0 === */
    .word   exp2_table_lo0  + 0x01   /* lin0=0  identity 0x00010000..0x000FFFFF */
    .word   0                        /* lin0=1  unused */
    .word   exp2_table_lo0  + 0x01   /* lin0=2  IO win 0x02010000..0x020FFFFF  */
    .fill   20, 1, 0                 /* lin0=3..7 unused */
    .word   exp2_table_kvma + 0x01   /* lin0=8  kernel VMA 0x08010000..0x080FFFFF */
    .fill   28, 1, 0                 /* lin0=9..15 unused */

    /* === PG_1MB sub-table (bytes 192..255), indexed by lin0 === */
    .word   exp3_table_lo0  + 0x01   /* lin0=0  identity 1MB at PA 0x00100000  */
    .fill   60, 1, 0                 /* lin0=1..15 unused */

/* --- Identity-map L3 tables (lin0=0,1 -> physical 0..2MB) --- */

    .balign 256
exp0_table_lo0:
    /* 16 x 256B: 0x00000..0x00FFF */
    .word   0x00000000 | 0xEF
    .word   0x00000100 | 0xEF
    .word   0x00000200 | 0xEF
    .word   0x00000300 | 0xEF
    .word   0x00000400 | 0xEF
    .word   0x00000500 | 0xEF
    .word   0x00000600 | 0xEF
    .word   0x00000700 | 0xEF
    .word   0x00000800 | 0xEF
    .word   0x00000900 | 0xEF
    .word   0x00000A00 | 0xEF
    .word   0x00000B00 | 0xEF
    .word   0x00000C00 | 0xEF
    .word   0x00000D00 | 0xEF
    .word   0x00000E00 | 0xEF
    .word   0x00000F00 | 0xEF

    .balign 64
exp0_table_io:
    /* IO device 256B pages, indexed by exp0:
     *   exp0=0  UART  VA 0x02000000 -> PA 0x00020000
     *   exp0=1  Timer VA 0x02000100 -> PA 0x00030000
     *   exp0=2  Disk  VA 0x02000200 -> PA 0x00040000
     */
    .word   0x00020000 | 0xEF        /* exp0=0  UART  */
    .word   0x00030000 | 0xEF        /* exp0=1  Timer */
    .word   0x00040000 | 0xEF        /* exp0=2  Disk  */
    .fill   52, 1, 0                 /* exp0=3..15 unused */

    .balign 64
exp1_table_lo0:
    /* index 0 unused; 15 x 4KB: 0x01000..0x0FFFF */
    .word   0
    .word   0x00001000 | 0xEF
    .word   0x00002000 | 0xEF
    .word   0x00003000 | 0xEF
    .word   0x00004000 | 0xEF
    .word   0x00005000 | 0xEF
    .word   0x00006000 | 0xEF
    .word   0x00007000 | 0xEF
    .word   0x00008000 | 0xEF
    .word   0x00009000 | 0xEF
    .word   0x0000A000 | 0xEF
    .word   0x0000B000 | 0xEF
    .word   0x0000C000 | 0xEF
    .word   0x0000D000 | 0xEF
    .word   0x0000E000 | 0xEF
    .word   0x0000F000 | 0xEF

    .balign 64
exp2_table_lo0:
    /* index 0 unused; 15 x 64KB: 0x10000..0xFFFFF */
    .word   0
    .word   0x00010000 | 0xEF
    .word   0x00020000 | 0xEF
    .word   0x00030000 | 0xEF
    .word   0x00040000 | 0xEF
    .word   0x00050000 | 0xEF
    .word   0x00060000 | 0xEF
    .word   0x00070000 | 0xEF
    .word   0x00080000 | 0xEF
    .word   0x00090000 | 0xEF
    .word   0x000A0000 | 0xEF
    .word   0x000B0000 | 0xEF
    .word   0x000C0000 | 0xEF
    .word   0x000D0000 | 0xEF
    .word   0x000E0000 | 0xEF
    .word   0x000F0000 | 0xEF

    .balign 64
exp3_table_lo0:
    /* index 0 unused; 1 x 1MB: 0x100000..0x1FFFFF; rest unused */
    .word   0
    .word   0x00100000 | 0xEF
    .fill   56, 1, 0

/* --- Kernel VMA L3 tables (lin0=8): VA 0x08000000..0x080FFFFF -> kflash/ksram/pgram
 *   kflash  VA 0x08000000..0x0803FFFF -> PA 0x00100000..0x0013FFFF (256K)
 *   ksram   VA 0x08040000..0x0805FFFF -> PA 0x00140000..0x0015FFFF (128K)
 *   pgram   VA 0x08060000..0x080FFFFF -> PA 0x00160000..0x001FFFFF (640K)
 */

    .balign 256
exp0_table_kvma:
    /* 16 x 256B covering kflash VA 0x08000000..0x080000FF -> PA 0x00100000.. */
    .word   0x00100000 | 0xEF
    .word   0x00100100 | 0xEF
    .word   0x00100200 | 0xEF
    .word   0x00100300 | 0xEF
    .word   0x00100400 | 0xEF
    .word   0x00100500 | 0xEF
    .word   0x00100600 | 0xEF
    .word   0x00100700 | 0xEF
    .word   0x00100800 | 0xEF
    .word   0x00100900 | 0xEF
    .word   0x00100A00 | 0xEF
    .word   0x00100B00 | 0xEF
    .word   0x00100C00 | 0xEF
    .word   0x00100D00 | 0xEF
    .word   0x00100E00 | 0xEF
    .word   0x00100F00 | 0xEF

    .balign 64
exp1_table_kvma:
    /* 15 x 4KB covering kflash VA 0x08001000..0x0800FFFF -> PA 0x00101000.. */
    .word   0
    .word   0x00101000 | 0xEF
    .word   0x00102000 | 0xEF
    .word   0x00103000 | 0xEF
    .word   0x00104000 | 0xEF
    .word   0x00105000 | 0xEF
    .word   0x00106000 | 0xEF
    .word   0x00107000 | 0xEF
    .word   0x00108000 | 0xEF
    .word   0x00109000 | 0xEF
    .word   0x0010A000 | 0xEF
    .word   0x0010B000 | 0xEF
    .word   0x0010C000 | 0xEF
    .word   0x0010D000 | 0xEF
    .word   0x0010E000 | 0xEF
    .word   0x0010F000 | 0xEF

    .balign 64
exp2_table_kvma:
    /* 15 x 64KB covering VA 0x08010000..0x080FFFFF:
     *   exp2=1..3  kflash PA 0x00110000..0x0013FFFF
     *   exp2=4..5  ksram  PA 0x00140000..0x0015FFFF
     *   exp2=6..15 pgram  PA 0x00160000..0x001FFFFF
     */
    .word   0
    .word   0x00110000 | 0xEF
    .word   0x00120000 | 0xEF
    .word   0x00130000 | 0xEF
    .word   0x00140000 | 0xEF
    .word   0x00150000 | 0xEF
    .word   0x00160000 | 0xEF
    .word   0x00170000 | 0xEF
    .word   0x00180000 | 0xEF
    .word   0x00190000 | 0xEF
    .word   0x001A0000 | 0xEF
    .word   0x001B0000 | 0xEF
    .word   0x001C0000 | 0xEF
    .word   0x001D0000 | 0xEF
    .word   0x001E0000 | 0xEF
    .word   0x001F0000 | 0xEF