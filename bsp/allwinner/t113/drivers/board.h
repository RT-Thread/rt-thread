/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-15     embedim      first version
 */

#ifndef __BOARD_H__
#define __BOARD_H__

#include <rtconfig.h>
#include "t113.h"

#include "mmu.h"

extern int __bss_end;
#define HEAP_BEGIN ((void *)&__bss_end)
#define HEAP_END   ((void *)(T113_DRAM_BASE + T113_DRAM_SIZE))

void rt_hw_board_init(void);

#endif /* __BOARD_H__ */
