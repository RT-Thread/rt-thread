/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __BOARD_H__
#define __BOARD_H__

#include <rtthread.h>
#include <interrupt.h>
#include "aic_soc.h"

void rt_hw_serial_init(void);
void aic_pinmux_uart(void);

#endif /* __BOARD_H__ */
