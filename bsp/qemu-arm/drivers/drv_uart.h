/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __DRV_UART_H__
#define __DRV_UART_H__

int rt_hw_uart_init(void);

#ifdef BSP_USING_UART0
void uart0_rx_isr(void);
#endif

#endif /* __DRV_UART_H__ */
