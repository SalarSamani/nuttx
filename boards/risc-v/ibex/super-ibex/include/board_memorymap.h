/****************************************************************************
 * boards/risc-v/ibex/super-ibex/include/board_memorymap.h
 ****************************************************************************/

#ifndef __BOARDS_RISCV_IBEX_SUPER_IBEX_INCLUDE_BOARD_MEMORYMAP_H
#define __BOARDS_RISCV_IBEX_SUPER_IBEX_INCLUDE_BOARD_MEMORYMAP_H

/* Ibex simple_system memory map.
 *
 * Physical RAM:  0x00100000 - 0x001FFFFF (1 MiB)
 * UART (sim):    0x00020000 - 0x000203FF (1 KiB MMIO)
 * Timer:         0x00030000 - 0x000300FF (1 KiB MMIO)
 * Disk:          0x00040000 - 0x000403FF (1 KiB MMIO)
 *
 * Inside the 1 MiB of RAM we split:
 *
 *   kflash   0x00100000 - 0x0017FFFF   512 KiB   kernel text + rodata
 *   ksram    0x00180000 - 0x001BFFFF   256 KiB   kernel data + bss + pgtables
 *   pgram    0x001C0000 - 0x001FFFFF   256 KiB   page pool (user pages)
 *
 * "kflash" and "ksram" are the conventional names from rv-virt.
 * On Ibex everything is RAM, so kflash is just the read-only-ish
 * portion of RAM, not real flash.
 */

#define KFLASH_START   (0x00100000)
#define KFLASH_SIZE    (512 * 1024)

#define KSRAM_START    (0x00180000)
#define KSRAM_SIZE     (256 * 1024)

#define PGPOOL_START   (0x001C0000)
#define PGPOOL_SIZE    (256 * 1024)

/* MMIO peripherals. */

#define MMIO_BASE      (0x00020000)
#define MMIO_SIZE      (0x00030000)   /* covers UART, timer, disk windows */

/* User-space virtual address layout. We use the upper half of the SV32
 * address space for the kernel (id-mapped) and start user-mode programs
 * at 0x80000000. This matches rv-virt's knsh32 conventions and gives
 * user processes a clear, large virtual address space that does not
 * collide with kernel pages.
 */

#define UFLASH_VBASE   (0x80000000)
#define USRAM_VBASE    (0x80100000)

#endif /* __BOARDS_RISCV_IBEX_SUPER_IBEX_INCLUDE_BOARD_MEMORYMAP_H */