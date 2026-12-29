/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * UART0 from embedded board.dtb (polling). Gate/reset/pins/baud/reg
 * come from FDT; register program matches the proven divisor path.
 */

#include <rthw.h>
#include <rtthread.h>
#ifdef RT_USING_SERIAL
#include <rtdevice.h>

#include "amp_mbox.h"
#include "board.h"
#include "drv_uart.h"
#include "drv_fdt.h"
#include "plic.h"

#define UART_RBR         0x00
#define UART_THR         0x00
#define UART_DLL         0x00
#define UART_DLM         0x04
#define UART_IER         0x04
#define UART_FCR         0x08
#define UART_LCR         0x0c
#define UART_MCR         0x10
#define UART_LSR         0x14
#define UART_IER_RDI     0x01
#define UART_LSR_DR      0x01
#define UART_LSR_THRE    0x20
#define UART_LCR_DLAB    0x80
#define UART_LCR_8N1     0x03
#define UART_FCR_EN      0x07
#define UART_MCR_DTR_RTS 0x03

/* sun252iw1 GPIO bank stride (PH_CFG1 is 0x02000154). */
#define SUNXI_GPIO_BASE        0x02000000U
#define SUNXI_GPIO_PORT_STRIDE 0x30U

static struct rt_serial_device serial0;
static struct v861_uart_fdt g_uart_fdt;
static rt_ubase_t g_uart_base = V861_UART0_BASE;
static rt_bool_t g_uart_hw_ready = RT_FALSE;
static rt_bool_t g_uart_rx_owner = RT_TRUE;

static rt_uint32_t uart_read(rt_ubase_t offset)
{
    return *(volatile rt_uint32_t *)(g_uart_base + offset);
}

static void uart_write(rt_ubase_t offset, rt_uint32_t value)
{
    *(volatile rt_uint32_t *)(g_uart_base + offset) = value;
}

static void mmio_set_bit(rt_ubase_t addr, rt_uint32_t bit)
{
    rt_uint32_t v = *(volatile rt_uint32_t *)addr;
    *(volatile rt_uint32_t *)addr = v | (1U << bit);
}

static void mmio_clr_bit(rt_ubase_t addr, rt_uint32_t bit)
{
    rt_uint32_t v = *(volatile rt_uint32_t *)addr;
    *(volatile rt_uint32_t *)addr = v & ~(1U << bit);
}

static void v861_apply_pin(rt_uint32_t port, rt_uint32_t pin, rt_uint32_t func)
{
    rt_ubase_t cfg;
    rt_uint32_t shift;
    rt_uint32_t value;

    cfg = SUNXI_GPIO_BASE + port * SUNXI_GPIO_PORT_STRIDE + (pin / 8U) * 4U;
    shift = (pin % 8U) * 4U;
    value = *(volatile rt_uint32_t *)cfg;
    value = (value & ~(0xFU << shift)) | ((func & 0xFU) << shift);
    *(volatile rt_uint32_t *)cfg = value;
}

static void v861_uart0_hw_init(const struct v861_uart_fdt *cfg, rt_bool_t full_hw)
{
    rt_uint32_t divisor;
    rt_uint32_t i;

    g_uart_base = cfg->reg;
    if (!full_hw)
    {
        return;
    }

    /* Match SyterKit/SPL: gate off, reset assert, release reset, gate on. */
    mmio_clr_bit(cfg->gate_reg, cfg->gate_bit);
    mmio_clr_bit(cfg->reset_reg, cfg->reset_bit);
    for (i = 0; i < 1000; i++)
    {
        __asm__ volatile("nop");
    }
    mmio_set_bit(cfg->reset_reg, cfg->reset_bit);
    mmio_set_bit(cfg->gate_reg, cfg->gate_bit);

    for (i = 0; i < cfg->pin_count; i++)
    {
        v861_apply_pin(cfg->pin_port[i], cfg->pin_num[i], cfg->pin_func[i]);
    }

    divisor = cfg->clk_hz / (16U * cfg->baud);
    if (divisor == 0)
    {
        divisor = 13;
    }

    uart_write(UART_IER, 0);
    uart_write(UART_LCR, UART_LCR_DLAB);
    uart_write(UART_DLL, divisor);
    uart_write(UART_DLM, 0);
    uart_write(UART_LCR, UART_LCR_8N1);
    uart_write(UART_FCR, UART_FCR_EN);
    uart_write(UART_MCR, UART_MCR_DTR_RTS);
}

static rt_err_t uart_configure(struct rt_serial_device *serial, struct serial_configure *cfg)
{
    RT_UNUSED(serial);

    /* UART0 is configured once for 8N1 at the board's baud rate. */
    if (cfg == RT_NULL || cfg->baud_rate != g_uart_fdt.baud ||
        cfg->data_bits != DATA_BITS_8 || cfg->stop_bits != STOP_BITS_1 ||
        cfg->parity != PARITY_NONE || cfg->bit_order != BIT_ORDER_LSB ||
        cfg->invert != NRZ_NORMAL || cfg->flowcontrol != RT_SERIAL_FLOWCONTROL_NONE)
    {
        return -RT_EINVAL;
    }

    return RT_EOK;
}

static rt_err_t uart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    rt_uint32_t ctrl_arg = (rt_uint32_t)(rt_ubase_t)arg;

    RT_UNUSED(serial);

#ifdef BOARD_AVAOTA_F2_C907
    if ((cmd == RT_DEVICE_CTRL_SET_INT || cmd == RT_DEVICE_CTRL_CLR_INT) &&
        amp_read(AMP_SLOT_E907_UART) == AMP_MAGIC_E907_UART)
    {
        rt_hw_uart_release_rx();
    }
#endif
    if (!g_uart_rx_owner && (cmd == RT_DEVICE_CTRL_SET_INT || cmd == RT_DEVICE_CTRL_CLR_INT))
    {
        return RT_EOK;
    }

    switch (cmd)
    {
    case RT_DEVICE_CTRL_SET_INT:
        if (ctrl_arg & RT_DEVICE_FLAG_INT_RX)
        {
            uart_write(UART_IER, uart_read(UART_IER) | UART_IER_RDI);
            v861_plic_enable_irq((int)g_uart_fdt.irq);
#ifdef BOARD_AVAOTA_F2_E907
            amp_write(AMP_SLOT_E907_UART, AMP_MAGIC_E907_UART);
#endif
        }
        break;
    case RT_DEVICE_CTRL_CLR_INT:
        if (ctrl_arg & RT_DEVICE_FLAG_INT_RX)
        {
            uart_write(UART_IER, uart_read(UART_IER) & ~UART_IER_RDI);
            v861_plic_disable_irq((int)g_uart_fdt.irq);
#ifdef BOARD_AVAOTA_F2_E907
            amp_write(AMP_SLOT_E907_UART, 0);
#endif
        }
        break;
    default:
        break;
    }

    return RT_EOK;
}

static int uart_putc(struct rt_serial_device *serial, char c)
{
    rt_uint32_t spins = 1000000U;

    RT_UNUSED(serial);
    /* The serial core handles CR/LF translation in stream mode. */
    while ((uart_read(UART_LSR) & UART_LSR_THRE) == 0)
    {
        if (--spins == 0)
        {
            return -RT_ETIMEOUT;
        }
    }
    uart_write(UART_THR, (rt_uint8_t)c);
    return 1;
}

static int uart_getc(struct rt_serial_device *serial)
{
    RT_UNUSED(serial);

    if (!g_uart_rx_owner)
    {
        return -1;
    }

    /* Non-blocking: the serial framework drains the FIFO until getc() == -1. */
    if ((uart_read(UART_LSR) & UART_LSR_DR) == 0)
    {
        return -1;
    }
    return (int)(uart_read(UART_RBR) & 0xff);
}

static rt_ssize_t uart_dma_transmit(struct rt_serial_device *serial, rt_uint8_t *buf, rt_size_t size, int direction)
{
    RT_UNUSED(serial);
    RT_UNUSED(buf);
    RT_UNUSED(size);
    RT_UNUSED(direction);
    return 0;
}

static void v861_uart0_isr(int irq, void *param)
{
    RT_UNUSED(irq);
    RT_UNUSED(param);

#ifdef BOARD_AVAOTA_F2_C907
    /* FinSH may start on E907 after the last AMP ping. Leave the FIFO intact. */
    if (amp_read(AMP_SLOT_E907_UART) == AMP_MAGIC_E907_UART)
    {
        rt_hw_uart_release_rx();
        return;
    }
#endif

    /* RT_SERIAL_EVENT_RX_IND makes the framework drain getc() into the FIFO. */
    rt_hw_serial_isr(&serial0, RT_SERIAL_EVENT_RX_IND);
}

static const struct rt_uart_ops uart_ops = {
    uart_configure,
    uart_control,
    uart_putc,
    uart_getc,
    uart_dma_transmit,
};

int rt_hw_uart_hw_init(void)
{
    rt_bool_t full_hw = RT_TRUE;

    if (g_uart_hw_ready)
    {
        return 0;
    }

    if (rt_hw_fdt_load_uart(&g_uart_fdt) != 0)
    {
        /* Fall back to board.h constants if DTB is missing. */
        g_uart_fdt.reg = V861_UART0_BASE;
        g_uart_fdt.irq = V861_UART0_IRQ;
        g_uart_fdt.baud = V861_UART0_BAUD;
        g_uart_fdt.clk_hz = V861_UART0_CLOCK_HZ;
        g_uart_fdt.gate_reg = 0x0200190cU;
        g_uart_fdt.gate_bit = 0;
        g_uart_fdt.reset_reg = 0x0200190cU;
        g_uart_fdt.reset_bit = 16;
        g_uart_fdt.pin_count = 2;
        g_uart_fdt.pin_port[0] = 7;
        g_uart_fdt.pin_num[0] = 9;
        g_uart_fdt.pin_func[0] = 5;
        g_uart_fdt.pin_port[1] = 7;
        g_uart_fdt.pin_num[1] = 10;
        g_uart_fdt.pin_func[1] = 5;
        g_uart_fdt.valid = 0;
        rt_strncpy(g_uart_fdt.compatible, "(fallback)", sizeof(g_uart_fdt.compatible) - 1);
        rt_strncpy(g_uart_fdt.stdout_path, "board.h", sizeof(g_uart_fdt.stdout_path) - 1);
    }

#ifdef BOARD_AVAOTA_F2_C907
    amp_coherent_begin();
    /* UART0 ownership follows the dedicated E907 UART-ready flag, not the
     * E907-online magic: an E907 that never brought its console up (or that
     * closed it before boot handoff) must not make C907 drop its own RX path. */
    if (amp_read(AMP_SLOT_E907_UART) == AMP_MAGIC_E907_UART)
    {
        full_hw = RT_FALSE;
        g_uart_rx_owner = RT_FALSE;
    }
#endif

    v861_uart0_hw_init(&g_uart_fdt, full_hw);
    if (g_uart_rx_owner)
    {
        v861_plic_install_irq((int)g_uart_fdt.irq, v861_uart0_isr, RT_NULL);
    }
    g_uart_hw_ready = RT_TRUE;
    return 0;
}

void rt_hw_uart_release_rx(void)
{
    if (!g_uart_rx_owner)
    {
        return;
    }

    v861_plic_disable_irq((int)g_uart_fdt.irq);
    g_uart_rx_owner = RT_FALSE;
}

int rt_hw_uart_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

    if (rt_device_find("uart0") != RT_NULL)
    {
        return 0;
    }

    rt_hw_uart_hw_init();
    config.baud_rate = g_uart_fdt.baud;
    serial0.ops = &uart_ops;
    serial0.config = config;
    return rt_hw_serial_register(&serial0, "uart0",
                                 RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX, RT_NULL);
}

void rt_hw_uart_print_dt(void)
{
    rt_hw_fdt_print_uart(&g_uart_fdt);
}

#endif /* RT_USING_SERIAL */
