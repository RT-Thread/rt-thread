/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __BOARD_H__
#define __BOARD_H__

#include <rtthread.h>

#if defined(BSP_QEMU_MPS2_AN505)
#define QEMU_ARM_SYSCLK_HZ     (20000000UL)
#define QEMU_ARM_UART0_BASE    (0x50200000UL)
#define QEMU_ARM_UART0_RX_IRQn (33U)
#elif defined(BSP_QEMU_MPS3_AN547) || defined(BSP_QEMU_MPS3_AN547_M85)
#define QEMU_ARM_SYSCLK_HZ     (25000000UL)
#define QEMU_ARM_UART0_BASE    (0x49303000UL)
#define QEMU_ARM_UART0_RX_IRQn (34U)
#else
#error "Unsupported QEMU ARM machine selection"
#endif

extern int _end;
extern int _heap_end;
#define HEAP_BEGIN ((void *)&_end)
#define HEAP_END   ((void *)&_heap_end)

void rt_hw_board_init(void);

#endif /* __BOARD_H__ */
