/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "rtconfig.h"

#if defined(BSP_USING_CUSTOM_LOADER)

#include <rtdef.h>
#include "NuMicro.h"

#ifndef __CUSTOM_LOADER_INFO_ATTRIBUTE
    #define __CUSTOM_LOADER_INFO_ATTRIBUTE  __attribute__((used, section("CLINFO")))
#endif

/* Use an unsigned integer number as version number. */
#define DEF_FW_VER_NUM         0x20240328UL
#define DEF_MAGIC_NUM          0xA5A5A5A5UL
#define NU_FMC_APROM_BANK_SIZE (FMC_APROM_SIZE / 2UL)

typedef struct
{
    rt_uint32_t magic_num1;
    rt_uint32_t fw_ver;
    rt_uint32_t reserved;
    rt_uint32_t magic_num2;
} custom_loader_info_t;

static const custom_loader_info_t s_cl_info __CUSTOM_LOADER_INFO_ATTRIBUTE =
{
    .magic_num1 = DEF_MAGIC_NUM,
    .fw_ver     = DEF_FW_VER_NUM,
    .reserved   = sizeof(custom_loader_info_t),
    .magic_num2 = ~DEF_MAGIC_NUM,
};

static rt_uint32_t custom_loader_get_cur_bank(void)
{
    return (FMC->ISPSTS & FMC_ISPSTS_FBS_Msk) >> FMC_ISPSTS_FBS_Pos;
}

static rt_uint32_t custom_loader_swapbank(void)
{
    rt_uint32_t cur_bank = custom_loader_get_cur_bank();
    rt_uint32_t next_bank = (~cur_bank) & 0x1UL;

    FMC_ENABLE_ISP();
    if (FMC_RemapBank(next_bank) != 0)
    {
        FMC_DISABLE_ISP();
        return cur_bank;
    }
    FMC_DISABLE_ISP();

    return custom_loader_get_cur_bank();
}

rt_uint32_t custom_loader_exec_last(void)
{
    rt_uint32_t cur_bank = custom_loader_get_cur_bank();
    rt_ubase_t info_addr = (rt_ubase_t)&s_cl_info;

    if (info_addr < NU_FMC_APROM_BANK_SIZE)
    {
        const custom_loader_info_t *bank1_info = (const custom_loader_info_t *)(info_addr + NU_FMC_APROM_BANK_SIZE);

        if ((bank1_info->magic_num1 == s_cl_info.magic_num1) &&
            (bank1_info->magic_num2 == s_cl_info.magic_num2) &&
            (bank1_info->fw_ver > s_cl_info.fw_ver))
        {
            /* Swap to Bank #1 */
            cur_bank = custom_loader_swapbank();
        }
    }

    return cur_bank;
}

const void *custom_loader_get_info(void)
{
    return (const void *)&s_cl_info;
}

#endif
