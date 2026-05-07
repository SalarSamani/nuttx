#include <nuttx/config.h>
#include <nuttx/arch.h>

#include "riscv_internal.h"

void up_timer_initialize(void)
{
  /* Part 2 will wire the Ibex mtime here. For Part 1 NSH does not need
   * a real tick — we only block on stdin, and stdin.txt is finite. */
}
