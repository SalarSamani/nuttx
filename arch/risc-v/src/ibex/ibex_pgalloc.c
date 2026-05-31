/****************************************************************************
 * arch/risc-v/src/ibex/ibex_pgalloc.c
 *
 * SuperSV32 variable-page-size buddy allocator.
 * Page classes: 256 B, 4 KiB, 64 KiB, 1 MiB.  Every allocation is returned
 * naturally aligned to its page size (required by the concatenation walker).
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/arch.h>
#include <nuttx/addrenv.h>
#include <nuttx/pgalloc.h>
#include <nuttx/sched.h>

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>

#include "pgalloc.h"
#include "riscv_mmu.h"
#include "ibex_mmdebug.h"

#ifdef CONFIG_IBEX_MMU_SUPERSV32

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

#define CLASS_COUNT  4   /* 256B, 4K, 64K, 1M */

/****************************************************************************
 * Private Types
 ****************************************************************************/

struct block_s
{
  struct block_s *next;
};

/****************************************************************************
 * Private Data
 ****************************************************************************/

/* g_free[i] = list of free blocks for class i.
 * class 0 = 256 B, 1 = 4 KiB, 2 = 64 KiB, 3 = 1 MiB.
 */

static struct block_s *g_free[CLASS_COUNT];

static const size_t g_class_size[CLASS_COUNT] =
{
  RV_MMU_256B_PAGE_SIZE,
  RV_MMU_4K_PAGE_SIZE,
  RV_MMU_64K_PAGE_SIZE,
  RV_MMU_1M_PAGE_SIZE,
};

static size_t g_alloc_bytes;
static size_t g_peak_bytes;
static unsigned int g_alloc_count[CLASS_COUNT];


/****************************************************************************
 * Private Functions
 ****************************************************************************/

/* Map a pgsize to a class index, or -1 if pgsize is not a supported size. */

static int class_of(size_t pgsize)
{
  for (int i = 0; i < CLASS_COUNT; i++)
    {
      if (g_class_size[i] == pgsize)
        {
          return i;
        }
    }

  return -1;
}

static void put_hex(uintptr_t v)
{
  static const char hex[] = "0123456789abcdef";
  char buf[11];

  buf[0] = '0';
  buf[1] = 'x';

  for (int i = 0; i < 8; i++)
    {
      buf[2 + i] = hex[(v >> (28 - i * 4)) & 0xf];
    }

  buf[10] = '\0';
  up_lowputs(buf);
}


/* Push one block onto the class i free list.
 *
 * paddr is a physical address inside the page pool.  The linked-list node
 * must be written through the kernel virtual mapping (riscv_pgvaddr) because
 * PA != VA once the kernel page tables are active.  Writing via the raw PA
 * would go through the identity map and alias the disk DMA region, corrupting
 * DMA buffers that happen to share the same physical page.
 */

static void push(int i, uintptr_t paddr)
{
  struct block_s *b = (struct block_s *)riscv_pgvaddr(paddr);
  b->next   = g_free[i];
  g_free[i] = (struct block_s *)paddr;
}

/* Pop one block from the class i free list, or 0 if empty. */

static uintptr_t pop(int i)
{
  uintptr_t paddr = (uintptr_t)g_free[i];
  if (paddr == 0)
    {
      return 0;
    }

  struct block_s *b = (struct block_s *)riscv_pgvaddr(paddr);
  g_free[i] = b->next;
  return paddr;
}

/* Remove a specific block address from the class i free list.
 * Returns true if it was present (and removed).
 */

static bool remove_block(int i, uintptr_t paddr)
{
  struct block_s **pp = &g_free[i];

  while ((uintptr_t)*pp != 0)
    {
      if ((uintptr_t)(*pp) == paddr)
        {
          struct block_s *b = (struct block_s *)riscv_pgvaddr(paddr);
          *pp = b->next;
          return true;
        }

      uintptr_t cur_paddr = (uintptr_t)*pp;
      struct block_s *cur = (struct block_s *)riscv_pgvaddr(cur_paddr);
      pp = &cur->next;
    }

  return false;
}

/* Get one free block of class i, splitting a larger block if needed.
 * Returns 0 if no block can be produced.
 */

static uintptr_t take(int i)
{
  uintptr_t b;

  if (i >= CLASS_COUNT)
    {
      return 0;
    }

  b = pop(i);
  if (b != 0)
    {
      return b;
    }

  /* Need to split one larger block into 16 children of class i. */

  b = take(i + 1);
  if (b == 0)
    {
      return 0;
    }

  /* Push children 15..1 onto free list, return child 0. */

  for (int k = 15; k >= 1; k--)
    {
      push(i, b + k * g_class_size[i]);
    }

  return b;
}

/* Free a block of class i and coalesce upward: if all 16 siblings that make
 * up the parent (class i+1) block are free, pull them out and free the parent
 * recursively. Top class never coalesces.
 */

static void give(int i, uintptr_t paddr)
{

  if (i + 1 < CLASS_COUNT)
    {
      size_t    psize  = g_class_size[i + 1];
      uintptr_t parent = paddr & ~(psize - 1);
      bool      all    = true;

      /* Are the other 15 siblings all free? (paddr itself is not yet on the
       * list, so check the 15 that are not == paddr.)
       */

      for (int k = 0; k < 16; k++)
        {
          uintptr_t sib = parent + k * g_class_size[i];
          if (sib != paddr && !remove_block(i, sib))
            {
              /* Not all free: put back the ones we removed and bail to a
               * plain push below.
               */

              for (int j = 0; j < k; j++)
                {
                  uintptr_t s = parent + j * g_class_size[i];
                  if (s != paddr)
                    {
                      push(i, s);
                    }
                }

              all = false;
              break;
            }
        }

      if (all)
        {
          /* All 16 merged into the parent; free the parent one level up. */

          mmdbgx("  coalesce -> parent=", parent);
          give(i + 1, parent);
          return;
        }
    }

  push(i, paddr);
}

/* Seed the free list by carving [base, base+size) into the largest naturally
 * aligned blocks that fit.  No 1 MiB block is created unless both alignment
 * and size permit.
 */

static void seed(uintptr_t base, size_t size)
{
  uintptr_t end = base + size;

  while (base < end)
    {
      size_t remain = end - base;
      int    i      = CLASS_COUNT - 1;

      /* Pick the largest class whose size fits and whose alignment matches. */

      while (i >= 0)
        {
          size_t sz = g_class_size[i];
          if (sz <= remain && (base & (sz - 1)) == 0)
            {
              break;
            }

          i--;
        }

      if (i < 0)
        {
          break;
        }

      push(i, base);
      base += g_class_size[i];
    }
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

#if defined(CONFIG_ARCH_ADDRENV) && defined(CONFIG_MM_PGALLOC) && \
    defined(CONFIG_ARCH_USE_MMU)

/* Grow the current task's user heap by npages (MM_PGSIZE units). The page
 * size actually mapped is dictated by vaddr (exp nibbles). If the requested
 * break is already inside a larger mapped SuperSV32 leaf, do not allocate a
 * replacement page: just advance through the existing coverage.
 */

uintptr_t pgalloc(uintptr_t brkaddr, unsigned int npages)
{
  struct tcb_s          *tcb = nxsched_self();
  struct addrenv_s      *aenv;
  struct arch_addrenv_s *addrenv;
  uintptr_t              vaddr;
  size_t                 remaining;

  /* During exec() the new task's address environment is only *selected*
   * (addrenv_curr) for stack/heap setup; ownership (addrenv_own) is not
   * attached until later. Use the active environment: prefer addrenv_own,
   * fall back to addrenv_curr so allocations during exec hit the live, just
   * selected SuperSV32 L1 snapshot instead of dereferencing NULL.
   */

  DEBUGASSERT(tcb);
  aenv = tcb->addrenv_own ? tcb->addrenv_own : tcb->addrenv_curr;
  DEBUGASSERT(aenv);
  addrenv = &aenv->addrenv;

  if (!brkaddr)
    {
      brkaddr = addrenv->heapvbase;
    }

  mmdbgx("pgalloc brk=", brkaddr);
  mmdbgx("  npages=", npages);

  vaddr     = brkaddr;
  remaining = (size_t)npages << MM_PGSHIFT;

  while (remaining > 0)
    {
      size_t    pgsize = page_size_for_vaddr(vaddr);
      uintptr_t leafend = (vaddr + pgsize) & ~(uintptr_t)(pgsize - 1);
      size_t    cover;
      uintptr_t paddr;

      if (leafend <= vaddr)
        {
          leafend = vaddr + pgsize;
        }

      cover = leafend - vaddr;

      if (!(mmu_ln_getentry(addrenv, vaddr) & PTE_VALID))
        {
          paddr = super_mm_pgalloc(pgsize, 1);

          if (paddr == 0)
            {
              mmdbg("pgalloc OOM\n");
              return 0;
            }

          memset((void *)riscv_pgvaddr(paddr), 0, pgsize);
          mmu_ln_setentry(addrenv, paddr, vaddr, MMU_UDATA_FLAGS);
        }

      vaddr      = leafend;
      remaining  = (remaining > cover) ? remaining - cover : 0;
    }

  return brkaddr;
}
#endif


void super_mm_pginitialize(uintptr_t base, size_t size)
{
  mmdbgx("pginit base=", base);
  mmdbgx("  size=", size);


  for (int i = 0; i < CLASS_COUNT; i++)
    {
      g_free[i] = NULL;
      g_alloc_count[i] = 0;
    }

  g_alloc_bytes = 0;
  g_peak_bytes = 0;

  seed(base, size);
}

uintptr_t super_mm_pgalloc(size_t pgsize, unsigned int npages)
{
  int       i = class_of(pgsize);
  uintptr_t p;

  if (i < 0 || npages != 1)
    {
      mmdbgx("pgalloc bad sz=", pgsize);
      return 0;
    }

  p = take(i);
  mmdbgx("pgalloc sz=", pgsize);
  mmdbgx("  -> pa=", p);

  if (p != 0)
    {
      g_alloc_count[i]++;
      g_alloc_bytes += pgsize;
      if (g_alloc_bytes > g_peak_bytes)
        {
          g_peak_bytes = g_alloc_bytes;
        }

    }

  return p;
}

/* Print a one-line pool summary: live bytes and per-class page counts. */

void super_mm_pgstat_print(void)
{
  up_lowputs("pgpool: live=");
  put_hex(g_alloc_bytes);
  up_lowputs(" peak=");
  put_hex(g_peak_bytes);
  up_lowputs(" c256=");
  put_hex(g_alloc_count[0]);
  up_lowputs(" c4k=");
  put_hex(g_alloc_count[1]);
  up_lowputs(" c64k=");
  put_hex(g_alloc_count[2]);
  up_lowputs(" c1m=");
  put_hex(g_alloc_count[3]);
  up_lowputs("\n");
}

void super_mm_pgfree(uintptr_t paddr, size_t pgsize, unsigned int npages)
{
  int i = class_of(pgsize);

  if (i < 0 || npages != 1 || paddr == 0)
    {
      return;
    }

  mmdbgx("pgfree pa=", paddr);
  if (g_alloc_count[i] > 0)
    {
      g_alloc_count[i]--;
    }

  if (g_alloc_bytes >= pgsize)
    {
      g_alloc_bytes -= pgsize;
    }
  else
    {
      g_alloc_bytes = 0;
    }

  give(i, paddr);
}

#endif /* CONFIG_IBEX_MMU_SUPERSV32 */
