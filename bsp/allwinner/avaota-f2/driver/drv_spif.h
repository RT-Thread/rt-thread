/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DRV_SPIF_H__
#define DRV_SPIF_H__

#include <rtthread.h>

rt_bool_t rt_hw_spif_faulted(void);

/* SPIF0 controller (0x04F00000) JEDEC RDID + 16-byte READ. */
int rt_hw_spif_probe(void);

#endif
