/****************************************************************************
 * arch/risc-v/src/ibex/ibex_addrenv.c
 *
 * up_addrenv_* implementation for the SuperSV32 MMU.
 *
 * NOTE: the bodies below are link-time stubs so the kernel can be built
 * while the SuperSV32 MMU support is still in progress.  They MUST be
 * replaced with real implementations before any user task can be loaded.
 ****************************************************************************/

#include <nuttx/config.h>

#include <sys/types.h>
#include <errno.h>
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>

#include <string.h>

#include <nuttx/arch.h>
#include <nuttx/sched.h>
#include <nuttx/pgalloc.h>
#include <nuttx/addrenv.h>

#include "pgalloc.h"
#include "riscv_mmu.h"
#include "ibex_mmdebug.h"

#ifdef CONFIG_IBEX_MMU_SUPERSV32

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* Number of L1 PTE CSRs (0x5C0..0x5CF) = root table size. */

#define SUPERSV32_L1_ENTRIES  16

/* Align up to the smallest Super-Sv32 page (256B). Used to place the .data
 * region right after the reserve without rounding to MM_PGSIZE (4KB), so the
 * data start stays in the 256B-page region of the VA (least memory).
 */

#define SUPERSV32_MIN_PAGE    RV_MMU_256B_PAGE_SIZE
#define SV32_ALIGNUP(a)       (((uintptr_t)(a) + (SUPERSV32_MIN_PAGE - 1)) & \
                               ~(uintptr_t)(SUPERSV32_MIN_PAGE - 1))

/****************************************************************************
 * Private Functions
 ****************************************************************************/

/* L1 slots that belong to the kernel (must be inherited by every addrenv so
 * the kernel stays mapped after a switch). The kernel only uses lin1=0:
 * head.S maps identity 0..2MB, the IO window (0x02..), and the kernel VMA
 * window (0x08..) all under L1 PTE[0] (csrw 0x5C0). Everything else is
 * user space (e.g. lin1=8 for 0x80/0x81/0x82) and MUST start empty in a new
 * addrenv — otherwise a new addrenv inherits the *previous* task's user L2
 * base from the live CSRs and the two address environments alias (the new
 * task's pages get written into the old task's L2/L3 tables).
 */

#define KERNEL_L1_SLOT  0

/* Snapshot of the kernel L1 CSRs, captured the first time copy_kernel_l1
 * runs. Used to restore the CSRs when switching to a task with no addrenv.
 */

static uintptr_t g_kernel_l1[SUPERSV32_L1_ENTRIES];
static bool      g_kernel_l1_valid;

static void copy_kernel_l1(arch_addrenv_t *addrenv)
{
  if (!g_kernel_l1_valid)
    {
      for (int i = 0; i < SUPERSV32_L1_ENTRIES; i++)
        {
          g_kernel_l1[i] = read_l1pte(i);
        }

      g_kernel_l1_valid = true;
    }

  addrenv->l1pte[KERNEL_L1_SLOT] = g_kernel_l1[KERNEL_L1_SLOT];
}


/* Map [vaddr, vaddr+size) into addrenv. Like ibex_head.S map_region, the
 * page size is dictated by vaddr (highest non-zero exp nibble), so a request
 * may map beyond size when the final leaf is larger than the remaining byte
 * count. mapped_size returns that real leaf coverage.
 */

struct region_stat
{
  size_t mapped;
  unsigned int c256;
  unsigned int c4k;
  unsigned int c64k;
  unsigned int c1m;
};

static int create_region(arch_addrenv_t *addrenv, uintptr_t vaddr,
                         size_t size, uint64_t mmuflags,
                         struct region_stat *stat)
{
  size_t remaining = size;

  memset(stat, 0, sizeof(*stat));

  while (remaining > 0)
    {
      size_t    pgsize = page_size_for_vaddr(vaddr);
      uintptr_t paddr  = super_mm_pgalloc(pgsize, 1);

      mmdbgx("  leaf v=", vaddr);
      mmdbgx("    sz=", pgsize);
      mmdbgx("    pa=", paddr);

      if (paddr == 0)
        {
          mmdbg("  create_region OOM\n");
          return -ENOMEM;
        }

      memset((void *)riscv_pgvaddr(paddr), 0, pgsize);
      mmu_ln_setentry(addrenv, paddr, vaddr, mmuflags);

      stat->mapped += pgsize;
      switch (pgsize)
        {
          case RV_MMU_256B_PAGE_SIZE: stat->c256++;  break;
          case RV_MMU_4K_PAGE_SIZE:   stat->c4k++;   break;
          case RV_MMU_64K_PAGE_SIZE:  stat->c64k++;  break;
          case RV_MMU_1M_PAGE_SIZE:   stat->c1m++;   break;
          default: break;
        }

      vaddr     += pgsize;
      remaining  = (remaining > pgsize) ? remaining - pgsize : 0;
    }

  return OK;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/* Build a new address environment: wipe it, inherit the kernel L1 entries so
 * the kernel stays reachable, then map the reserved/text/data/heap regions.
 * L1 lives in addrenv->l1pte[]; L2/L3 tables are allocated on demand by
 * mmu_ln_setentry. satp is left 0 (it only enables the MMU at boot).
 */

static void print_region_row(const char *name, uintptr_t vbase,
                             size_t filesz, const struct region_stat *s)
{
  riscv_lowputs(name);
  riscv_lowputs("  va=");   riscv_lowputhex(vbase);
  riscv_lowputs(" sz=");    riscv_lowputhex(filesz);
  riscv_lowputs(" c256=");  riscv_lowputhex(s->c256);
  riscv_lowputs(" c4k=");   riscv_lowputhex(s->c4k);
  riscv_lowputs(" c64k=");  riscv_lowputhex(s->c64k);
  riscv_lowputs(" c1m=");   riscv_lowputhex(s->c1m);
  riscv_lowputs(" total="); riscv_lowputhex(s->mapped);
  riscv_lowputs("\n");
}

int up_addrenv_create(size_t textsize, size_t datasize, size_t heapsize,
                      arch_addrenv_t *addrenv)
{
  int       ret;
  uintptr_t resvbase;
  uintptr_t resvsize;
  uintptr_t textbase;
  uintptr_t database;
  uintptr_t heapbase;
  struct region_stat rs;
  struct region_stat rt;
  struct region_stat rd;
  struct region_stat rh;

  DEBUGASSERT(addrenv);

  mmdbgx("addrenv_create text=", textsize);
  mmdbgx("  data=", datasize);
  mmdbgx("  heap=", heapsize);

  memset(addrenv, 0, sizeof(arch_addrenv_t));
  copy_kernel_l1(addrenv);

  resvbase = CONFIG_ARCH_DATA_VBASE;
  resvsize = ARCH_DATA_RESERVE_SIZE;
  textbase = CONFIG_ARCH_TEXT_VBASE;
  database = resvbase + SV32_ALIGNUP(resvsize);
  heapbase = CONFIG_ARCH_HEAP_VBASE;

  heapsize = heapsize + MM_PGALIGNUP(CONFIG_DEFAULT_TASK_STACKSIZE);

  mmdbg(" region resv\n");
  ret = create_region(addrenv, resvbase, resvsize, MMU_UDATA_FLAGS, &rs);
  if (ret < 0)
    {
      goto errout;
    }

  mmdbg(" region text\n");
  ret = create_region(addrenv, textbase, textsize, MMU_UTEXT_FLAGS, &rt);
  if (ret < 0)
    {
      goto errout;
    }

  mmdbg(" region data\n");
  ret = create_region(addrenv, database, datasize, MMU_UDATA_FLAGS, &rd);
  if (ret < 0)
    {
      goto errout;
    }

  mmdbg(" region heap\n");
  ret = create_region(addrenv, heapbase, heapsize, MMU_UDATA_FLAGS, &rh);
  if (ret < 0)
    {
      goto errout;
    }

  addrenv->textvbase = textbase;
  addrenv->datavbase = database;
  addrenv->heapvbase = heapbase;
  addrenv->heapsize  = rh.mapped;

  /* Per-section table: va, file size, pages per class, total mapped. */

  riscv_lowputs("section  va         filesz     c256 c4k  c64k c1m  total\n");
  print_region_row("resv ", resvbase, resvsize,  &rs);
  print_region_row("text ", textbase, textsize,  &rt);
  print_region_row("data ", database, datasize,  &rd);
  print_region_row("heap ", heapbase, heapsize,  &rh);

  riscv_lowputs("ptabs");
  riscv_lowputs("  l2_pages="); riscv_lowputhex(addrenv->ptl2_count);
  riscv_lowputs(" l3_pages=");  riscv_lowputhex(addrenv->ptl3_count);
  riscv_lowputs(" each=256B total=");
  riscv_lowputhex((addrenv->ptl2_count + addrenv->ptl3_count) *
                  RV_MMU_256B_PAGE_SIZE);
  riscv_lowputs("\n");

  riscv_lowputs("pool ");
  super_mm_pgstat_print();

  return OK;

errout:
  mmdbgx("addrenv_create FAIL ret=", (uintptr_t)ret);
  up_addrenv_destroy(addrenv);
  return ret;
}

/* Page size for each L2 sub-table / L3 class index (0=256B..3=1M). */

static size_t class_page_size(int pc)
{
  switch (pc)
    {
      case 3:  return RV_MMU_1M_PAGE_SIZE;
      case 2:  return RV_MMU_64K_PAGE_SIZE;
      case 1:  return RV_MMU_4K_PAGE_SIZE;
      default: return RV_MMU_256B_PAGE_SIZE;
    }
}

/* Free everything this addrenv allocated: walk l1pte[] -> L2 -> L3, free each
 * leaf page (sized by its class), then the shared L3 page and the L2 page.
 * Kernel L1 slots (still equal to the live kernel CSR) are left untouched.
 */

int up_addrenv_destroy(arch_addrenv_t *addrenv)
{
  DEBUGASSERT(addrenv);

  mmdbg("addrenv_destroy\n");

  for (int l1 = 0; l1 < SUPERSV32_L1_ENTRIES; l1++)
    {
      uintptr_t l1pte = addrenv->l1pte[l1];

      if (!(l1pte & PTE_VALID) || l1 == KERNEL_L1_SLOT)
        {
          continue;
        }

      mmdbgx("  free L1 slot=", (uintptr_t)l1);

      uintptr_t *l0base = (uintptr_t *)riscv_pgvaddr(l1pte & TABLE_BASE_MASK);

      for (int l0 = 0; l0 < RV_MMU_PTE_COUNT_PER_TABLE; l0++)
        {
          uintptr_t l0pte = l0base[l0];

          if (!(l0pte & PTE_VALID))
            {
              continue;
            }

          /* All 4 sub-tables for this l0 share one L3 page; its base is the
           * 256B-aligned address held in the first (256B-class) sub-table.
           */

          uintptr_t l3page = l0base[l0] & TABLE_BASE_MASK;
          uintptr_t *l3v   = (uintptr_t *)riscv_pgvaddr(l3page);

          /* Free every valid leaf across the 4 classes. */

          for (int pc = 0; pc < RV_MMU_EXP_COUNT; pc++)
            {
              uintptr_t *sub = l3v + pc * RV_MMU_PTE_COUNT_PER_TABLE;

              for (int e = 0; e < RV_MMU_PTE_COUNT_PER_TABLE; e++)
                {
                  uintptr_t leaf = sub[e] & TABLE_BASE_MASK;

                  if (sub[e] & PTE_VALID)
                    {
                      super_mm_pgfree(leaf, class_page_size(pc), 1);
                    }
                }
            }

          /* Free the shared L3 page once, then clear all 4 sub-table slots. */

          super_mm_pgfree(l3page, RV_MMU_256B_PAGE_SIZE, 1);
          for (int pc = 0; pc < RV_MMU_EXP_COUNT; pc++)
            {
              l0base[l0 + pc * RV_MMU_PTE_COUNT_PER_TABLE] = 0;
            }
        }

      /* Free the L2 page. */

      super_mm_pgfree(l1pte & TABLE_BASE_MASK, RV_MMU_256B_PAGE_SIZE, 1);
    }

  memset(addrenv, 0, sizeof(arch_addrenv_t));
  return OK;
}

int up_addrenv_vtext(arch_addrenv_t *addrenv, void **vtext)
{
  DEBUGASSERT(addrenv && vtext);
  *vtext = (void *)addrenv->textvbase;
  return OK;
}

int up_addrenv_vdata(arch_addrenv_t *addrenv, uintptr_t textsize,
                     void **vdata)
{
  DEBUGASSERT(addrenv && vdata);
  *vdata = (void *)addrenv->datavbase;
  return OK;
}

int up_addrenv_vheap(const arch_addrenv_t *addrenv, void **vheap)
{
  DEBUGASSERT(addrenv && vheap);
  *vheap = (void *)addrenv->heapvbase;
  return OK;
}

ssize_t up_addrenv_heapsize(const arch_addrenv_t *addrenv)
{
  DEBUGASSERT(addrenv);
  return (ssize_t)addrenv->heapsize;
}

/* Make addrenv the active address environment. The SuperSV32 root is the
 * 16 L1 PTE CSRs (0x5C0..0x5CF), so "selecting" means writing the snapshot
 * in addrenv->l1pte[] into those CSRs, then flushing the TLB. There is no
 * satp page-table base to load (satp only turns the MMU on at boot).
 */

int up_addrenv_select(const arch_addrenv_t *addrenv)
{
  DEBUGASSERT(addrenv);

  mmdbg("addrenv_select\n");

  for (int i = 0; i < SUPERSV32_L1_ENTRIES; i++)
    {
      write_l1pte(i, addrenv->l1pte[i]);
    }

  __asm__ volatile ("sfence.vma x0, x0");
  return OK;
}

int up_addrenv_coherent(const arch_addrenv_t *addrenv)
{
  UNUSED(addrenv);
  return OK;
}

/* Copy the descriptor only (including the l1pte[] snapshot), not the pages. */

int up_addrenv_clone(const arch_addrenv_t *src, arch_addrenv_t *dest)
{
  DEBUGASSERT(src && dest);
  memcpy(dest, src, sizeof(arch_addrenv_t));
  return OK;
}

int up_addrenv_attach(struct tcb_s *ptcb, struct tcb_s *tcb)
{
  UNUSED(ptcb);
  UNUSED(tcb);
  return OK;
}

int up_addrenv_detach(struct tcb_s *tcb)
{
  UNUSED(tcb);
  return OK;
}

/* up_addrenv_mprot is implemented in ibex_addrenv_perms.c. */

#endif /* CONFIG_IBEX_MMU_SUPERSV32 */
