/****************************************************************************
 * boards/risc-v/ibex/super-ibex/src/ibex_boardinit.c
 ****************************************************************************/

#include <nuttx/config.h>

#include <sys/mount.h>
#include <debug.h>
#include <errno.h>
#include <stdio.h>

#include <nuttx/board.h>

#include <arch/ibex/disk.h>

/****************************************************************************
 * Public Functions
 ****************************************************************************/

#ifdef CONFIG_BOARD_LATE_INITIALIZE
void board_late_initialize(void)
{
  int ret;

  ret = ibex_disk_register("/dev/disk0");

  if (ret < 0)
    {
      printf("board: disk register failed: %d\n", ret);
      return;
    }

  ret = nx_mount("/dev/disk0", "/", "littlefs", 0, NULL);

  if (ret < 0)
    {
      printf("board: mount failed: %d  (run mklfs on disk.img?)\n", ret);
      return;
    }

  printf("board: / mounted from /dev/disk0 (littlefs)\n");
}
#endif

int board_app_initialize(uintptr_t arg)
{
#ifdef CONFIG_NSH_ARCHINIT
#  ifdef CONFIG_FS_PROCFS
  int ret = mount(NULL, "/proc", "procfs", 0, NULL);
  if (ret < 0)
    {
      _err("Failed to mount procfs at /proc: %d\n", ret);
    }
#  endif
#endif

  return 0;
}

#ifdef CONFIG_BOARDCTL_POWEROFF
/* Halt the Ibex simulator by writing 1 to the sim-control halt register
 * (0x00020008). Runs in kernel mode, where the I/O region is mapped, so a
 * user app can stop the sim via boardctl(BOARDIOC_POWEROFF, 0).
 */

int board_power_off(int status)
{
  (void)status;
  *(volatile unsigned int *)0x00020008 = 1;
  for (; ; );
  return 0;
}
#endif