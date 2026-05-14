/****************************************************************************
 * arch/risc-v/src/ibex/ibex_irq_dispatch.c
 ****************************************************************************/

#include <nuttx/config.h>

#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>

#include <nuttx/arch.h>
#include <nuttx/irq.h>
#include <arch/mode.h>

#include "riscv_internal.h"
#include "chip.h"

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/* Emulate illegal sstatus CSR ops from user mode.
 *
 * Ibex has no A-extension, so libgcc emits CSR-based interrupt-disable
 * sequences for __atomic_* builtins. In user mode these trap with cause 2.
 * Since Ibex is single-hart and the kernel disables interrupts during
 * traps, the user-mode "atomic" sequences are already effectively atomic
 * if we just skip the CSR instruction.
 */

static bool ibex_try_emulate_user_sstatus(uintreg_t *regs)
{
  uintptr_t epc   = READ_CSR(CSR_EPC);
  uintptr_t insn  = READ_CSR(CSR_TVAL);
  uint32_t  csr;
  uint32_t  funct3;
  uint32_t  opcode;
  int       rd;
  bool      came_from_u;

  /* Only emulate if the trap came from U-mode. */

  came_from_u = (regs[REG_INT_CTX] & STATUS_PPP) == 0;
  if (!came_from_u)
    {
      return false;
    }

  opcode = insn & 0x7f;
  funct3 = (insn >> 12) & 0x7;
  csr    = (insn >> 20) & 0xfff;
  rd     = (insn >> 7)  & 0x1f;

  /* SYSTEM opcode, CSR functions (1..7 except 0), and CSR == sstatus. */

  if (opcode != 0x73 || funct3 == 0 || csr != 0x100)
    {
      return false;
    }

  /* Return 0 in rd (pretend sstatus reads as 0 from U-mode). */

  if (rd != 0)
    {
      regs[rd] = 0;
    }

  /* Advance epc past the 4-byte CSR instruction. */

  regs[REG_EPC] = epc + 4;
  return true;
}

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
  else if (irq == 2 && ibex_try_emulate_user_sstatus(regs))
    {
      /* Emulated successfully. Return without invoking riscv_doirq;
       * sepc has been advanced and rd updated.
       */
      return regs;
    }

  void *ret = riscv_doirq(irq, regs);

  return ret;
}
