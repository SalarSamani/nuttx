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

#include "chip.h"
#include "riscv_internal.h"
#include "riscv_mmu.h"

struct pgalloc_slab_s
{
  sq_entry_t *next;
  void       *memory;
};
typedef struct pgalloc_slab_s pgalloc_slab_t;

#ifdef CONFIG_BUILD_KERNEL

#ifdef CONFIG_ARCH_MMU_TYPE_SUPERSV32

/* Linker-provided per-region VMA/LMA bases and ends. */
extern uintptr_t __kflash_vma_start;
extern uintptr_t __kflash_vma_end;
extern uintptr_t __kflash_lma_start;

extern uintptr_t __ksram_vma_start;
extern uintptr_t __ksram_vma_end;
extern uintptr_t __ksram_lma_start;

extern uintptr_t __pgtables_vma_start;
extern uintptr_t __pgtables_vma_end;
extern uintptr_t __pgtables_lma_start;

/* Page table memory*/
#define PGTABLE_MAX_COUNT           (8)

static sq_queue_t      g_free_slabs;
static pgalloc_slab_t  g_slabs[PGTABLE_MAX_COUNT];

static uint8_t page_pool[PGTABLE_MAX_COUNT * RV_MMU_256B_PAGE_SIZE]
    __attribute__((aligned(RV_MMU_256B_PAGE_SIZE)));

static void slab_init(uintptr_t page_pool_base)
  {
    sq_init(&g_free_slabs);
    for (size_t i = 0; i < PGTABLE_MAX_COUNT; i++)
      {
        g_slabs[i].memory = (void *)(page_pool_base + i * RV_MMU_256B_PAGE_SIZE);
        sq_addlast((sq_entry_t *)&g_slabs[i], &g_free_slabs);
      }
    riscv_lowputs("Slab allocator initialized.\n");
    riscv_lowputs("Free slabs:\n");
    for (size_t i = 0; i < PGTABLE_MAX_COUNT; i++)
      {
        riscv_lowputs("  ");
        riscv_lowputhex((uintptr_t)g_slabs[i].memory);
        riscv_lowputs("\n");
      }  
    return;
  }

static uintptr_t slab_alloc(void)
  {
    if (sq_empty(&g_free_slabs))
      {
        return (uintptr_t)NULL;
      }
    pgalloc_slab_t *slab = (pgalloc_slab_t *)sq_remfirst(&g_free_slabs);
    uint8_t *mem = (uint8_t *)slab->memory;
    for (size_t i = 0; i < RV_MMU_256B_PAGE_SIZE; i++)
      {
        mem[i] = 0;
      }
    return (uintptr_t)mem;
  }

/* Map exactly one page. Page size is decided by vaddr (highest non-zero exp).
 * paddr must be aligned to that page size (hardware faults otherwise).
 */
static void map_one_page(uintptr_t paddr, uintptr_t vaddr, uint64_t mmuflags)
  {
    const unsigned int l1vpn  = L1VPN(vaddr);
    const unsigned int l0vpn  = L0VPN(vaddr);
    const unsigned int exp_sel = exp_selector(vaddr);
    const size_t pgsize       = page_size_for_vaddr(vaddr);
    const uintptr_t leaf_mask = ~(pgsize - 1U);
    uintptr_t l1pte;
    uintptr_t *l0base_ptr;
    uintptr_t l0pte;
    uintptr_t *exp_base_ptr;

    /* paddr must match the page size the hardware will use for vaddr. */
    if ((paddr & (pgsize - 1U)) != 0U)
      {
        riscv_lowputs("Error: paddr is not aligned to the page size for the given vaddr in map_one_page()\n");
        return;
      }

    l1pte = read_l1pte(l1vpn);
    if (!(l1pte & PTE_VALID))
      {
        uintptr_t l0base   = slab_alloc();
        uintptr_t exp_base = slab_alloc();

        if (l0base == 0 || exp_base == 0)
          {
            riscv_lowputs("Error: Failed to allocate page table memory in map_one_page()\n");
            return;
          }

        l0base_ptr = (uintptr_t *)l0base;
        write_l1pte(l1vpn, l0base | PTE_VALID);

        for (size_t i = 0; i < RV_MMU_EXP_COUNT; i++)
          {
            l0base_ptr[l0vpn + i * RV_MMU_PTE_COUNT_PER_TABLE] =
              (exp_base + i * RV_MMU_PAGE_TABLE_SIZE) | PTE_VALID;
          }
      }
    else
      {
        l0base_ptr = (uintptr_t *)(l1pte & TABLE_BASE_MASK);

        if (!(l0base_ptr[l0vpn] & PTE_VALID))
          {
            uintptr_t exp_base = slab_alloc();

            if (exp_base == 0)
              {
                riscv_lowputs("Error: Failed to allocate page table memory in map_one_page()\n");
                return;
              }

            for (size_t i = 0; i < RV_MMU_EXP_COUNT; i++)
              {
                l0base_ptr[l0vpn + i * RV_MMU_PTE_COUNT_PER_TABLE] =
                  (exp_base + i * RV_MMU_PAGE_TABLE_SIZE) | PTE_VALID;
              }
          }
      }

    l1pte        = read_l1pte(l1vpn);
    l0base_ptr   = (uintptr_t *)(l1pte & TABLE_BASE_MASK);
    l0pte        = l0base_ptr[l0vpn + exp_sel * RV_MMU_PTE_COUNT_PER_TABLE];
    exp_base_ptr = (uintptr_t *)(l0pte & TABLE_BASE_MASK);

    /* HW never writes A/D, so set them up front. */
    exp_base_ptr[exp_vpn_part(vaddr)] =
      (paddr & leaf_mask) | mmuflags | PTE_VALID | PTE_A | PTE_D;
  }

/* Map a range. Hardware picks the page size from vaddr's highest non-zero
 * exp nibble, so each step covers exactly that page size. paddr must be
 * aligned to the selected page size (concatenation walker).
 */
static void map_region(uintptr_t paddr, uintptr_t vaddr, size_t size, uint64_t mmuflags)
  {
    if (size == 0)
      {
        return;
      }

    /* Start must be aligned to the page size HW will pick for vaddr. */
    size_t start_pgsize = page_size_for_vaddr(vaddr);
    if ((paddr & (start_pgsize - 1U)) != 0U)
      {
        
        riscv_lowputs("Error: vaddr or paddr is not aligned to the page size in map_region()\n");
        return;
      }

    while (size > 0)
      {
        size_t pgsize = page_size_for_vaddr(vaddr);
        size_t step   = (pgsize > size) ? size : pgsize;

        map_one_page(paddr, vaddr, mmuflags);
        paddr += step;
        vaddr += step;
        size  -= step;
      }
  }

/* Same layout as ibex_head.S l0_table (lin1=0):
 *   lin0=0: identity 0x00000000..0x000FFFFF
 *   lin0=2: IO win   0x02000000..0x020FFFFF
 *   lin0=8: kernel VMA window
 *     kflash VA 0x08000000..0x0803FFFF -> PA 0x00100000..0x0013FFFF
 *     ksram  VA 0x08040000..0x0805FFFF -> PA 0x00140000..0x0015FFFF
 *     pgram  VA 0x08060000..0x080FFFFF -> PA 0x00160000..0x001FFFFF
 */

static void ibex_kernel_mappings(void)
{
    slab_init((uintptr_t)page_pool);

    /* Stage the new lin1=0 mappings under L1[1] (an unused slot) so the
     * live mapping under L1[0] (head.S tables) is untouched while we
     * build. After everything is populated we move the new L2 base into
     * L1[0] in one csrw + sfence.vma — no faulting window.
     *
     * Trick: map_one_page indexes L1 by L1VPN(vaddr), so during the build
     * we pass vaddrs with bit[31:28] = 1 (OR'd into the requested VA),
     * which routes the writes to L1[1].
     */
    const uintptr_t stage = 0x10000000;

    /* Identity 0..2MB (lin0=0 and lin0=1 sub-chunks).
     * 0x00000000..0x000FFFFF: RW, 16x256B + 15x4KB + 15x64KB
     * 0x00100000..0x001FFFFF: 1x1MB (RX)  — matches head.S exp3_table_lo0
     */
    map_region(0x00000000, stage | 0x00000000,
               RV_MMU_1M_PAGE_SIZE, MMU_KDATA_FLAGS);
    map_region(0x00100000, stage | 0x00100000,
               RV_MMU_1M_PAGE_SIZE, MMU_KTEXT_FLAGS);

    /* IO window VA 0x02000000..0x020FFFFF -> PA 0..1MB (same as head.S). */
    map_region(0x00000000, stage | 0x02000000,
               RV_MMU_1M_PAGE_SIZE, MMU_IO_FLAGS);

    /* Kernel VMA window (kflash + ksram + pgram). */
    map_region((uintptr_t)&__kflash_lma_start,
               stage | (uintptr_t)&__kflash_vma_start,
               (uintptr_t)&__kflash_vma_end -
                 (uintptr_t)&__kflash_vma_start,
               MMU_KTEXT_FLAGS);

    map_region((uintptr_t)&__ksram_lma_start,
               stage | (uintptr_t)&__ksram_vma_start,
               (uintptr_t)&__ksram_vma_end -
                 (uintptr_t)&__ksram_vma_start,
               MMU_KDATA_FLAGS);

    map_region((uintptr_t)&__pgtables_lma_start,
               stage | (uintptr_t)&__pgtables_vma_start,
               (uintptr_t)&__pgtables_vma_end -
                 (uintptr_t)&__pgtables_vma_start,
               MMU_KDATA_FLAGS);

    /* Atomically swap: copy the freshly built L2 base from L1[1] to L1[0],
     * then clear L1[1]. The new tables now serve lin1=0 just like head.S.
     */
    uintptr_t new_l1 = read_l1pte(L1VPN(stage));
    write_l1pte(0, new_l1);
    write_l1pte(L1VPN(stage), 0);
    __asm__ volatile ("sfence.vma x0, x0");
}

void ibex_mm_init(void)
{
    ibex_kernel_mappings();

    /* TODO: enable MMU (mmu_enable / satp) once page tables are complete. */
}


#elif CONFIG_ARCH_MMU_TYPE_SV32
#error "SV32 MMU support is not implemented yet for Ibex"
#else
#  error "Unsupported RISC-V MMU implementation selected"
#endif // CONFIG_ARCH_MMU_TYPE_SUPERSV32
#endif // CONFIG_BUILD_KERNEL
