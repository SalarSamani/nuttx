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

  /* This Ibex variant hard-wires mtvec to vectored mode (mtvec[1:0] is
   * forced to 2'b01 on every CSR write -- see ibex_cs_registers.sv).
   * On an M-mode IRQ the core jumps to {mtvec[31:8], 8'h00} + cause*4,
   * so mtvec MUST be 256-byte aligned and there must be a real jump
   * instruction at every cause slot. ibex_trap_vec is that table; each
   * slot routes to the common NuttX __trap_vec.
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
  if (irq == RISCV_IRQ_MTIMER)
    {
      __asm__ __volatile__(
        "csrrc x0, mie, %0"
        :
        : "r"(MIE_MTIE));
    }
  else if (irq == RISCV_IRQ_MSOFT)
    {
      __asm__ __volatile__(
        "csrrc x0, mie, %0"
        :
        : "r"(MIE_MSIE));
    }
}

void up_enable_irq(int irq)
{
  if (irq == RISCV_IRQ_MTIMER)
    {
      __asm__ __volatile__(
        "csrrs x0, mie, %0"
        :
        : "r"(MIE_MTIE));
    }
  else if (irq == RISCV_IRQ_MSOFT)
    {
      __asm__ __volatile__(
        "csrrs x0, mie, %0"
        :
        : "r"(MIE_MSIE));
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

  /* Read and set machine-mode global interrupt enable in mstatus. */

  oldstat = READ_AND_SET_CSR(CSR_STATUS, STATUS_IE);
  return oldstat;
}