/****************************************************************************
 * arch/risc-v/src/ibex/ibex_mm_init.h
 ****************************************************************************/

#ifndef __ARCH_RISCV_SRC_IBEX_IBEX_MM_INIT_H
#define __ARCH_RISCV_SRC_IBEX_IBEX_MM_INIT_H

#include <nuttx/config.h>

#include "riscv_mmu.h"

/****************************************************************************
 * Public Function Prototypes
 ****************************************************************************/

/* Build the kernel page tables and enable the MMU.
 * Called once from the S-mode boot path while the MMU is still off.
 */

void ibex_mm_init(void);

#endif /* __ARCH_RISCV_SRC_IBEX_IBEX_MM_INIT_H */
