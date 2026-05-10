/****************************************************************************
 * boards/risc-v/ibex/super-ibex/src/ibex_boardinit.c
 ****************************************************************************/

#include <nuttx/config.h>

#include <sys/mount.h>
#include <debug.h>
#include <errno.h>

#include <nuttx/board.h>

/****************************************************************************
 * Public Functions
 ****************************************************************************/

#ifdef CONFIG_BOARD_LATE_INITIALIZE
void board_late_initialize(void)
{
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