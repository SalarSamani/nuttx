/****************************************************************************
 * arch/risc-v/src/ibex/chip.h
 ****************************************************************************/

#ifndef __ARCH_RISCV_SRC_IBEX_CHIP_H
#define __ARCH_RISCV_SRC_IBEX_CHIP_H

#include <nuttx/config.h>

#define IBEX_RAM_BASE        0x00100000
#define IBEX_RAM_SIZE        0x00100000   /* 1 MiB */
#define IBEX_RAM_END         (IBEX_RAM_BASE + IBEX_RAM_SIZE)

/* I/O sizes (one 256B page each) */
#define UART_SIZE            0x100
#define TIMER_SIZE           0x100
#define DISK_SIZE            0x100

/* Physical MMIO bases (raw hardware) */
#define IO_PHYSICAL_BASE     0x00020000
#define UART_PHYSICAL_BASE   0x00020000
#define TIMER_PHYSICAL_BASE  0x00030000
#define DISK_PHYSICAL_BASE   0x00040000

/* Virtual MMIO bases (post-MMU) */
#define IO_VIRTUAL_BASE      (0x02000000)
#define UART_VIRTUAL_BASE    (IO_VIRTUAL_BASE + 0x000)  /* 256B page exp0=0 */
#define TIMER_VIRTUAL_BASE   (IO_VIRTUAL_BASE + 0x100)  /* 256B page exp0=1 */
#define DISK_VIRTUAL_BASE    (IO_VIRTUAL_BASE + 0x200)  /* 256B page exp0=2 */

/* sim_ctrl device (UART): use virtual base post-MMU */
#define IBEX_SIM_CTRL_BASE   UART_VIRTUAL_BASE
#define IBEX_SIM_CTRL_OUT    0x00   /* write a byte: emit a character    */
#define IBEX_SIM_CTRL_IN     0x10   /* read a byte: receive a character  */
#define IBEX_SIM_CTRL_CTRL   0x08   /* write 1: halt the simulation      */

#define IBEX_TIMER_BASE      TIMER_VIRTUAL_BASE

#define IBEX_IDLESTACK_TOP   IBEX_RAM_END
#define IBEX_IDLESTACK_BASE  (IBEX_IDLESTACK_TOP - CONFIG_IDLETHREAD_STACKSIZE)

#ifndef __ASSEMBLY__

/* Halt the Ibex simulator (writes 1 to IBEX_SIM_CTRL_CTRL).  Never returns.
 * Implemented as a naked function (no stack frame) so it is safe to call
 * before any usable stack exists.
 */

void ibex_sim_halt(void) __attribute__((noreturn));

#endif /* __ASSEMBLY__ */

#endif /* __ARCH_RISCV_SRC_IBEX_CHIP_H */