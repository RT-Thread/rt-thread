/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"
#include "drv_lpsram.h"

/* Defines / Macros ----------------------------------------------------------*/
#define LPSRAM_MEMHEAP_NAME     "lpsram"
#ifndef LPSRAM_MEMHEAP_SIZE
#define LPSRAM_MEMHEAP_SIZE     (8 * 1024)
#endif
#ifndef LPSRAM_MEMHEAP_BEGIN
#define LPSRAM_MEMHEAP_BEGIN    (LPSRAM_BASE)
#endif

/* Static Variables ----------------------------------------------------------*/
static struct rt_memheap s_lpmemheap;
static rt_bool_t s_lpmemheap_inited = RT_FALSE;

/* Functions Implementation --------------------------------------------------*/
struct rt_memheap *nu_get_lpmemheap(void)
{
    return s_lpmemheap_inited ? &s_lpmemheap : RT_NULL;
}

int rt_hw_lpsram_init(void)
{
    rt_err_t ret;

    if (s_lpmemheap_inited)
    {
        return RT_EOK;
    }

    ret = rt_memheap_init(&s_lpmemheap, LPSRAM_MEMHEAP_NAME, (void *)LPSRAM_MEMHEAP_BEGIN, LPSRAM_MEMHEAP_SIZE);
    if (ret == RT_EOK)
    {
        s_lpmemheap_inited = RT_TRUE;
    }
    return (int)ret;
}
INIT_BOARD_EXPORT(rt_hw_lpsram_init);
