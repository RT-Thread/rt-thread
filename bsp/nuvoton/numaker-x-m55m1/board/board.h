/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __BOARD_H__
#define __BOARD_H__

#include <rtdef.h>
#include "rtconfig.h"
#include "drv_gpio.h"

#if defined(__ARMCC_VERSION)
    extern int Image$$SRAM_BOUNDARY_START$$Base;
    extern int Image$$SRAM_BOUNDARY_END$$Base;
    extern int Image$$RW_RAM$$ZI$$Limit;
    #define SRAM_START      ((rt_ubase_t)&Image$$SRAM_BOUNDARY_START$$Base)
    #define SRAM_END        ((rt_ubase_t)&Image$$SRAM_BOUNDARY_END$$Base)
    #define HEAP_BEGIN      ((void *)&Image$$RW_RAM$$ZI$$Limit)
#elif defined(__GNUC__)
    extern int __sram_start__;
    extern int __sram_end__;
    extern int __bss_end__;
    #define SRAM_START      ((rt_ubase_t)&__sram_start__)
    #define SRAM_END        ((rt_ubase_t)&__sram_end__)
    #define HEAP_BEGIN      ((void *)&__bss_end__)
#else
    #error "Unsupported toolchain"
#endif

#define HEAP_END            ((void *)SRAM_END)

#if defined(PKG_USING_RAMDISK)
    #define RAMDISK_NAME         "rd0"
    #define MOUNT_POINT_RAMDISK0 "/"
#endif

void rt_hw_board_init(void);
void rt_hw_cpu_reset(void);

#endif /* __BOARD_H__ */
