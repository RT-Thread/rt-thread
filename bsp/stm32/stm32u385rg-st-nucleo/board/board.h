/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __BOARD_H__
#define __BOARD_H__

#include <stm32u3xx.h>
#include <rtthread.h>

#define STM32_FLASH_START_ADRESS  0x08000000UL
#define STM32_FLASH_SIZE          (1024 * 1024)
#define STM32_SRAM_START          0x20000000UL
#define STM32_SRAM_SIZE           (256 * 1024)

extern int __bss_end;
#define HEAP_BEGIN                ((void *)&__bss_end)
#define HEAP_END                  (STM32_SRAM_START + STM32_SRAM_SIZE)

void SystemClock_Config(void);

#endif
