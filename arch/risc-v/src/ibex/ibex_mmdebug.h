/****************************************************************************
 * arch/risc-v/src/ibex/ibex_mmdebug.h
 *
 * Gated low-level debug prints for the SuperSV32 MMU / addrenv / pgalloc
 * code.  Off by default (zero cost).  To debug, set IBEX_MM_DEBUG to 1 here
 * (or define it before including this header) and rebuild the affected file.
 ****************************************************************************/

#ifndef __ARCH_RISC_V_SRC_IBEX_IBEX_MMDEBUG_H
#define __ARCH_RISC_V_SRC_IBEX_IBEX_MMDEBUG_H

#include <stdint.h>

/* Master switch: 0 = silent, 1 = emit prints. */

#ifndef IBEX_MM_DEBUG
#  define IBEX_MM_DEBUG 0
#endif

extern void riscv_lowputs(const char *str);
extern void riscv_lowputhex(uintptr_t val);
void super_mm_pgstat_print(void);

#if IBEX_MM_DEBUG
/* mmdbg("text")          -> prints "text"
 * mmdbgx("pa=", paddr)   -> prints "pa=001F0000\n"
 */

#  define mmdbg(s)       riscv_lowputs(s)
#  define mmdbgx(s, v)   do { riscv_lowputs(s);                \
                              riscv_lowputhex((uintptr_t)(v)); \
                              riscv_lowputs("\n"); } while (0)
#else
#  define mmdbg(s)       do { } while (0)
#  define mmdbgx(s, v)   do { } while (0)
#endif

#endif /* __ARCH_RISC_V_SRC_IBEX_IBEX_MMDEBUG_H */
