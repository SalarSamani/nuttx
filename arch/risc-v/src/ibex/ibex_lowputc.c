/****************************************************************************
 * arch/risc-v/src/ibex/ibex_lowputc.c
 ****************************************************************************/

#include <nuttx/config.h>
#include <stdint.h>

#include "chip.h"
#include "riscv_internal.h"

void riscv_lowputc(char ch)
{
  *(volatile uint32_t *)(IBEX_SIM_CTRL_BASE + IBEX_SIM_CTRL_OUT) =
    (uint32_t)(uint8_t)ch;
}

int riscv_lowgetc(void)
{
  uint32_t val =
    *(volatile uint32_t *)(IBEX_SIM_CTRL_BASE + IBEX_SIM_CTRL_IN);
  return (val == 0xFF) ? -1 : (int)(val & 0xFF);
}

void riscv_lowputs(const char *str)
{
  while (*str)
    {
      riscv_lowputc(*str++);
    }
}

void up_lowputs(const char *str) __attribute__((alias("riscv_lowputs")));

void riscv_lowputhex(uintptr_t val)
{
  for (int i = (sizeof(uintptr_t) * 2) - 1; i >= 0; i--)
    {
      uint8_t nibble = (val >> (i * 4)) & 0xF;
      char hex_char = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
      riscv_lowputc(hex_char);
    }
}

/* Halt the Ibex simulator. Naked: no prologue/epilogue, no stack frame.
 * Writes 1 to the *physical* IBEX_SIM_CTRL_CTRL so it works regardless of
 * MMU state, then spins. Never returns.
 */

__attribute__((naked, noreturn))
void ibex_sim_halt(void)
{
  __asm__ volatile
  (
    "li   t0, %0\n"
    "li   t1, 1\n"
    "sw   t1, 0(t0)\n"
    "1: j 1b\n"
    :: "i" (UART_PHYSICAL_BASE + IBEX_SIM_CTRL_CTRL)
  );
}
