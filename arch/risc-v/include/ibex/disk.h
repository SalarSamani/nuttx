#ifndef __ARCH_RISCV_INCLUDE_IBEX_DISK_H
#define __ARCH_RISCV_INCLUDE_IBEX_DISK_H

#include <stdint.h>

/* MMIO window — matches cfg_device_addr_base[Disk] in ibex_simple_system.sv. */

#define DISK_BASE          0x00040000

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