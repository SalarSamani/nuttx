/****************************************************************************
 * arch/risc-v/src/ibex/ibex_trap_vec.S
 *
 * Ibex-specific 256-byte-aligned trap-vector trampoline.
 *
 * Ibex hardware masks the low 8 bits of mtvec for the M-mode exception
 * PC (see Ibex RTL, exc_pc_mux):
 *
 *   exc_pc = { csr_mtvec_i[31:8], 8'h00 };
 *
 * That means mtvec MUST be aligned to 256 bytes on this core. The
 * generic NuttX __trap_vec is only aligned to 64 bytes, so pointing
 * mtvec directly at it sends the CPU 0..192 bytes earlier into random
 * .text on a trap. We solve this by introducing a small Ibex-local
 * trampoline that IS 256-byte aligned, then jumping unconditionally to
 * the common __trap_vec.
 *
 * up_irqinitialize() writes &ibex_trap_vec to mtvec instead of
 * &__trap_vec.
 ****************************************************************************/

  .section .text
  .balign  256
  .global  ibex_trap_vec
  .type    ibex_trap_vec, @function

ibex_trap_vec:
  j    __trap_vec
  .size ibex_trap_vec, . - ibex_trap_vec
