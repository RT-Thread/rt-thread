/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __BOARD_H__
#define __BOARD_H__

#include <rtthread.h>

#define BOARD_SYSCLK_HZ 25000000UL

#define MPS2_UART0_BASE   0x40004000UL
#define MPS2_UART0_RX_IRQ 0U
#define MPS2_UART0_TX_IRQ 1U

#define NVIC_ISER0 (*(volatile rt_uint32_t *)0xE000E100UL)
#define NVIC_ICER0 (*(volatile rt_uint32_t *)0xE000E180UL)

#define SYSTICK_CTRL (*(volatile rt_uint32_t *)0xE000E010UL)
#define SYSTICK_LOAD (*(volatile rt_uint32_t *)0xE000E014UL)
#define SYSTICK_VAL  (*(volatile rt_uint32_t *)0xE000E018UL)

#define SYSTICK_CTRL_ENABLE    (1UL << 0)
#define SYSTICK_CTRL_TICKINT   (1UL << 1)
#define SYSTICK_CTRL_CLKSOURCE (1UL << 2)

extern char _heap_start[];
extern char _heap_end[];

void rt_hw_board_init(void);

#endif /* __BOARD_H__ */
