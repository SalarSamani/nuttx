/****************************************************************************
 * arch/risc-v/src/ibex/ibex_irq.c
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/arch.h>
#include <nuttx/irq.h>
#include <stdint.h>

#include "riscv_internal.h"
#include "chip.h"

extern void __trap_vec(void);
extern void ibex_trap_vec(void);   /* 256-byte aligned trampoline */

void up_irqinitialize(void)
{
  /* In S-mode CSR_TVEC = stvec, which accepts direct mode (bits[1:0]=0).
   * In M-mode CSR_TVEC = mtvec. Ibex hardware-forces mtvec[1:0]=01
   * (vectored), so a direct-mode handler breaks: cause-7 timer jumps to
   * __trap_vec+0x1c (garbage). Use the 256-byte ibex_trap_vec table whose
   * per-cause slots each 'j __trap_vec'.
   */

#ifdef CONFIG_ARCH_USE_S_MODE
  WRITE_CSR(CSR_TVEC, (uintptr_t)__trap_vec);
#else
  WRITE_CSR(CSR_TVEC, (uintptr_t)ibex_trap_vec);
#endif

  riscv_exception_attach();

#ifndef CONFIG_SUPPRESS_INTERRUPTS
  up_irq_enable();
#endif
}

void up_disable_irq(int irq)
{
  if (irq == RISCV_IRQ_TIMER)
    {
      CLEAR_CSR(CSR_IE, IE_TIE);
    }
  else if (irq == RISCV_IRQ_SOFT)
    {
      CLEAR_CSR(CSR_IE, IE_SIE);
    }
}

void up_enable_irq(int irq)
{
  if (irq == RISCV_IRQ_TIMER)
    {
      SET_CSR(CSR_IE, IE_TIE);
    }
  else if (irq == RISCV_IRQ_SOFT)
    {
      SET_CSR(CSR_IE, IE_SIE);
    }
}

/****************************************************************************
 * Name: up_irq_enable
 *
 * Description:
 *   Globally enable interrupts (set MIE in mstatus). Ibex simple_system
 *   has no PLIC, so we do not touch any external-interrupt enable here.
 *
 ****************************************************************************/

irqstate_t up_irq_enable(void)
{
  irqstate_t oldstat;

  oldstat = READ_AND_SET_CSR(CSR_STATUS, STATUS_IE);
  return oldstat;
}