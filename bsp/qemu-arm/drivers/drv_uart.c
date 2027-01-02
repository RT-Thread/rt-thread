/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rthw.h>
#include <rtthread.h>
#include <rtdevice.h>
#include "board.h"
#include "drv_uart.h"

#ifdef BSP_USING_UART0
#if !defined(RT_USING_SERIAL_V1)
#error "bsp/qemu-arm CMSDK UART0 driver requires RT_USING_SERIAL_V1"
#endif

#define CMSDK_UART_DATA   (*(volatile rt_uint32_t *)(QEMU_ARM_UART0_BASE + 0x00UL))
#define CMSDK_UART_STATE  (*(volatile rt_uint32_t *)(QEMU_ARM_UART0_BASE + 0x04UL))
#define CMSDK_UART_CTRL   (*(volatile rt_uint32_t *)(QEMU_ARM_UART0_BASE + 0x08UL))
#define CMSDK_UART_INTSTS (*(volatile rt_uint32_t *)(QEMU_ARM_UART0_BASE + 0x0CUL))
#define CMSDK_UART_BAUD   (*(volatile rt_uint32_t *)(QEMU_ARM_UART0_BASE + 0x10UL))

#define CMSDK_UART_STATE_TXFULL (1UL << 0)
#define CMSDK_UART_STATE_RXFULL (1UL << 1)

#define CMSDK_UART_CTRL_TXEN    (1UL << 0)
#define CMSDK_UART_CTRL_RXEN    (1UL << 1)
#define CMSDK_UART_CTRL_RXINTEN (1UL << 3)

#define CMSDK_UART_INT_RX (1UL << 1)

static struct rt_serial_device uart0_serial;

#if !defined(ARCH_ARM_CORTEX_R52)
#define QEMU_ARM_NVIC_ISER(n) (*(volatile rt_uint32_t *)(0xE000E100UL + ((n) * 4UL)))
#define QEMU_ARM_NVIC_ICER(n) (*(volatile rt_uint32_t *)(0xE000E180UL + ((n) * 4UL)))
#endif

static rt_err_t cmsdk_uart_configure(struct rt_serial_device *serial,
                                     struct serial_configure *cfg)
{
    rt_uint32_t bauddiv;
    rt_uint32_t rx_int;

    RT_ASSERT(serial != RT_NULL);
    RT_ASSERT(cfg != RT_NULL);

    bauddiv = QEMU_ARM_SYSCLK_HZ / cfg->baud_rate;
    if (bauddiv < 16U)
    {
        bauddiv = 16U;
    }

    rx_int = CMSDK_UART_CTRL & CMSDK_UART_CTRL_RXINTEN;
    CMSDK_UART_CTRL = 0;
    CMSDK_UART_BAUD = bauddiv;
    CMSDK_UART_INTSTS = 0x0FU;
    CMSDK_UART_CTRL = CMSDK_UART_CTRL_TXEN | CMSDK_UART_CTRL_RXEN | rx_int;

    return RT_EOK;
}

static void cmsdk_uart_irq_enable(rt_bool_t enable)
{
#if defined(ARCH_ARM_CORTEX_R52)
    if (enable)
    {
        rt_hw_interrupt_umask(QEMU_ARM_UART0_RX_IRQn);
        rt_hw_interrupt_umask(QEMU_ARM_UART0_RX_IRQn_ALT);
    }
    else
    {
        rt_hw_interrupt_mask(QEMU_ARM_UART0_RX_IRQn);
        rt_hw_interrupt_mask(QEMU_ARM_UART0_RX_IRQn_ALT);
    }
#else
    if (enable)
    {
        QEMU_ARM_NVIC_ISER(QEMU_ARM_UART0_RX_IRQn >> 5) = (1UL << (QEMU_ARM_UART0_RX_IRQn & 0x1FU));
        if (QEMU_ARM_UART0_RX_IRQn_ALT != QEMU_ARM_UART0_RX_IRQn)
        {
            QEMU_ARM_NVIC_ISER(QEMU_ARM_UART0_RX_IRQn_ALT >> 5) = (1UL << (QEMU_ARM_UART0_RX_IRQn_ALT & 0x1FU));
        }
    }
    else
    {
        QEMU_ARM_NVIC_ICER(QEMU_ARM_UART0_RX_IRQn >> 5) = (1UL << (QEMU_ARM_UART0_RX_IRQn & 0x1FU));
        if (QEMU_ARM_UART0_RX_IRQn_ALT != QEMU_ARM_UART0_RX_IRQn)
        {
            QEMU_ARM_NVIC_ICER(QEMU_ARM_UART0_RX_IRQn_ALT >> 5) = (1UL << (QEMU_ARM_UART0_RX_IRQn_ALT & 0x1FU));
        }
    }
#endif
}

static rt_err_t cmsdk_uart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    RT_ASSERT(serial != RT_NULL);
    RT_UNUSED(arg);

    switch (cmd)
    {
    case RT_DEVICE_CTRL_CLR_INT:
        CMSDK_UART_CTRL &= ~CMSDK_UART_CTRL_RXINTEN;
        cmsdk_uart_irq_enable(RT_FALSE);
        break;

    case RT_DEVICE_CTRL_SET_INT:
        CMSDK_UART_CTRL |= CMSDK_UART_CTRL_RXINTEN;
        cmsdk_uart_irq_enable(RT_TRUE);
        break;

    default:
        break;
    }

    return RT_EOK;
}

static int cmsdk_uart_putc(struct rt_serial_device *serial, char c)
{
    RT_UNUSED(serial);

    while (CMSDK_UART_STATE & CMSDK_UART_STATE_TXFULL)
    {
    }
    CMSDK_UART_DATA = (rt_uint32_t)(rt_uint8_t)c;
    return 1;
}

static int cmsdk_uart_getc(struct rt_serial_device *serial)
{
    RT_UNUSED(serial);

    if (CMSDK_UART_STATE & CMSDK_UART_STATE_RXFULL)
    {
        return (int)(CMSDK_UART_DATA & 0xFFU);
    }
    return -1;
}

void uart0_rx_isr(void)
{
    rt_interrupt_enter();

    if (CMSDK_UART_INTSTS & CMSDK_UART_INT_RX)
    {
        CMSDK_UART_INTSTS = CMSDK_UART_INT_RX;
        rt_hw_serial_isr(&uart0_serial, RT_SERIAL_EVENT_RX_IND);
    }

    rt_interrupt_leave();
}

#if !defined(ARCH_ARM_CORTEX_R52)
void UART0_RX_IRQHandler(void)
{
    uart0_rx_isr();
}
#endif

static const struct rt_uart_ops cmsdk_uart_ops = {
    .configure = cmsdk_uart_configure,
    .control = cmsdk_uart_control,
    .putc = cmsdk_uart_putc,
    .getc = cmsdk_uart_getc,
    .dma_transmit = RT_NULL,
};

int rt_hw_uart_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

    uart0_serial.ops = &cmsdk_uart_ops;
    uart0_serial.config = config;

    return rt_hw_serial_register(&uart0_serial,
                                 "uart0",
                                 RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX,
                                 RT_NULL);
}

#endif /* BSP_USING_UART0 */
