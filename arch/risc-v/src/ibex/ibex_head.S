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
    jal      x0, __start          /* default handler for all 32 slots */
    .endr
    /* offset 0x80 — the Ibex reset vector */
    .org     0x80
    jal      x0, __start

    .section .text.start, "ax", @progbits
    .global  __start
    .global  _start
    .type    __start, @function

__start:
_start:
    /* Set up the initial stack pointer at the top of RAM */
    la    sp, IBEX_IDLESTACK_TOP

    /* Clear .bss */
    la    t0, _sbss
    la    t1, _ebss
1:
    bgeu  t0, t1, 2f
    sw    zero, 0(t0)
    addi  t0, t0, 4
    j     1b
2:

    /* Copy .data from _eronly to _sdata..._edata.
     * (No-op in simulator, included for portability.) */
    la    t0, _eronly
    la    t1, _sdata
    la    t2, _edata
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

    /* Jump to C */
    call  ibex_start

    /* If ibex_start ever returns, halt the simulator */
    li    t0, 0x00020008      /* IBEX_SIM_CTRL_BASE + IBEX_SIM_CTRL_CTRL */
    li    t1, 1
    sw    t1, 0(t0)
5:
    j     5b

    .size __start, . - __start