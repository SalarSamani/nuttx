/****************************************************************************
 * arch/risc-v/src/ibex/ibex_serial.c
 ****************************************************************************/

#include <nuttx/config.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>

#include <nuttx/arch.h>
#include <nuttx/serial/serial.h>
#include <nuttx/fs/ioctl.h>

#include "chip.h"
#include "riscv_internal.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

#define IBEX_SIM_CTRL_OUT_OFFSET   0x00
#define IBEX_SIM_CTRL_IN_OFFSET    0x10
#define IBEX_EOF_MARKER            0xFF

#ifndef CONFIG_UART0_RXBUFSIZE
#  define CONFIG_UART0_RXBUFSIZE   256
#endif
#ifndef CONFIG_UART0_TXBUFSIZE
#  define CONFIG_UART0_TXBUFSIZE   256
#endif

/****************************************************************************
 * Private Types
 ****************************************************************************/

struct ibex_uart_s
{
  uintptr_t base;
  bool      rx_valid;   /* true if rx_buf holds a valid character */
  uint8_t   rx_buf;     /* one-character lookahead                */
};

/****************************************************************************
 * Private Function Prototypes
 ****************************************************************************/

static int  ibex_setup(struct uart_dev_s *dev);
static void ibex_shutdown(struct uart_dev_s *dev);
static int  ibex_attach(struct uart_dev_s *dev);
static void ibex_detach(struct uart_dev_s *dev);
static int  ibex_ioctl(struct file *filep, int cmd, unsigned long arg);
static int  ibex_receive(struct uart_dev_s *dev, unsigned int *status);
static void ibex_rxint(struct uart_dev_s *dev, bool enable);
static bool ibex_rxavailable(struct uart_dev_s *dev);
static void ibex_send(struct uart_dev_s *dev, int ch);
static void ibex_txint(struct uart_dev_s *dev, bool enable);
static bool ibex_txready(struct uart_dev_s *dev);
static bool ibex_txempty(struct uart_dev_s *dev);

/****************************************************************************
 * Private Data
 ****************************************************************************/

static const struct uart_ops_s g_ibex_uart_ops =
{
  .setup       = ibex_setup,
  .shutdown    = ibex_shutdown,
  .attach      = ibex_attach,
  .detach      = ibex_detach,
  .ioctl       = ibex_ioctl,
  .receive     = ibex_receive,
  .rxint       = ibex_rxint,
  .rxavailable = ibex_rxavailable,
  .send        = ibex_send,
  .txint       = ibex_txint,
  .txready     = ibex_txready,
  .txempty     = ibex_txempty,
};

static struct ibex_uart_s g_uart0_priv =
{
  .base     = IBEX_SIM_CTRL_BASE,
  .rx_valid = false,
  .rx_buf   = 0,
};

static char g_uart0_rxbuf[CONFIG_UART0_RXBUFSIZE];
static char g_uart0_txbuf[CONFIG_UART0_TXBUFSIZE];

static struct uart_dev_s g_uart0_dev =
{
  .recv =
  {
    .size   = CONFIG_UART0_RXBUFSIZE,
    .buffer = g_uart0_rxbuf,
  },
  .xmit =
  {
    .size   = CONFIG_UART0_TXBUFSIZE,
    .buffer = g_uart0_txbuf,
  },
  .ops      = &g_ibex_uart_ops,
  .priv     = &g_uart0_priv,
  .isconsole = true,
};

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static int ibex_setup(struct uart_dev_s *dev)
{
  /* No baud, parity, or framing to configure. */
  return OK;
}

static void ibex_shutdown(struct uart_dev_s *dev)
{
  /* Nothing to undo. */
}

static int ibex_attach(struct uart_dev_s *dev)
{
  /* No interrupts. */
  return OK;
}

static void ibex_detach(struct uart_dev_s *dev)
{
}

static int ibex_ioctl(struct file *filep, int cmd, unsigned long arg)
{
  return -ENOTTY;
}

/* RX side */

static bool ibex_rxavailable(struct uart_dev_s *dev)
{
  struct ibex_uart_s *priv = (struct ibex_uart_s *)dev->priv;

  /* If we already peeked a character, it is still ready. */

  if (priv->rx_valid)
    {
      return true;
    }

  /* Read the input register. The hardware advances its read pointer
   * on every access, so this is a destructive read. We must cache
   * whatever we get so that ibex_receive() can return it.
   *
   * 0xFF means EOF or no data (stdin.txt is exhausted).
   * Anything else means a character is ready.
   *
   * Limitation: 0xFF (decimal 255) is also a valid byte value, so
   * binary data containing 0xFF would be misread as EOF. For ASCII
   * terminal use — which is all NSH ever needs — this is fine.
   */

  uint32_t val =
    *(volatile uint32_t *)(priv->base + IBEX_SIM_CTRL_IN_OFFSET);

  if (val == IBEX_EOF_MARKER)
    {
      return false;
    }

  priv->rx_buf   = (uint8_t)(val & 0xff);
  priv->rx_valid = true;
  return true;
}

static int ibex_receive(struct uart_dev_s *dev, unsigned int *status)
{
  struct ibex_uart_s *priv = (struct ibex_uart_s *)dev->priv;

  *status = 0;

  /* If rxavailable() peeked a byte, return it now. */

  if (priv->rx_valid)
    {
      priv->rx_valid = false;
      return (int)priv->rx_buf;
    }

  /* No cached byte: read the register directly. */

  uint32_t val =
    *(volatile uint32_t *)(priv->base + IBEX_SIM_CTRL_IN_OFFSET);

  if (val == IBEX_EOF_MARKER)
    {
      return -1;
    }

  return (int)(val & 0xff);
}

static void ibex_rxint(struct uart_dev_s *dev, bool enable)
{
  /* We have no RX interrupts. The upper half calls rxint(true) just
   * before sleeping on recvsem. We use that moment to drain any data
   * already in the input register straight into the upper half's RX
   * ring buffer. uart_recvchars() loops while ibex_rxavailable() is
   * true and feeds bytes via ibex_receive(); when it has buffered
   * anything it calls uart_datareceived() which posts recvsem.
   *
   * After this function returns, the upper half re-checks the ring
   * buffer. If we delivered a byte, it skips the sleep entirely. So
   * NSH's readline() never blocks while data is available in
   * stdin.txt.
   */

  if (enable)
    {
      uart_recvchars(dev);
    }
}

/* TX side */

static void ibex_send(struct uart_dev_s *dev, int ch)
{
  struct ibex_uart_s *priv = (struct ibex_uart_s *)dev->priv;
  *(volatile uint32_t *)(priv->base + IBEX_SIM_CTRL_OUT_OFFSET) =
    (uint32_t)(uint8_t)ch;
}

static void ibex_txint(struct uart_dev_s *dev, bool enable)
{
  /* No TX interrupts. Drain whatever is queued right now. */
  if (enable)
    {
      uart_xmitchars(dev);
    }
}

static bool ibex_txready(struct uart_dev_s *dev)
{
  /* The simulator output register never blocks. */
  return true;
}

static bool ibex_txempty(struct uart_dev_s *dev)
{
  return true;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

void riscv_serialinit(void)
{
  uart_register("/dev/console", &g_uart0_dev);
  uart_register("/dev/ttyS0",   &g_uart0_dev);
}

/* Some architectures expect this earlier hook. */

void riscv_earlyserialinit(void)
{
}

/****************************************************************************
 * Name: up_putc
 *
 * Description:
 *   Provide priority, low-level access to support OS debug writes. Routes
 *   directly to the polled lowputc backend so that early boot and panic
 *   output work before the serial driver is registered.
 *
 ****************************************************************************/

void up_putc(int ch)
{
  riscv_lowputc((char)ch);
}