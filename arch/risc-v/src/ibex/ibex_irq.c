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

  /* Ibex hardware masks the low 8 bits of mtvec for the M-mode
   * exception PC, so mtvec MUST be 256-byte aligned. The common
   * __trap_vec is only aligned to 64 bytes, so we point mtvec at our
   * 256-byte-aligned ibex_trap_vec trampoline (see ibex_trap_vec.S),
   * which immediately jumps to __trap_vec.
   */

  WRITE_CSR(CSR_MTVEC, (uintptr_t)ibex_trap_vec);

  /* Attach the synchronous-exception handlers (ecall_M for syscalls,
   * riscv_exception for misaligned/illegal/etc.). Without this, the
   * first ecall (from sched_unlock) traps with no handler and spins.
   * Matches the qemu-rv / fe310 pattern.
   */

  riscv_exception_attach();


#ifndef CONFIG_SUPPRESS_INTERRUPTS
  up_irq_enable();
#endif

}

void up_disable_irq(int irq)
{
  /* No external IRQs. */

  (void)irq;
}

void up_enable_irq(int irq)
{
  /* No external IRQs. */

  (void)irq;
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

  /* Read and set machine-mode global interrupt enable in mstatus. */

  oldstat = READ_AND_SET_CSR(CSR_STATUS, STATUS_IE);
  return oldstat;
}