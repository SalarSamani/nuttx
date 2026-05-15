/****************************************************************************
 * arch/risc-v/src/ibex/ibex_boot.c
 *
 * Boot entry for Ibex super-ibex. Two-phase:
 *   - ibex_start (M-mode):  configure PMP, delegate, mret -> S-mode
 *   - ibex_start_s (S-mode): build page tables, enable MMU, call nx_start
 *
 * Modeled on arch/risc-v/src/qemu-rv/qemu_rv_start.c.
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/arch.h>
#include <nuttx/init.h>

#include <stdint.h>

#include "riscv_internal.h"
#include "riscv_percpu.h"

/* Forward decls. */

extern void __trap_vec(void);
extern void ibex_trap_vec(void);
extern void nx_start(void);
extern void ibex_mm_init(void);

/* Part 1 already provides this in arch/risc-v/src/ibex/ibex_lowputc.c.
 * We just print a one-character marker so the log shows the privilege
 * transition is happening.
 */

extern void riscv_lowputc(char ch);

#ifdef CONFIG_BUILD_KERNEL

/****************************************************************************
 * Name: ibex_start_s
 *
 * Description:
 *   The S-mode entry point. Reached via mret from ibex_start. The MMU is
 *   still off here; we build the kernel page tables and turn it on, then
 *   continue into the normal NuttX boot flow.
 ****************************************************************************/

void ibex_start_s(int mhartid)
{
  /* Mandatory: install the per-CPU pointer in sscratch BEFORE the first
   * trap can fire. Common-code trap entry derefs sscratch.
   */

  riscv_percpu_add_hart(mhartid);

  /* Set the S-mode trap vector in direct mode. __trap_vec reads scause
   * itself and dispatches. ibex_trap_vec is the M-mode vectored table
   * whose slots are at M-mode cause offsets; the S-mode timer fires at
   * cause 5 (offset 0x14) which has no entry there.
   * Note: the hardware-forced-vectored constraint applies only to mtvec,
   * not stvec.
   */

  WRITE_CSR(CSR_STVEC, ((uintptr_t)ibex_trap_vec) | 0x1 /* vector mode */);

  /* Build kernel page tables and enable the MMU. */

  ibex_mm_init();

  /* Now in S-mode with the MMU on. */

  riscv_lowputc('S');
  riscv_lowputc('M');
  riscv_lowputc('O');
  riscv_lowputc('D');
  riscv_lowputc('E');
  riscv_lowputc('\n');

  nx_start();

  for (; ; );
}

#endif /* CONFIG_BUILD_KERNEL */

/****************************************************************************
 * Name: ibex_start
 *
 * Description:
 *   The M-mode entry from __start in head.S. In flat builds this is the
 *   final entry (calls nx_start directly). In kernel builds we do the
 *   minimum M-mode work and mret into ibex_start_s.
 *
 *   head.S (from Part 1) has already set up sp, cleared .bss, and copied
 *   .data from kflash to ksram by the time we arrive here. We do NOT
 *   re-clear BSS in C; head.S already did it.
 ****************************************************************************/

void ibex_start(int mhartid)
{
#ifdef CONFIG_BUILD_KERNEL

  /* M-mode prologue: PMP, delegation, mret into S-mode. */

  /* Disable MMU in M-mode (will be re-enabled in S-mode). */

  WRITE_CSR(CSR_SATP, 0x0);

  /* PMP entry 0: allow S/U access to the whole 4 GiB. Without this the
   * first S-mode fetch faults.
   */

  // WRITE_CSR(CSR_PMPADDR0, 0xffffffffu);
  // WRITE_CSR(CSR_PMPCFG0, 0x0f);          /* L=0, A=TOR, X=W=R=1 */

  /* Delegate all S-mode-relevant exceptions and interrupts to S-mode.
   * The hardware routes irq_timer_i -> mip.irq_s_timer when mideleg[5]=1,
   * so the timer fires directly as an S-mode interrupt (no M-mode trampoline).
   */

  WRITE_CSR(CSR_MEDELEG, 0xffffu);
  WRITE_CSR(CSR_MIDELEG,
            (1u << 1) | (1u << 5) | (1u << 9));  /* SSIP, STIP, SEIP */

  /* mstatus: set MPP = 01 (S-mode) so the upcoming mret drops us to S. */

  uintptr_t ms = READ_CSR(CSR_MSTATUS);
  ms &= ~MSTATUS_MPPM;     /* clear MPP[1:0] */
  ms |= MSTATUS_MPPS;      /* MPP = 01b (S-mode) */
  WRITE_CSR(CSR_MSTATUS, ms);

  /* Set mepc to ibex_start_s. mret will jump there in S-mode. */

  WRITE_CSR(CSR_MEPC, (uintptr_t)ibex_start_s);

  /* Pass mhartid in a0 (already in a0 — call convention) and call mret */
  register uintptr_t a0_reg asm("a0") = 0;
  __asm__ volatile(
    "mret"
    :
    : "r"(a0_reg)
    : "memory");

  /* Not reached. */
  for (; ; );

#else /* flat build */

  /* The same as Parts 1 and 2: run everything in M-mode. */

  riscv_lowputc('B');
  riscv_lowputc('O');
  riscv_lowputc('O');
  riscv_lowputc('T');
  riscv_lowputc('\n');


  // riscv_percpu_add_hart(mhartid);
  nx_start();

  for (; ; );

#endif
}