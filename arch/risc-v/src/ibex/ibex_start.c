/****************************************************************************
 * arch/risc-v/src/ibex/ibex_start.c
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/init.h>
#include <nuttx/arch.h>

#include "chip.h"
#include "riscv_internal.h"

// void ibex_start(void)
// {
//   const char *msg = "NuttX/Ibex booting...\n";
//   const char *p;

//   for (p = msg; *p; p++)
//     {
//       riscv_lowputc(*p);
//     }

//   /* Bring up CPU exceptions. We do not yet enable any external interrupt
//    * source — the trap vector in Step 7 handles them. */

//   up_irqinitialize();

//   /* Hand control to the kernel. nx_start() never returns. */

//   nx_start();

//   /* Defensive halt if it ever does. */

//   *(volatile uint32_t *)(IBEX_SIM_CTRL_BASE + IBEX_SIM_CTRL_CTRL) = 1;
//   for (;;);
// }

void ibex_start(void)
{
  const char *msg = "NuttX/Ibex booting...\n";
  const char *p;

  for (p = msg; *p; p++)
    {
      riscv_lowputc(*p);
    }

  /* Do NOT call up_irqinitialize() here. nx_start() calls it via
   * up_initialize() at the right point. Calling it early enables MIE
   * before kernel handlers exist and can crash on a pending IRQ.
   * Matches qemu-rv/fe310 pattern.
   */

  up_irqinitialize();

  nx_start();

  *(volatile uint32_t *)(IBEX_SIM_CTRL_BASE + IBEX_SIM_CTRL_CTRL) = 1;
  for (;;);
}