/****************************************************************************
 * arch/risc-v/src/ibex/ibex_timerisr.c
 *
 * Periodic system tick from the Ibex simple_system timer block at 0x30000.
 ****************************************************************************/

#include <nuttx/config.h>

#include <stdint.h>
#include <time.h>
#include <debug.h>

#include <nuttx/arch.h>
#include <nuttx/irq.h>
#include <arch/irq.h>

#include "riscv_internal.h"
#include "chip.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

#ifndef CONFIG_IBEX_TIMER_FREQ
#  define CONFIG_IBEX_TIMER_FREQ 50000000
#endif

#define IBEX_MTIME_LO     (IBEX_TIMER_BASE + 0x0)
#define IBEX_MTIME_HI     (IBEX_TIMER_BASE + 0x4)
#define IBEX_MTIMECMP_LO  (IBEX_TIMER_BASE + 0x8)
#define IBEX_MTIMECMP_HI  (IBEX_TIMER_BASE + 0xC)

#define MTIME_PER_SYSTICK \
  (((uint64_t)CONFIG_IBEX_TIMER_FREQ * CONFIG_USEC_PER_TICK) / 1000000ull)

/****************************************************************************
 * Private Data
 ****************************************************************************/

static uint64_t g_next_deadline;

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static inline uint64_t ibex_read_mtime(void)
{
  uint32_t hi1;
  uint32_t lo;
  uint32_t hi2;

  do
    {
      hi1 = getreg32(IBEX_MTIME_HI);
      lo  = getreg32(IBEX_MTIME_LO);
      hi2 = getreg32(IBEX_MTIME_HI);
    }
  while (hi1 != hi2);

  return ((uint64_t)hi2 << 32) | (uint64_t)lo;
}

static inline void ibex_write_mtimecmp(uint64_t value)
{
  /* Step 1: park the high half at 0xFFFFFFFF so no transient match
   * can fire while we update the low half.
   */

  putreg32(UINT32_MAX, IBEX_MTIMECMP_HI);

  /* Step 2: write the new low half. */

  putreg32((uint32_t)(value & 0xFFFFFFFFu), IBEX_MTIMECMP_LO);

  /* Step 3: write the real new high half. */

  putreg32((uint32_t)(value >> 32), IBEX_MTIMECMP_HI);
}

/****************************************************************************
 * Name: ibex_timerisr
 *
 * Description:
 *   Called from riscv_doirq for IRQ 23 (RISCV_IRQ_MTIMER). One call equals
 *   one system tick. Re-arm mtimecmp before returning so mip.MTIP clears.
 ****************************************************************************/

static int ibex_timerisr(int irq, void *context, void *arg)
{
  uint64_t now;

  /* Move the deadline forward one system tick. */

  g_next_deadline += MTIME_PER_SYSTICK;

  /* Guard against lost ticks. If we are far behind, snap forward
   * so we do not interrupt-storm the CPU.
   */

  now = ibex_read_mtime();
  if (g_next_deadline <= now)
    {
      g_next_deadline = now + MTIME_PER_SYSTICK;
    }

  /* Re-arm. This clears mip.MTIP because mtime < mtimecmp again. */

  ibex_write_mtimecmp(g_next_deadline);

  /* Tell NuttX a tick happened. */

  nxsched_process_timer();
  return 0;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

void up_timer_initialize(void)
{
  uint64_t now;

  /* Pick the first deadline one tick in the future. */

  now             = ibex_read_mtime();
  g_next_deadline = now + MTIME_PER_SYSTICK;

  ibex_write_mtimecmp(g_next_deadline);

  /* Hook the ISR. */

  irq_attach(RISCV_IRQ_MTIMER, ibex_timerisr, NULL);

  /* Open the per-source mask. The global mask was opened by
   * up_irqinitialize at the end of Part 1.
   */

  up_enable_irq(RISCV_IRQ_MTIMER);
}

