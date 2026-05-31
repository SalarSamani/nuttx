/****************************************************************************
 * arch/risc-v/src/ibex/ibex_allocateheap.c
 *
 * Chip-level heap providers for kernel-build mode.
 *
 *   - up_allocate_kheap: tells the scheduler where the kernel heap is.
 *   - up_allocate_pgheap: tells mm_pgalloc where the page pool is.
 *   - up_textheap_* / up_dataheap_*: per-process text and data page
 *     allocation used by the ELF loader.
 *
 * Modeled on arch/risc-v/src/qemu-rv/qemu_rv_allocateheap.c and the
 * matching jh7110/k230 files.
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/arch.h>
#include <nuttx/mm/mm.h>
#include <nuttx/kmalloc.h>
#include <nuttx/userspace.h>

#include <stdint.h>
#include <sys/types.h>

#include <arch/board/board_memorymap.h>

/* Kernel heap: from the top of the idle stack to the top of the ksram VMA.
 *
 * Both __stack_top and __ksram_vma_end are VMA symbols (0x08040000 range),
 * exported by ld-kernel-supersv32.script.  Using PA-based bounds (e.g.
 * KSRAM_START + KSRAM_SIZE = 0x00160000) against a VMA start symbol causes
 * the size to wrap around to ~4 GB, making kmm_malloc hand out pointers that
 * alias the page pool (0x08060000+ → PA 0x00160000+) and corrupt user pages.
 */

extern uint8_t __stack_top[];     /* from linker script: VMA top of idle stack */
extern uint8_t __ksram_vma_end[]; /* from linker script: VMA top of ksram window */

/* Both symbols are VMAs (0x08040000 range), so the subtraction is valid.
 * Heap starts after the statically-allocated idle stack (__stack_top) and
 * ends at the top of the ksram kernel VMA window.
 */

#define KHEAP_START  ((uintptr_t)__stack_top)
#define KHEAP_END    ((uintptr_t)__ksram_vma_end)

void up_allocate_kheap(void **heap_start, size_t *heap_size)
{
  *heap_start = (void *)KHEAP_START;
  *heap_size  = KHEAP_END - KHEAP_START;
}

#ifdef CONFIG_MM_PGALLOC
void up_allocate_pgheap(void **heap_start, size_t *heap_size)
{
  *heap_start = (void *)PGPOOL_START;
  *heap_size  = PGPOOL_SIZE;
}
#endif

/****************************************************************************
 * up_textheap_* and up_dataheap_*
 *
 * Used by the ELF loader (libc/elf/---) to allocate pages for a user
 * process's .text and .data segments. The simplest valid implementation
 * is to route them to the same page allocator that backs the page pool;
 * that is what qemu-rv does too.
 ****************************************************************************/

#if defined(CONFIG_ARCH_HAVE_TEXT_HEAP) || defined(CONFIG_BUILD_KERNEL)

void *up_textheap_memalign(size_t align, size_t size)
{
  return kmm_memalign(align, size);
}

void up_textheap_free(void *p)
{
  if (p != NULL)
    {
      kmm_free(p);
    }
}

bool up_textheap_heapmember(void *p)
{
  return kmm_heapmember(p);
}

#endif

#if defined(CONFIG_ARCH_HAVE_DATA_HEAP) || defined(CONFIG_BUILD_KERNEL)

void *up_dataheap_memalign(size_t align, size_t size)
{
  return kmm_memalign(align, size);
}

void up_dataheap_free(void *p)
{
  if (p != NULL)
    {
      kmm_free(p);
    }
}

bool up_dataheap_heapmember(void *p)
{
  return kmm_heapmember(p);
}

#endif
