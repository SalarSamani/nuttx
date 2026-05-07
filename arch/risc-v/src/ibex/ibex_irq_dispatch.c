/****************************************************************************
 * arch/risc-v/src/ibex/ibex_irq_dispatch.c
 ****************************************************************************/

#include <nuttx/config.h>

#include <stdint.h>
#include <sys/types.h>

#include <nuttx/arch.h>
#include <nuttx/irq.h>

#include "riscv_internal.h"
#include "chip.h"

/****************************************************************************
 * Public Functions
 ****************************************************************************/

void *riscv_dispatch_irq(uintreg_t vector, uintreg_t *regs)
{

  int irq = vector & RISCV_IRQ_MASK;

  /* Asynchronous (interrupt) vs synchronous (exception). Ibex
   * simple_system has no PLIC and no external interrupt source wired up,
   * so async IRQs can only be timer or software. Map them onto the
   * canonical RISC-V async IRQ numbers and let riscv_doirq dispatch.
   */

  if ((vector & RISCV_IRQ_BIT) != 0)
    {
      irq += RISCV_IRQ_ASYNC;
    }

  return riscv_doirq(irq, regs);
}
