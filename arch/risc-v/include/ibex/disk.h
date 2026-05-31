#ifndef __ARCH_RISCV_INCLUDE_IBEX_DISK_H
#define __ARCH_RISCV_INCLUDE_IBEX_DISK_H

#include <stdint.h>

/* MMIO window.
 *
 * Physical disk peripheral is at PA 0x00040000, but with the MMU on it is
 * mapped into the IO window as a 256B page at VA 0x02000200 (see the
 * exp0_table_io static mapping in ibex_head.S):
 *
 *     UART  VA 0x02000000 -> PA 0x00020000
 *     Timer VA 0x02000100 -> PA 0x00030000
 *     Disk  VA 0x02000200 -> PA 0x00040000
 *
 * The kernel runs translated, so it must use the virtual address.
 */

#define DISK_BASE          0x02000200

/* Register offsets. */

#define DISK_CMD           (DISK_BASE + 0x00)
#define DISK_SECTOR_LO     (DISK_BASE + 0x04)
#define DISK_SECTOR_HI     (DISK_BASE + 0x08)
#define DISK_COUNT         (DISK_BASE + 0x0C)
#define DISK_BUF_ADDR      (DISK_BASE + 0x10)
#define DISK_STATUS        (DISK_BASE + 0x14)

/* Command codes. */

#define DISK_CMD_READ      1u
#define DISK_CMD_WRITE     2u

/* Status codes. */

#define DISK_STATUS_OK     0u
#define DISK_STATUS_ERROR  1u
#define DISK_STATUS_BUSY   2u

/* Sector geometry. */

#define DISK_SECTOR_BYTES  512u
#define DISK_LOG2_SECTOR   9       /* 2^9 = 512 */

/* Kernel-side prototype: register the block device. */

int ibex_disk_register(const char *devpath);

#endif /* __ARCH_RISCV_INCLUDE_IBEX_DISK_H */