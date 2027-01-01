/*
 * Copyright (c) 2021-2024 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2022-06-02     supperthomas first version
 * 2024-12-08     wumingzi     support rt_hw_us_delay
 */

#include <rtthread.h>
#include "rttypes.h"
#include "hal/systimer_hal.h"
#include "hal/systimer_ll.h"
#include "esp_private/panic_internal.h"
#include "esp_private/systimer.h"
#include "esp_private/periph_ctrl.h"
#include "esp_intr_alloc.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "driver/gptimer.h"
#include "esp_rom_sys.h"

/* CI pulls RT-Thread-packages/esp-idf rtt-dev, where OS-tick IDs live only as SYSTIMER_LL_*.
 * IDF v6.1 / package PR #18 reintroduces the non-LL names in esp_private/systimer.h. */
#ifndef SYSTIMER_COUNTER_OS_TICK
#define SYSTIMER_COUNTER_OS_TICK SYSTIMER_LL_COUNTER_OS_TICK
#endif
#ifndef SYSTIMER_ALARM_OS_TICK_CORE0
#define SYSTIMER_ALARM_OS_TICK_CORE0 SYSTIMER_LL_ALARM_OS_TICK_CORE0
#endif

#if defined(SOC_ESP32_C3) && defined(RT_USING_CLOCK_TIME) && !defined(RT_USING_RISCV_NEW_COMMON)
#include <riscv_timer.h>

/* The legacy C3 port uses the ESP system timer as its clock-time source. */
rt_uint32_t riscv_timer_get_frequency(void)
{
    return 1000000;
}

rt_uint64_t riscv_timer_rdtime(void)
{
    return esp_timer_get_time();
}
#endif

static systimer_hal_context_t systimer_hal;
IRAM_ATTR void rt_SysTickIsrHandler(void *arg)
{
    systimer_ll_clear_alarm_int(systimer_hal.dev, SYSTIMER_ALARM_OS_TICK_CORE0);
    rt_interrupt_enter();
    rt_tick_increase();
    rt_interrupt_leave();
}

void rt_hw_systick_init(void)
{
    /* The C5 names the systimer interrupt without the C6 _EDGE_ alias, and
     * periph_module_enable() does not bring the bus clock up there, so take the
     * RCC lock the way esp_timer_impl_systimer.c does. */
#ifdef SOC_ESP32_C5
    esp_intr_alloc(ETS_SYSTIMER_TARGET0_INTR_SOURCE, ESP_INTR_FLAG_IRAM | ESP_INTR_FLAG_LEVEL1, rt_SysTickIsrHandler, &systimer_hal, NULL);
    PERIPH_RCC_ACQUIRE_ATOMIC(PERIPH_SYSTIMER_MODULE, ref_count)
    {
        if (ref_count == 0)
        {
            systimer_ll_enable_bus_clock(true);
        }
    }
#else
    esp_intr_alloc(ETS_SYSTIMER_TARGET0_EDGE_INTR_SOURCE, ESP_INTR_FLAG_IRAM | ESP_INTR_FLAG_LEVEL1, rt_SysTickIsrHandler, &systimer_hal, NULL);
    periph_module_enable(PERIPH_SYSTIMER_MODULE);
#endif
    systimer_hal_init(&systimer_hal);
    systimer_hal_tick_rate_ops_t ops = {
        .ticks_to_us = systimer_ticks_to_us,
        .us_to_ticks = systimer_us_to_ticks,
    };
    systimer_hal_set_tick_rate_ops(&systimer_hal, &ops);
    systimer_ll_set_counter_value(systimer_hal.dev, SYSTIMER_COUNTER_OS_TICK, 0);
    systimer_ll_apply_counter_value(systimer_hal.dev, SYSTIMER_COUNTER_OS_TICK);
    systimer_hal_connect_alarm_counter(&systimer_hal, SYSTIMER_ALARM_OS_TICK_CORE0, SYSTIMER_COUNTER_OS_TICK);
    systimer_hal_set_alarm_period(&systimer_hal, SYSTIMER_ALARM_OS_TICK_CORE0, 1000000UL / RT_TICK_PER_SECOND);
    systimer_hal_select_alarm_mode(&systimer_hal, SYSTIMER_ALARM_OS_TICK_CORE0, SYSTIMER_ALARM_MODE_PERIOD);
    systimer_hal_counter_can_stall_by_cpu(&systimer_hal, 1, 0, true);
    systimer_hal_enable_alarm_int(&systimer_hal, SYSTIMER_ALARM_OS_TICK_CORE0);
    systimer_hal_enable_counter(&systimer_hal, SYSTIMER_COUNTER_OS_TICK);
}

#ifdef SOC_ESP32_C6
#include "riscv/csr.h"

static void c6_reserve_broken_intr(void)
{
    /* CPU lines 3 and 4 do not latch an enable on this chip. Reserve them
     * before esp_intr_alloc so the chosen line, its non-IRAM mask and the
     * matrix route are written together. Copying the handler afterwards
     * leaves non_iram_int_mask on the old line. */
    ESP_ERROR_CHECK(esp_intr_reserve(3, 0));
    ESP_ERROR_CHECK(esp_intr_reserve(4, 0));
}
#endif

void rt_hw_board_init(void)
{
#ifdef SOC_ESP32_C6
    RV_WRITE_CSR(mideleg, 0);
    c6_reserve_broken_intr();
#endif
    rt_hw_systick_init();
    /* Board underlying hardware initialization */
#ifdef RT_USING_COMPONENTS_INIT
    rt_components_board_init();
#endif
#if defined(RT_USING_CONSOLE) && defined(RT_USING_DEVICE)
#if defined(BSP_USING_UART)
    /* Prefer the UART console when it is built in.  This is also where the
     * ESP-IDF bootloader/early logs go, so the whole boot ends up on one port. */
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
#elif defined(BSP_USING_USB_SERIAL_JTAG)
    /* Boards without a UART bridge only expose the USB-Serial-JTAG port. */
    rt_console_set_device("usb_jtag");
#endif
#endif
}

#if defined(SOC_ESP32_C6) || defined(SOC_ESP32_C5)
#include "esp_rom_sys.h"

void rt_hw_us_delay(rt_uint32_t us)
{
    esp_rom_delay_us(us);
}
#else
static gptimer_handle_t gptimer_hw_us = NULL;

static int delay_us_init(void)
{
    gptimer_config_t timer_config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1 * 1000 * 1000, /* 1MHz, 1 tick = 1us*/
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &gptimer_hw_us));
    ESP_ERROR_CHECK(gptimer_enable(gptimer_hw_us));
    return RT_EOK;
}
INIT_DEVICE_EXPORT(delay_us_init);

void rt_hw_us_delay(rt_uint32_t us)
{
    uint64_t count = 0;

    /* delay_us_init() runs at INIT_DEVICE_EXPORT, which is later than some
     * users (soft I2C bit-banging initialises at board level).  Fall back to
     * the ROM busy loop until the timer exists. */
    if (gptimer_hw_us == NULL)
    {
        esp_rom_delay_us(us);
        return;
    }

    ESP_ERROR_CHECK(gptimer_start(gptimer_hw_us));
    ESP_ERROR_CHECK(gptimer_set_raw_count(gptimer_hw_us, 0));
    /* Retrieve the timestamp at anytime*/
    while (count < (uint64_t)us)
    {
        ESP_ERROR_CHECK(gptimer_get_raw_count(gptimer_hw_us, &count));
    }
    ESP_ERROR_CHECK(gptimer_stop(gptimer_hw_us));
}
#endif
