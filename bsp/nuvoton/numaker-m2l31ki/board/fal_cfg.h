/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef _FAL_CFG_H_
#define _FAL_CFG_H_

#include <rtconfig.h>
#include "NuMicro.h"
#if defined(BSP_USING_RMC)
#include "drv_rmc.h"
#endif

/* ===================== Flash device Configuration ========================= */
#if defined(FAL_PART_HAS_TABLE_CFG)

/* ---------------- RMC ---------------- */
#if defined(BSP_USING_RMC)
#define IFDEF_BOARD_USING_RMC &g_falRMC_AP, &g_falRMC_LD,
#define FAL_PART_RMC                                                    \
    { FAL_PART_MAGIC_WORD, "LDROM", "RMC_LD", 0x0, RMC_LDROM_SIZE, 0 }, \
        { FAL_PART_MAGIC_WORD, "APROM", "RMC_AP", 0x0, RMC_APROM_SIZE, 0 },
#else
#define IFDEF_BOARD_USING_RMC
#define FAL_PART_RMC
#endif

/* ---------------- QSPI ---------------- */
#if defined(BOARD_USING_QSPI_FLASH) && defined(FAL_USING_SFUD_PORT)
extern struct fal_flash_dev nor_flash0;
#define IFDEF_BOARD_USING_QSPI &nor_flash0,
#define FAL_PART_QSPI \
    { FAL_PART_MAGIC_WORD, "sf", FAL_USING_NOR_FLASH_DEV_NAME, 0, (2 * 1024 * 1024), 0 },
#else
#define IFDEF_BOARD_USING_QSPI
#define FAL_PART_QSPI
#endif

/* ---------------- Device Table ---------------- */
#if defined(BSP_USING_RMC) || (defined(BOARD_USING_QSPI_FLASH) && defined(FAL_USING_SFUD_PORT))
#define FAL_FLASH_DEV_TABLE        \
    {                              \
        IFDEF_BOARD_USING_RMC      \
            IFDEF_BOARD_USING_QSPI \
    }
#else
#define FAL_FLASH_DEV_TABLE \
    {                       \
    }
#endif

/* ---------------- Partition Table ---------------- */
#if defined(BSP_USING_RMC) || (defined(BOARD_USING_QSPI_FLASH) && defined(FAL_USING_SFUD_PORT))
#define FAL_PART_TABLE    \
    {                     \
        FAL_PART_RMC      \
            FAL_PART_QSPI \
    }
#else
#define FAL_PART_TABLE \
    {                  \
    }
#endif

#else /* !FAL_PART_HAS_TABLE_CFG */

#define FAL_FLASH_DEV_TABLE \
    {                       \
    }
#define FAL_PART_TABLE \
    {                  \
    }

#endif /* FAL_PART_HAS_TABLE_CFG */

#endif /* _FAL_CFG_H_ */
