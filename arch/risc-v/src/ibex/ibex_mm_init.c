/****************************************************************************
 * arch/risc-v/src/ibex/ibex_mm_init.c
 *
 * Build kernel page tables for the Ibex super-ibex chip.
 * Identical in structure to qemu_rv_mm_init.c (upstream qemu-rv port);
 * the only differences are the addresses (board_memorymap.h) and the
 * 4 MiB-of-MMIO-only I/O region.
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/arch.h>

#include <stdint.h>
#include <assert.h>
#include <debug.h>

#include <arch/board/board_memorymap.h>

#include "riscv_internal.h"
#include "riscv_mmu.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* MMIO window: UART (0x20000), Timer (0x30000), Disk (0x40000).
 * Mapped at L2 page granularity to avoid clobbering the kflash L1 entry.
 */
#define MMU_IO_BASE     (0x00020000)   /* UART base */
#define MMU_IO_SIZE     (0x00030000)   /* covers UART(0x20000), Timer(0x30000), Disk(0x40000) */

/* Page tables live in the .pgtables linker section (see ld-kernel.script).
 * Two tables for SV32: L1 (1024 entries, 4 KiB) and L2 (1024 entries,
 * 4 KiB) — enough for the whole 1 MiB of kernel RAM.
 */
#define PGT_L1_PBASE    (uintptr_t)&m_l1_pgtable
#define PGT_L2_PBASE    (uintptr_t)&m_l2_pgtable
#define PGT_L1_VBASE    PGT_L1_PBASE     /* identity-mapped */
#define PGT_L2_VBASE    PGT_L2_PBASE

#define PGT_L1_SIZE     (1024 * 1)           /* 4 GiB at megapage granularity */
#define PGT_L2_SIZE     (1024 * 8)           /* 4 MiB at page granularity */

#define SLAB_COUNT      (sizeof(m_l2_pgtable) / RV_MMU_PAGE_SIZE)

#define KMM_PAGE_SIZE   RV_MMU_L2_PAGE_SIZE
#define KMM_PBASE       PGT_L2_PBASE
#define KMM_PBASE_IDX   2
#define KMM_SPBASE      PGT_L1_PBASE
#define KMM_SPBASE_IDX  1

/****************************************************************************
 * Private Types
 ****************************************************************************/

struct pgalloc_slab_s
{
  sq_entry_t *next;
  void       *memory;
};
typedef struct pgalloc_slab_s pgalloc_slab_t;

/****************************************************************************
 * Private Data
 ****************************************************************************/

static size_t m_l1_pgtable[PGT_L1_SIZE] locate_data(".pgtables");
static size_t m_l2_pgtable[PGT_L2_SIZE] locate_data(".pgtables");

/* Kernel mappings (exported for addrenv to compare against). */
uintptr_t g_kernel_mappings  = PGT_L1_VBASE;
uintptr_t g_kernel_pgt_pbase = PGT_L1_PBASE;

/* L2 slab allocator (single-slab in our case). */
static sq_queue_t      g_free_slabs;
static pgalloc_slab_t  g_slabs[SLAB_COUNT];

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static void slab_init(uintptr_t start)
{
  int i;
  sq_init(&g_free_slabs);
  for (i = 0; i < SLAB_COUNT; i++)
    {
      g_slabs[i].memory = (void *)start;
      sq_addlast((sq_entry_t *)&g_slabs[i], (sq_queue_t *)&g_free_slabs);
      start += RV_MMU_PAGE_SIZE;
    }
}

static uintptr_t slab_alloc(void)
{
  pgalloc_slab_t *slab = (pgalloc_slab_t *)sq_remfirst(&g_free_slabs);
  return slab ? (uintptr_t)slab->memory : 0;
}

/* Map [vaddr, vaddr+size) -> [paddr, paddr+size) at L2 granularity.
 * Identical in spirit to qemu_rv_mm_init.c's map_region().
 */
static void map_region(uintptr_t paddr, uintptr_t vaddr, size_t size,
                       uint32_t mmuflags)
{
  uintptr_t endaddr;
  uintptr_t pbase;
  int npages;
  int i;
  int j;

  npages  = (size + RV_MMU_PAGE_MASK) >> RV_MMU_PAGE_SHIFT;
  endaddr = vaddr + size;

  for (i = 0; i < npages; i += RV_MMU_PAGE_ENTRIES)
    {
      /* L1 entry already mapped? */

      pbase = mmu_pte_to_paddr(mmu_ln_getentry(KMM_SPBASE_IDX,
                                               KMM_SPBASE, vaddr));
      if (!pbase)
        {
          pbase = slab_alloc();
          DEBUGASSERT(pbase);
          mmu_ln_setentry(KMM_SPBASE_IDX, KMM_SPBASE, pbase, vaddr,
                          MMU_UPGT_FLAGS);
        }

      for (j = 0;
           j < RV_MMU_PAGE_ENTRIES && vaddr < endaddr;
           j++)
        {
          mmu_ln_setentry(KMM_PBASE_IDX, pbase, paddr, vaddr, mmuflags);
          paddr += KMM_PAGE_SIZE;
          vaddr += KMM_PAGE_SIZE;
        }
    }
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/* Build all kernel mappings.  Called from M-mode in step 9. */

void ibex_kernel_mappings(void)
{
  slab_init(KMM_PBASE);

  binfo("map I/O region\n");
  map_region(MMU_IO_BASE, MMU_IO_BASE, MMU_IO_SIZE, MMU_IO_FLAGS);

  binfo("map kernel text\n");
  map_region(KFLASH_START, KFLASH_START, KFLASH_SIZE, MMU_KTEXT_FLAGS);

  binfo("map kernel data\n");
  map_region(KSRAM_START, KSRAM_START, KSRAM_SIZE, MMU_KDATA_FLAGS);

  binfo("map page pool\n");
  map_region(PGPOOL_START, PGPOOL_START, PGPOOL_SIZE, MMU_KDATA_FLAGS);
}

/* Build mappings, then enable the MMU.  Called from M-mode, but the MMU
 * does not actually translate fetches until we drop to S-mode (step 9).
 */

/* Ibex does not support "fence rw,rw" or "fence.i" (they trap as illegal
 * instructions in this build).  sfence.vma already flushes the pipeline, so
 * those extra fence instructions in the generic mmu_write_satp() are
 * unnecessary and fatal here.  Write satp + sfence.vma directly.
 */
static inline void ibex_mmu_enable(uintptr_t pgbase)
{
  uintptr_t reg = mmu_satp_reg(pgbase, 0);
  __asm__ __volatile__(
    "csrw satp, %0\n"
    "sfence.vma x0, x0\n"
    :
    : "rK" (reg)
    : "memory"
  );
}

void ibex_mm_init(void)
{
  ibex_kernel_mappings();

  binfo("mmu_enable: satp=%" PRIuPTR "\n", g_kernel_pgt_pbase);
  ibex_mmu_enable(g_kernel_pgt_pbase);
}
