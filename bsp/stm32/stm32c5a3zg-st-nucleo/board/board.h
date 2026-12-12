/*
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef BOARD_H
#define BOARD_H

#include <rtthread.h>
#include <stm32c5xx.h>

#if defined(BSP_USING_UART2) && defined(RT_USING_SERIAL_V2)
int rt_hw_usart_init(void);
#endif

#endif
