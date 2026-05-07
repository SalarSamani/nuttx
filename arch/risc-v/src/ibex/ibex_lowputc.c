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
