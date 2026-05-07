/****************************************************************************
 * arch/risc-v/src/ibex/chip.h
 ****************************************************************************/

#ifndef __ARCH_RISCV_SRC_IBEX_CHIP_H
#define __ARCH_RISCV_SRC_IBEX_CHIP_H

#include <nuttx/config.h>

#define IBEX_RAM_BASE        0x00100000
#define IBEX_RAM_SIZE        0x00100000   /* 1 MiB */
#define IBEX_RAM_END         (IBEX_RAM_BASE + IBEX_RAM_SIZE)

#define IBEX_SIM_CTRL_BASE   0x00020000
#define IBEX_SIM_CTRL_OUT    0x00   /* write a byte: emit a character    */
#define IBEX_SIM_CTRL_IN     0x10   /* read a byte: receive a character  */
#define IBEX_SIM_CTRL_CTRL   0x08   /* write 1: halt the simulation      */

#define IBEX_TIMER_BASE      0x00030000

#define IBEX_IDLESTACK_TOP   IBEX_RAM_END
#define IBEX_IDLESTACK_BASE  (IBEX_IDLESTACK_TOP - CONFIG_IDLETHREAD_STACKSIZE)

#endif /* __ARCH_RISCV_SRC_IBEX_CHIP_H */