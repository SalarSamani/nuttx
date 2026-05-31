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

  /* Debug stub: print scause/sepc/stval/sstatus/ra/satp then fall through
   * to __trap_vec for normal NuttX trap dispatch. Placed before the vector
   * table so its address is stable and all table entries can j here. */

  .section .text
  .global  __ibex_trap_debug
  .type    __ibex_trap_debug, @function
__ibex_trap_debug:
  mv      t5, ra

  li      t0, 0x02000000      /* UART VA (256B page) */

  li      t1, 'T'; sb t1, 0(t0)
  li      t1, 'R'; sb t1, 0(t0)
  li      t1, 'A'; sb t1, 0(t0)
  li      t1, 'P'; sb t1, 0(t0)
  li      t1, '\n'; sb t1, 0(t0)

  li      t1, 's'; sb t1, 0(t0)
  li      t1, 'c'; sb t1, 0(t0)
  li      t1, '='; sb t1, 0(t0)
  csrr    t2, scause
  jal     ra, __ibex_print_hex32
  li      t1, '\n'; sb t1, 0(t0)

  li      t1, 's'; sb t1, 0(t0)
  li      t1, 'p'; sb t1, 0(t0)
  li      t1, '='; sb t1, 0(t0)
  csrr    t2, sepc
  jal     ra, __ibex_print_hex32
  li      t1, '\n'; sb t1, 0(t0)

  li      t1, 's'; sb t1, 0(t0)
  li      t1, 'v'; sb t1, 0(t0)
  li      t1, '='; sb t1, 0(t0)
  csrr    t2, stval
  jal     ra, __ibex_print_hex32
  li      t1, '\n'; sb t1, 0(t0)

  li      t1, 's'; sb t1, 0(t0)
  li      t1, 's'; sb t1, 0(t0)
  li      t1, '='; sb t1, 0(t0)
  csrr    t2, sstatus
  jal     ra, __ibex_print_hex32
  li      t1, '\n'; sb t1, 0(t0)

  li      t1, 'r'; sb t1, 0(t0)
  li      t1, 'a'; sb t1, 0(t0)
  li      t1, '='; sb t1, 0(t0)
  mv      t2, t5
  jal     ra, __ibex_print_hex32
  li      t1, '\n'; sb t1, 0(t0)

  li      t1, 'S'; sb t1, 0(t0)
  li      t1, 'P'; sb t1, 0(t0)
  li      t1, '='; sb t1, 0(t0)
  csrr    t2, satp
  jal     ra, __ibex_print_hex32
  li      t1, '\n'; sb t1, 0(t0)

  j       __trap_vec

  .type   __ibex_print_hex32, @function
__ibex_print_hex32:
  li      t3, 8
1:
  addi    t3, t3, -1
  slli    t4, t3, 2
  srl     t1, t2, t4
  andi    t1, t1, 0xF
  li      t4, 10
  blt     t1, t4, 2f
  addi    t1, t1, 'a' - 10
  j       3f
2:
  addi    t1, t1, '0'
3:
  sb      t1, 0(t0)
  bnez    t3, 1b
  ret
  .size __ibex_print_hex32, . - __ibex_print_hex32
  .size __ibex_trap_debug,  . - __ibex_trap_debug

  .balign  256
  .global  ibex_trap_vec
  .type    ibex_trap_vec, @function

ibex_trap_vec:
  .org ibex_trap_vec + 0x00     /* synchronous exception           */
  j    __ibex_trap_debug
  .org ibex_trap_vec + 0x0c     /* cause  3: M software interrupt  */
  j    __ibex_trap_debug
  .org ibex_trap_vec + 0x1c     /* cause  7: M timer interrupt     */
  j    __ibex_trap_debug
  .org ibex_trap_vec + 0x2c     /* cause 11: M external interrupt  */
  j    __ibex_trap_debug

  /* Ibex fast/NM interrupts (cause 16..31) */
  .org ibex_trap_vec + 0x40
  j    __ibex_trap_debug        /* 16 */
  j    __ibex_trap_debug        /* 17 */
  j    __ibex_trap_debug        /* 18 */
  j    __ibex_trap_debug        /* 19 */
  j    __ibex_trap_debug        /* 20 */
  j    __ibex_trap_debug        /* 21 */
  j    __ibex_trap_debug        /* 22 */
  j    __ibex_trap_debug        /* 23 */
  j    __ibex_trap_debug        /* 24 */
  j    __ibex_trap_debug        /* 25 */
  j    __ibex_trap_debug        /* 26 */
  j    __ibex_trap_debug        /* 27 */
  j    __ibex_trap_debug        /* 28 */
  j    __ibex_trap_debug        /* 29 */
  j    __ibex_trap_debug        /* 30 */
  j    __ibex_trap_debug        /* 31 (NMI) */

  .org ibex_trap_vec + 0x80
  .size ibex_trap_vec, . - ibex_trap_vec
