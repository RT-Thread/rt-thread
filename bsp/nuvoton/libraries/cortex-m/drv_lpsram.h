/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __DRV_LPSRAM_H__
#define __DRV_LPSRAM_H__

#include <rtconfig.h>

#if defined(BSP_USING_LPSRAM) && defined(RT_USING_MEMHEAP)
#include <rtthread.h>

struct rt_memheap *nu_get_lpmemheap(void);
int rt_hw_lpsram_init(void);
#endif /* BSP_USING_LPSRAM && RT_USING_MEMHEAP */

#endif /* __DRV_LPSRAM_H__ */
