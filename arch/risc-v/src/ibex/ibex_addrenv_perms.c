/****************************************************************************
 * arch/risc-v/src/ibex/ibex_addrenv_perms.c
 *
 * up_addrenv_mprot for the SuperSV32 MMU.  The ELF loader uses this to make
 * user .text temporarily writable (PROT_READ|WRITE|EXEC) while it copies the
 * code in, then read/execute-only again.
 ****************************************************************************/

#include <nuttx/config.h>

#include <errno.h>
#include <assert.h>

#include <nuttx/addrenv.h>
#include <nuttx/arch.h>
#include <nuttx/pgalloc.h>
#include <nuttx/sched.h>

#include <sys/mman.h>

#include "pgalloc.h"
#include "riscv_mmu.h"
#include "ibex_mmdebug.h"

#ifdef CONFIG_IBEX_MMU_SUPERSV32

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* Bits cleared before applying the new R/W/X set. */

#define RWX_MASK (PTE_R | PTE_W | PTE_X)

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/* Change the R/W/X permission bits of every leaf in [addr, addr+len). Walks
 * with the MMU's variable page size (size dictated by vaddr) and rewrites the
 * leaf flags in place, keeping V|A|D and the physical base.
 */

int up_addrenv_mprot(arch_addrenv_t *addrenv, uintptr_t addr, size_t len,
                     int prot)
{
  uintptr_t setmask = 0;
  uintptr_t vaddr   = addr;
  uintptr_t vend    = addr + len;

  DEBUGASSERT(addrenv);

  if (prot & PROT_READ)
    {
      setmask |= PTE_R;
    }

  if (prot & PROT_WRITE)
    {
      setmask |= PTE_W;
    }

  if (prot & PROT_EXEC)
    {
      setmask |= PTE_X;
    }

  mmdbgx("mprot addr=", addr);
  mmdbgx("  set=", setmask);

  while (vaddr < vend)
    {
      size_t    pgsize = page_size_for_vaddr(vaddr);
      uintptr_t entry  = mmu_ln_getentry(addrenv, vaddr);

      if (entry & PTE_VALID)
        {
          uintptr_t paddr = entry & TABLE_BASE_MASK;
          uintptr_t flags = (entry & ~TABLE_BASE_MASK & ~RWX_MASK & ~PTE_VALID)
                            | setmask;

          /* Re-install the leaf: same phys base, R/W/X replaced. setentry
           * re-adds V|A|D itself.
           */

          mmu_ln_setentry(addrenv, paddr, vaddr, flags);
        }
      else
        {
          /* A hole here means .text wasn't fully mapped — the ELF copy will
           * fault. Loud, because it is almost always a bug.
           */

          mmdbgx("  mprot HOLE v=", vaddr);
        }

      vaddr += pgsize;
    }

  __asm__ volatile ("sfence.vma x0, x0");
  mmdbg("mprot done\n");
  return OK;
}

#endif /* CONFIG_IBEX_MMU_SUPERSV32 */
