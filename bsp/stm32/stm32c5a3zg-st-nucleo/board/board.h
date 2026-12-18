/*
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef BOARD_H
#define BOARD_H

#include <rtthread.h>
#include <stm32c5xx.h>

#if defined(BSP_USING_UART2) && defined(RT_USING_SERIAL_V2)
rt_err_t stm32_uart2_msp_init(void);
void stm32_uart2_msp_deinit(void);
#endif

#endif
