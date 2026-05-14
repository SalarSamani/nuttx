/****************************************************************************
 * boards/risc-v/ibex/super-ibex/src/ibex_appinit.c
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/board.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/mount.h>

#include <arch/ibex/disk.h>

int board_app_initialize(uintptr_t arg)
{
  int ret;

  ret = ibex_disk_register("/dev/disk0");

  if (ret < 0)
    {
      printf("board: disk register failed: %d\n", ret);
      return 0;
    }

  ret = nx_mount("/dev/disk0", "/data", "littlefs", 0, NULL);

  if (ret < 0)
    {
      printf("board: mount failed: %d  (run mklfs on disk.img?)\n", ret);
      return 0;
    }

  printf("board: /data mounted from /dev/disk0 (littlefs)\n");
  return 0;
}