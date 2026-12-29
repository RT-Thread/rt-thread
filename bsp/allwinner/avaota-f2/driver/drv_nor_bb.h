/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DRV_NOR_BB_H__
#define DRV_NOR_BB_H__

#include <stdint.h>

#define AVAOTA_F2_NOR_SIZE 0x01000000U

/* GPIO bit-bang on PC0..PC5 (SyterKit Avaota-F2 SPIF pins). */
int rt_hw_nor_bb_probe(void);
int rt_hw_nor_bb_read(uint32_t addr, uint8_t *buf, uint32_t len);

#endif
