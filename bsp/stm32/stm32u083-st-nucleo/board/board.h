/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __BOARD_H__
#define __BOARD_H__

#include <stm32u0xx_hal.h>

#define STM32_FLASH_START_ADRESS     0x08000000U
#define STM32_FLASH_SIZE             (256U * 1024U)
#define STM32_FLASH_END_ADDRESS      (STM32_FLASH_START_ADRESS + STM32_FLASH_SIZE)

/* Use the contiguous 32 KiB SRAM1. SRAM2 is backup RAM. */
#define STM32_SRAM_SIZE              32U
#define STM32_SRAM_END               (SRAM1_BASE + STM32_SRAM_SIZE * 1024U)

#if defined(__ARMCC_VERSION)
extern int Image$$RW_IRAM1$$ZI$$Limit;
#define HEAP_BEGIN      ((void *)&Image$$RW_IRAM1$$ZI$$Limit)
#elif defined(__ICCARM__)
#pragma section="CSTACK"
#define HEAP_BEGIN      (__segment_end("CSTACK"))
#else
extern int __bss_end;
#define HEAP_BEGIN      ((void *)&__bss_end)
#endif
#define HEAP_END        STM32_SRAM_END

void SystemClock_Config(void);

#endif /* __BOARD_H__ */
