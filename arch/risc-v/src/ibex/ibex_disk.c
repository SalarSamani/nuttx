/****************************************************************************
 * arch/risc-v/src/ibex/ibex_disk.c
 *
 * NuttX block driver for the Ibex simple_system disk peripheral.
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/fs/fs.h>
#include <nuttx/mutex.h>

#include <errno.h>
#include <stdint.h>
#include <string.h>

#include <arch/ibex/disk.h>


#define MMIO32(a)  (*(volatile uint32_t *)(uintptr_t)(a))

/* Physical RAM extent the disk peripheral can DMA into. */

#define RAM_PBASE   (CONFIG_RAM_START)
#define RAM_PEND    (CONFIG_RAM_START + CONFIG_RAM_SIZE)

/* Kernel RAM is mapped at a single uniform offset (see ibex_mm_init.c):
 *
 *     kflash VA 0x08000000..0x0803FFFF -> PA 0x00100000..0x0013FFFF
 *     ksram  VA 0x08040000..0x0805FFFF -> PA 0x00140000..0x0015FFFF
 *     pgram  VA 0x08060000..0x080FFFFF -> PA 0x00160000..0x001FFFFF
 *
 * i.e. the whole 1 MiB of kernel RAM lives at VA = PA + KRAM_VA_OFFSET.
 */

#define KRAM_VBASE      (0x08000000)
#define KRAM_VA_OFFSET  (KRAM_VBASE - CONFIG_RAM_START)

/* Translate a buffer virtual address to the physical address the disk
 * peripheral must DMA against. The peripheral works in PHYSICAL addresses;
 * with the MMU on the filesystem hands us a kernel VA in the 0x08... window.
 */

static inline uintptr_t ibex_disk_pa(const void *buf)
{
  uintptr_t va = (uintptr_t)buf;

  if (va >= KRAM_VBASE && va < KRAM_VBASE + CONFIG_RAM_SIZE)
    {
      return va - KRAM_VA_OFFSET;
    }

  /* Already physical (or an unexpected region): leave unchanged and let the
   * bounds check below catch anything outside RAM.
   */

  return va;
}

struct ibex_disk_dev_s
{
  mutex_t  lock;
  uint32_t nsectors;
};

static struct ibex_disk_dev_s g_disk;

/* Forward decls. */

static int     ibex_disk_open    (FAR struct inode *inode);
static int     ibex_disk_close   (FAR struct inode *inode);
static ssize_t ibex_disk_read    (FAR struct inode *inode,
                                  FAR unsigned char *buf,
                                  blkcnt_t start_sector,
                                  unsigned int nsectors);
static ssize_t ibex_disk_write   (FAR struct inode *inode,
                                  FAR const unsigned char *buf,
                                  blkcnt_t start_sector,
                                  unsigned int nsectors);
static int     ibex_disk_geometry(FAR struct inode *inode,
                                  FAR struct geometry *geom);

static const struct block_operations g_disk_ops =
{
  .open     = ibex_disk_open,
  .close    = ibex_disk_close,
  .read     = ibex_disk_read,
  .write    = ibex_disk_write,
  .geometry = ibex_disk_geometry,
  .ioctl    = NULL,
};

static int ibex_disk_open(FAR struct inode *inode)
{
  return OK;
}

static int ibex_disk_close(FAR struct inode *inode)
{
  return OK;
}

static ssize_t ibex_disk_read(FAR struct inode *inode,
                              FAR unsigned char *buf,
                              blkcnt_t start_sector,
                              unsigned int nsectors)
{
  uint32_t  status;
  ssize_t   ret;
  uintptr_t pa;

  if (buf == NULL || nsectors == 0)
    {
      return -EINVAL;
    }

  /* The peripheral DMAs against PHYSICAL addresses. With the MMU on, the
   * filesystem hands us a virtual buffer; translate it to physical first.
   */

  pa = ibex_disk_pa(buf);


  if (pa < RAM_PBASE || pa >= RAM_PEND)
    {
      return -EFAULT;
    }

  if (pa & 0x3)
    {
      return -EINVAL;       /* must be 4-byte aligned */
    }

  nxmutex_lock(&g_disk.lock);

  MMIO32(DISK_SECTOR_LO) = (uint32_t)start_sector;
  MMIO32(DISK_SECTOR_HI) = 0u;
  MMIO32(DISK_COUNT)     = nsectors;
  MMIO32(DISK_BUF_ADDR)  = (uint32_t)pa;

  __asm__ volatile ("fence ow, ow" ::: "memory");

  MMIO32(DISK_CMD) = DISK_CMD_READ;

  do
    {
      status = MMIO32(DISK_STATUS);
    }
  while (status == DISK_STATUS_BUSY);

  ret = (status == DISK_STATUS_OK) ? (ssize_t)nsectors : -EIO;

  nxmutex_unlock(&g_disk.lock);
  return ret;
}

static ssize_t ibex_disk_write(FAR struct inode *inode,
                               FAR const unsigned char *buf,
                               blkcnt_t start_sector,
                               unsigned int nsectors)
{
  uint32_t  status;
  ssize_t   ret;
  uintptr_t pa;

  if (buf == NULL || nsectors == 0)
    {
      return -EINVAL;
    }

  pa = ibex_disk_pa(buf);

  if (pa < RAM_PBASE || pa >= RAM_PEND)
    {
      return -EFAULT;
    }

  if (pa & 0x3)
    {
      return -EINVAL;
    }

  nxmutex_lock(&g_disk.lock);

  MMIO32(DISK_SECTOR_LO) = (uint32_t)start_sector;
  MMIO32(DISK_SECTOR_HI) = 0u;
  MMIO32(DISK_COUNT)     = nsectors;
  MMIO32(DISK_BUF_ADDR)  = (uint32_t)pa;

  __asm__ volatile ("fence ow, ow" ::: "memory");
  MMIO32(DISK_CMD) = DISK_CMD_WRITE;

  do
    {
      status = MMIO32(DISK_STATUS);
    }
  while (status == DISK_STATUS_BUSY);

  ret = (status == DISK_STATUS_OK) ? (ssize_t)nsectors : -EIO;

  nxmutex_unlock(&g_disk.lock);
  return ret;
}

static int ibex_disk_geometry(FAR struct inode *inode,
                              FAR struct geometry *geom)
{
  if (geom == NULL)
    {
      return -EINVAL;
    }

  memset(geom, 0, sizeof(*geom));
  geom->geo_available    = true;
  geom->geo_mediachanged = false;
  geom->geo_writeenabled = true;
  geom->geo_nsectors     = g_disk.nsectors;
  geom->geo_sectorsize   = DISK_SECTOR_BYTES;
  return OK;
}

int ibex_disk_register(const char *devpath)
{
  int ret;

  nxmutex_init(&g_disk.lock);
  g_disk.nsectors = 16384;  /* 8 MiB image. */

  ret = register_blockdriver(devpath, &g_disk_ops, 0, &g_disk);
  return ret;
}