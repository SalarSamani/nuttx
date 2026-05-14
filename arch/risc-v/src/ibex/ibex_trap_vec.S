/****************************************************************************
 * arch/risc-v/src/ibex/ibex_trap_vec.S
 *
 * Ibex-specific 256-byte-aligned trap-vector table.
 *
 * This Ibex variant forces mtvec[1:0] = 2'b01 (VECTORED) on every write.
 * With vectored mode:
 *   exception:   pc = { mtvec[31:8], 8'h00 }          (offset 0x00)
 *   irq cause N: pc = { mtvec[31:8], 8'h00 } + N*4
 *
 * The hardware routes irq_timer_i -> mip.irq_s_timer when mideleg[5]=1,
 * so the timer fires directly as an S-mode interrupt via EXC_PC_IRQ_S
 * (dispatched by stvec = __trap_vec in direct mode). No M-mode trampoline
 * is needed for the timer.
 *
 * All M-mode causes in this table jump to __trap_vec which reads
 * mcause/scause and dispatches uniformly.
 ****************************************************************************/

  .section .text
  .balign  256
  .global  ibex_trap_vec
  .type    ibex_trap_vec, @function

ibex_trap_vec:
  .org ibex_trap_vec + 0x00     /* synchronous exception           */
  j    __trap_vec
  .org ibex_trap_vec + 0x0c     /* cause  3: M software interrupt  */
  j    __trap_vec
  .org ibex_trap_vec + 0x1c     /* cause  7: M timer interrupt     */
  j    __trap_vec
  .org ibex_trap_vec + 0x2c     /* cause 11: M external interrupt  */
  j    __trap_vec

  /* Ibex fast/NM interrupts (cause 16..31) */
  .org ibex_trap_vec + 0x40
  j    __trap_vec               /* 16 */
  j    __trap_vec               /* 17 */
  j    __trap_vec               /* 18 */
  j    __trap_vec               /* 19 */
  j    __trap_vec               /* 20 */
  j    __trap_vec               /* 21 */
  j    __trap_vec               /* 22 */
  j    __trap_vec               /* 23 */
  j    __trap_vec               /* 24 */
  j    __trap_vec               /* 25 */
  j    __trap_vec               /* 26 */
  j    __trap_vec               /* 27 */
  j    __trap_vec               /* 28 */
  j    __trap_vec               /* 29 */
  j    __trap_vec               /* 30 */
  j    __trap_vec               /* 31 (NMI) */

  .org ibex_trap_vec + 0x80
  .size ibex_trap_vec, . - ibex_trap_vec
