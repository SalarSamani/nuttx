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

void riscv_lowputs(const char *str)
{
  while (*str)
    {
      riscv_lowputc(*str++);
    }
}

void riscv_lowputhex(uintptr_t val)
{
  int i;

  for (i = (sizeof(uintptr_t) * 2) - 1; i >= 0; i--)
    {
      uint8_t nibble = (val >> (i * 4)) & 0xf;
      char hex_char = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
      riscv_lowputc(hex_char);
    }
}

int riscv_lowgetc(void)
{
  uint32_t val =
    *(volatile uint32_t *)(IBEX_SIM_CTRL_BASE + IBEX_SIM_CTRL_IN);
  return (val == 0xFF) ? -1 : (int)(val & 0xFF);
}
