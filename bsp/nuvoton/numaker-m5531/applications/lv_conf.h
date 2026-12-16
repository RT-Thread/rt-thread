/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef LV_CONF_H
#define LV_CONF_H

#include "rtconfig.h"

#define LV_USE_DRAW_GDMA                1
#define LV_USE_NATIVE_HELIUM_ASM        1
#define LV_USE_DRAW_SW_ASM              LV_DRAW_SW_ASM_HELIUM

#ifndef BSP_LCD_BPP
    #define BSP_LCD_BPP                 16
#endif
#ifndef BSP_LCD_WIDTH
    #define BSP_LCD_WIDTH               320
#endif
#ifndef BSP_LCD_HEIGHT
    #define BSP_LCD_HEIGHT              240
#endif

#define LV_COLOR_DEPTH                  BSP_LCD_BPP

#if defined(MLEVK_UC_LCD_DISPLAY_RIGHT)
    #define LV_HOR_RES_MAX              (BSP_LCD_WIDTH / 2)
#else
    #define LV_HOR_RES_MAX              BSP_LCD_WIDTH
#endif

#define LV_VER_RES_MAX                  BSP_LCD_HEIGHT

#define LV_FONT_MONTSERRAT_12           1
#define LV_FONT_MONTSERRAT_16           1

#define CONFIG_LV_MEM_SIZE              (128 * 1024)
#define CONFIG_LV_CACHE_DEF_SIZE        (128 * 1024)

#define LV_USE_DEMO_WIDGETS             1

/* For V9 definitions */
#define LV_USE_SYSMON                   1
#define LV_USE_PERF_MONITOR             1
#define LV_USE_LOG                      0

#if LV_USE_LOG == 1
    #define LV_LOG_LEVEL                LV_LOG_LEVEL_TRACE
#endif

#endif /* LV_CONF_H */
