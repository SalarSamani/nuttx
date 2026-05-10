/****************************************************************************
 * arch/risc-v/src/ibex/ibex_trap_vec.S
 *
 * Ibex-specific 256-byte-aligned trap-vector table.
 *
 * This Ibex variant (see ibex_cs_registers.sv) forces mtvec[1:0] = 2'b01
 * on every CSR write to mtvec, i.e. the core is hard-wired to VECTORED
 * mode -- DIRECT mode is not supported by the hardware. With vectored
 * mode the IF stage computes (see ibex_if_stage.sv exc_pc_mux):
 *
 *   exception:   pc = { mtvec[31:8], 8'h00 }                  (offset 0x00)
 *   irq cause N: pc = { mtvec[31:8], 8'h00 } + N*4
 *
 * The base must therefore be 256-byte aligned, and each interrupt cause
 * needs a real instruction at its slot. We park `j __trap_vec` at every
 * slot Ibex can dispatch to, so the common NuttX trap entry handles
 * everything uniformly. mcause is preserved across the jump and is read
 * by riscv_dispatch_irq to figure out the source.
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

  /* Ibex fast/NM interrupts (cause 16..31). Fill each slot so a spurious
   * fast-IRQ never executes zeros.
   */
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
