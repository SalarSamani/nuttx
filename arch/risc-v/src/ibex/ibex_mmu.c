/****************************************************************************
 * arch/risc-v/src/ibex/ibex_mmu.c
 *
 * mmu_ln_setentry / mmu_ln_getentry for the SuperSV32 MMU.
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/arch.h>
#include <nuttx/pgalloc.h>

#include <stdint.h>
#include <string.h>

#include "chip.h"
#include "pgalloc.h"
#include "riscv_mmu.h"
#include "ibex_mmdebug.h"

#ifdef CONFIG_IBEX_MMU_SUPERSV32

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/* Install a leaf mapping vaddr -> paddr in addrenv. Allocates the L2 (256B,
 * fully populated across all 4 sub-tables) and L3 (64B) tables on demand.
 */

void mmu_ln_setentry(arch_addrenv_t *addrenv, uintptr_t paddr,
                     uintptr_t vaddr, uint64_t mmuflags)
{
  const unsigned int l1vpn   = L1VPN(vaddr);
  const unsigned int l0vpn   = L0VPN(vaddr);
  const unsigned int exp_sel = exp_selector(vaddr);
  uintptr_t l1pte;
  uintptr_t *l0base;
  uintptr_t *exp_base;
  uintptr_t l0pte;
  size_t i;

  mmdbgx("setentry v=", vaddr);
  mmdbgx("  pa=", paddr);

  l1pte = addrenv->l1pte[l1vpn];
  if (!(l1pte & PTE_VALID))
    {
      uintptr_t l0base_p   = super_mm_pgalloc(RV_MMU_256B_PAGE_SIZE, 1);
      uintptr_t exp_base_p = super_mm_pgalloc(RV_MMU_256B_PAGE_SIZE, 1);

      mmdbgx("  new L2=", l0base_p);
      mmdbgx("  new L3=", exp_base_p);

      memset((void *)riscv_pgvaddr(l0base_p),   0, RV_MMU_256B_PAGE_SIZE);
      memset((void *)riscv_pgvaddr(exp_base_p), 0, RV_MMU_256B_PAGE_SIZE);

      l0base = (uintptr_t *)riscv_pgvaddr(l0base_p);
      for (i = 0; i < RV_MMU_EXP_COUNT; i++)
        {
          l0base[l0vpn + i * RV_MMU_PTE_COUNT_PER_TABLE] =
            (exp_base_p + i * RV_MMU_PAGE_TABLE_SIZE) | PTE_VALID;
        }

      addrenv->l1pte[l1vpn] = l0base_p | PTE_VALID;
      addrenv->ptl2_count++;
      addrenv->ptl3_count++;
    }
  else
    {
      l0base = (uintptr_t *)riscv_pgvaddr(l1pte & TABLE_BASE_MASK);

      if (!(l0base[l0vpn] & PTE_VALID))
        {
          uintptr_t exp_base_p = super_mm_pgalloc(RV_MMU_256B_PAGE_SIZE, 1);

          mmdbgx("  add L3=", exp_base_p);

          memset((void *)riscv_pgvaddr(exp_base_p), 0,
                 RV_MMU_256B_PAGE_SIZE);

          for (i = 0; i < RV_MMU_EXP_COUNT; i++)
            {
              l0base[l0vpn + i * RV_MMU_PTE_COUNT_PER_TABLE] =
                (exp_base_p + i * RV_MMU_PAGE_TABLE_SIZE) | PTE_VALID;
            }

          addrenv->ptl3_count++;
        }
    }

  l0pte    = l0base[l0vpn + exp_sel * RV_MMU_PTE_COUNT_PER_TABLE];
  exp_base = (uintptr_t *)riscv_pgvaddr(l0pte & L3_BASE_MASK);
  exp_base[exp_vpn_part(vaddr)] =
    paddr | mmuflags | PTE_VALID | PTE_A | PTE_D;
}

/* Walk addrenv->l1pte -> L2 -> L3 and return the raw leaf PTE for vaddr,
 * or 0 if any step is invalid.
 */

uintptr_t mmu_ln_getentry(arch_addrenv_t *addrenv, uintptr_t vaddr)
{
  const unsigned int l1vpn   = L1VPN(vaddr);
  const unsigned int l0vpn   = L0VPN(vaddr);
  const unsigned int exp_sel = exp_selector(vaddr);
  uintptr_t l1pte;
  uintptr_t l0pte;
  uintptr_t *l0base;
  uintptr_t *exp_base;

  l1pte = addrenv->l1pte[l1vpn];
  if (!(l1pte & PTE_VALID))
    {
      return 0;
    }

  /* The L2/L3 tables live in the page pool (physical 0x00160000+). They must
   * be accessed through riscv_pgvaddr(), exactly like mmu_ln_setentry does --
   * NOT by dereferencing the raw physical address. (The raw PA only happens to
   * work while the identity low-RAM map is reachable; it is wrong in general
   * and made mmu_ln_getentry disagree with mmu_ln_setentry, corrupting the
   * mappings up_addrenv_mprot rebuilds.)
   */

  l0base = (uintptr_t *)riscv_pgvaddr(l1pte & TABLE_BASE_MASK);
  l0pte  = l0base[l0vpn + exp_sel * RV_MMU_PTE_COUNT_PER_TABLE];
  if (!(l0pte & PTE_VALID))
    {
      return 0;
    }

  exp_base = (uintptr_t *)riscv_pgvaddr(l0pte & L3_BASE_MASK);
  return exp_base[exp_vpn_part(vaddr)];
}

#endif /* CONFIG_IBEX_MMU_SUPERSV32 */
