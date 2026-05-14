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

/* Kernel heap: from the end of BSS to the start of the page pool.
 *
 * In our ld-kernel.script:
 *   _ebss = end of .bss + .pgtables, inside ksram
 *   PGPOOL_START = 0x001C0000, the bottom of pgram
 *
 * The kernel heap lives in whatever ksram space is left after
 * .data + .bss + .pgtables — i.e. from _ebss up to the top of ksram.
 */

extern uint8_t _ebss[];     /* from linker script */

#define KHEAP_START  ((uintptr_t)_ebss)
#define KHEAP_END    (KSRAM_START + KSRAM_SIZE)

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
