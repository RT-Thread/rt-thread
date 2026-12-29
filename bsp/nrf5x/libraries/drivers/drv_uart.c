/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2020-04-28     xckhmf       Modify for <nrfx>
 * 2021-06-26     supperthomas fix rt_hw_uart_init
 * 2026-12-25     flespark     fix TX/RX deadlock and INT_RX/config concurrency
 */
#include <rtdevice.h>
#include <nrfx_uart.h>
#include <soc/nrfx_coredep.h>
#include "drv_uart.h"

#ifdef BSP_USING_UART

/* One 9600-baud frame takes at most 1.15 ms. Allow for clock skew and
 * keep the wait finite even when the system tick is masked.
 */
#define UART_TX_POLL_LIMIT 2000U

typedef enum
{
    UART_RX_IDLE = 0,
    UART_RX_POLL,
    UART_RX_ACTIVE,
    UART_RX_STOPPING
} drv_uart_rx_state_t;

typedef struct
{
    struct rt_serial_device *serial;
    nrfx_uart_t uart;
    uint8_t rx_byte;
    uint16_t rx_length;
    rt_bool_t enabled;
    rt_bool_t rx_int_enabled;
    drv_uart_rx_state_t rx_state;
    const uint8_t * volatile tx_data;
    uint32_t rx_pin;
    uint32_t tx_pin;
    nrfx_uart_event_handler_t event_handler;
} drv_uart_cfg_t;

#ifdef BSP_USING_UART0
static struct rt_serial_device _serial_0;
static void uart0_event_hander(nrfx_uart_event_t const *p_event,void *p_context);
drv_uart_cfg_t m_uart0_cfg = {
    .uart = NRFX_UART_INSTANCE(0),
    .rx_byte = 0,
    .rx_length = 0,
    .rx_pin = BSP_UART0_RX_PIN,
    .tx_pin = BSP_UART0_TX_PIN,
    .event_handler = uart0_event_hander
};
#endif  /* BSP_USING_UART0 */

#ifdef BSP_USING_UART1
    #error <nrfx_uart> not support UART1. Use UART0 instead.
#endif  /* BSP_USING_UART1 */

/* Clear stale RX events and hardware FIFO bytes before starting RX. */
static void _uart_rx_flush_events(drv_uart_cfg_t *instance)
{
    rt_uint32_t i;

    for (i = 0; i < 8U && nrf_uart_event_check(instance->uart.p_reg, NRF_UART_EVENT_RXDRDY); i++)
    {
        nrf_uart_event_clear(instance->uart.p_reg, NRF_UART_EVENT_RXDRDY);
        (void)nrf_uart_rxd_get(instance->uart.p_reg);
    }
    nrf_uart_event_clear(instance->uart.p_reg, NRF_UART_EVENT_RXDRDY);
    nrf_uart_event_clear(instance->uart.p_reg, NRF_UART_EVENT_ERROR);
    (void)nrf_uart_errorsrc_get_and_clear(instance->uart.p_reg);
}

static rt_err_t _uart_rx_start_locked(drv_uart_cfg_t *instance, rt_bool_t flush)
{
    if (flush)
    {
        _uart_rx_flush_events(instance);
    }

    if (nrfx_uart_rx(&instance->uart, &instance->rx_byte, 1) != NRFX_SUCCESS)
    {
        return -RT_ERROR;
    }

    instance->rx_state = UART_RX_ACTIVE;
    return RT_EOK;
}

#ifdef BSP_USING_UART0
static void uart0_event_hander(nrfx_uart_event_t const *p_event,void *p_context)
{
    if (p_event->type == NRFX_UART_EVT_RX_DONE || p_event->type == NRFX_UART_EVT_ERROR)
    {
        rt_base_t level = rt_hw_interrupt_disable();
        rt_bool_t rx_int_enabled = m_uart0_cfg.rx_int_enabled;
        rt_bool_t stopping = (m_uart0_cfg.rx_state == UART_RX_STOPPING);
        rt_bool_t indicate = RT_FALSE;

        m_uart0_cfg.rx_state = UART_RX_IDLE;
        if (rx_int_enabled && m_uart0_cfg.enabled)
        {
            /* nrfx stops RX on completion, overrun, and RXTO. Rearm before the
             * indication, which may itself write to the console.
             */
            _uart_rx_start_locked(&m_uart0_cfg, stopping);
            if (!stopping && p_event->type == NRFX_UART_EVT_RX_DONE && p_event->data.rxtx.bytes == 1)
            {
                m_uart0_cfg.rx_length = 1;
                indicate = RT_TRUE;
            }
        }
        rt_hw_interrupt_enable(level);

        if (indicate)
        {
            rt_hw_serial_isr(m_uart0_cfg.serial, RT_SERIAL_EVENT_RX_IND);
        }
    }
    else if (p_event->type == NRFX_UART_EVT_TX_DONE)
    {
        nrf_uart_task_trigger(m_uart0_cfg.uart.p_reg, NRF_UART_TASK_STOPTX);
        m_uart0_cfg.tx_data = RT_NULL;
    }
}
#endif  /* BSP_USING_UART0 */

static void _uart_fill_config(const drv_uart_cfg_t *instance,
                              const struct serial_configure *cfg,
                              nrfx_uart_config_t *config)
{
    nrfx_uart_config_t defaults = NRFX_UART_DEFAULT_CONFIG(NRF_UART_PSEL_DISCONNECTED,
                                                           NRF_UART_PSEL_DISCONNECTED);

    *config = defaults;

    switch (cfg->baud_rate)
    {
    case 115200:
        config->baudrate = NRF_UART_BAUDRATE_115200;
        break;

    case 9600:
        config->baudrate = NRF_UART_BAUDRATE_9600;
        break;

    default:
        config->baudrate = NRF_UART_BAUDRATE_115200;
        break;
    }

    if (cfg->parity == PARITY_NONE)
    {
        config->hal_cfg.parity = NRF_UART_PARITY_EXCLUDED;
    }
    else
    {
        config->hal_cfg.parity = NRF_UART_PARITY_INCLUDED;
    }

    config->hal_cfg.hwfc = NRF_UART_HWFC_DISABLED;
    config->pselrxd = instance->rx_pin;
    config->pseltxd = instance->tx_pin;
}

/* Serialize teardown and reconfiguration with submission of a byte. */
static rt_err_t _uart_apply_config_locked(drv_uart_cfg_t *instance, const nrfx_uart_config_t *config)
{
    rt_err_t result = RT_EOK;

    if (instance->tx_data != RT_NULL)
    {
        return -RT_EBUSY;
    }

    if (instance->enabled)
    {
        instance->enabled = RT_FALSE;
        instance->rx_state = UART_RX_IDLE;
        instance->rx_length = 0;
        nrfx_uart_uninit(&instance->uart);
    }

    if (config != RT_NULL)
    {
        if (nrfx_uart_init(&instance->uart, config, instance->event_handler) != NRFX_SUCCESS)
        {
            result = -RT_ERROR;
        }
        else
        {
            _uart_rx_flush_events(instance);
            if (instance->rx_int_enabled)
            {
                if (_uart_rx_start_locked(instance, RT_FALSE) != RT_EOK)
                {
                    nrfx_uart_uninit(&instance->uart);
                    result = -RT_ERROR;
                }
                else
                {
                    instance->enabled = RT_TRUE;
                }
            }
            else
            {
                nrf_uart_task_trigger(instance->uart.p_reg, NRF_UART_TASK_STARTRX);
                instance->rx_state = UART_RX_POLL;
                instance->enabled = RT_TRUE;
            }
        }
    }
    return result;
}

static rt_err_t _uart_cfg(struct rt_serial_device *serial, struct serial_configure *cfg)
{
    nrfx_uart_config_t config;
    drv_uart_cfg_t *instance = RT_NULL;
    rt_base_t level;
    rt_err_t result;

    RT_ASSERT(serial != RT_NULL);
    RT_ASSERT(cfg != RT_NULL);

    if (serial->parent.user_data == RT_NULL)
    {
        return -RT_ERROR;
    }
    instance = (drv_uart_cfg_t *)serial->parent.user_data;

    level = rt_hw_interrupt_disable();
    _uart_fill_config(instance, cfg, &config);
    result = _uart_apply_config_locked(instance, &config);
    rt_hw_interrupt_enable(level);
    return result;
}

static rt_err_t _uart_ctrl(struct rt_serial_device *serial, int cmd, void *arg)
{
    drv_uart_cfg_t *instance = NULL;
    RT_ASSERT(serial != RT_NULL);

    if (serial->parent.user_data == RT_NULL)
    {
        return -RT_ERROR;
    }
    instance = (drv_uart_cfg_t*)serial->parent.user_data;

    switch (cmd)
    {
        /* disable interrupt */
    case RT_DEVICE_CTRL_CLR_INT:
        if ((rt_ubase_t)arg & RT_DEVICE_FLAG_INT_RX)
        {
            rt_base_t level = rt_hw_interrupt_disable();

            instance->rx_int_enabled = RT_FALSE;
            instance->rx_length = 0;
            if (instance->enabled && instance->rx_state == UART_RX_ACTIVE)
            {
                instance->rx_state = UART_RX_STOPPING;
                nrfx_uart_rx_abort(&instance->uart);
            }
            rt_hw_interrupt_enable(level);
        }
        break;

        /* enable interrupt */
    case RT_DEVICE_CTRL_SET_INT:
        if ((rt_ubase_t)arg & RT_DEVICE_FLAG_INT_RX)
        {
            rt_base_t level = rt_hw_interrupt_disable();
            rt_err_t result = RT_EOK;

            if (instance->enabled && (instance->rx_state == UART_RX_IDLE || instance->rx_state == UART_RX_POLL))
            {
                result = _uart_rx_start_locked(instance, RT_TRUE);
            }
            if (result == RT_EOK)
            {
                instance->rx_int_enabled = RT_TRUE;
            }
            rt_hw_interrupt_enable(level);
            return result;
        }
        break;

    case RT_DEVICE_CTRL_CLOSE:
    {
        rt_base_t level = rt_hw_interrupt_disable();

        instance->rx_int_enabled = RT_FALSE;
        instance->rx_length = 0;
        if (instance->enabled)
        {
            if (instance->rx_state == UART_RX_ACTIVE)
            {
                instance->rx_state = UART_RX_STOPPING;
                nrfx_uart_rx_abort(&instance->uart);
            }
            else if (instance->rx_state == UART_RX_POLL)
            {
                nrf_uart_task_trigger(instance->uart.p_reg, NRF_UART_TASK_STOPRX);
                instance->rx_state = UART_RX_IDLE;
            }
        }
        rt_hw_interrupt_enable(level);
        break;
    }

    case RT_DEVICE_CTRL_CUSTOM:
    {
        rt_base_t level = rt_hw_interrupt_disable();
        struct serial_configure cfg = serial->config;
        nrfx_uart_config_t config;
        rt_err_t result;

        if ((rt_ubase_t)arg == UART_CONFIG_BAUD_RATE_9600)
        {
            cfg.baud_rate = 9600;
        }
        else if ((rt_ubase_t)arg == UART_CONFIG_BAUD_RATE_115200)
        {
            cfg.baud_rate = 115200;
        }

        _uart_fill_config(instance, &cfg, &config);
        result = _uart_apply_config_locked(instance, &config);
        if (result == RT_EOK)
        {
            serial->config.baud_rate = cfg.baud_rate;
        }
        rt_hw_interrupt_enable(level);
        return result;
    }

    case RT_DEVICE_CTRL_PIN:
    case RT_DEVICE_WAKEUP:
        return _uart_cfg(serial, &serial->config);

    case RT_DEVICE_POWERSAVE:
    {
        rt_base_t level = rt_hw_interrupt_disable();
        rt_err_t result = _uart_apply_config_locked(instance, RT_NULL);
        rt_hw_interrupt_enable(level);
        return result;
    }

    default:
        return -RT_ERROR;
    }

    return RT_EOK;
}

rt_weak int uart_putc_hook(rt_uint8_t *ch)
{
    return -1;
}

/* Called with interrupts masked. Recheck the event before releasing a
 * completed byte through nrfx, which calls TX_DONE synchronously.
 */
static rt_bool_t _uart_tx_complete(drv_uart_cfg_t *instance)
{
    if (!nrf_uart_event_check(instance->uart.p_reg, NRF_UART_EVENT_TXDRDY))
    {
        return RT_FALSE;
    }
    nrf_uart_event_clear(instance->uart.p_reg, NRF_UART_EVENT_TXDRDY);
    nrfx_uart_tx_abort(&instance->uart);
    return RT_TRUE;
}

/* A nested writer or a masked console cannot rely on the UART IRQ. */
static void _uart_tx_poll(drv_uart_cfg_t *instance)
{
    rt_base_t level;

    if (!nrf_uart_event_check(instance->uart.p_reg, NRF_UART_EVENT_TXDRDY))
    {
        nrfx_coredep_delay_us(1);
        return;
    }

    level = rt_hw_interrupt_disable();
    if (instance->tx_data != RT_NULL)
    {
        _uart_tx_complete(instance);
    }
    rt_hw_interrupt_enable(level);
}

static int _uart_putc(struct rt_serial_device *serial, char c)
{
    drv_uart_cfg_t *instance;
    const uint8_t *data = (const uint8_t *)&c;
    rt_uint32_t retries;
    rt_base_t level;
    int result = 1;

    RT_ASSERT(serial != RT_NULL);
    instance = (drv_uart_cfg_t *)serial->parent.user_data;
    if (instance == RT_NULL)
    {
        return -1;
    }

    /* Wait outside the critical section so RX can still run. */
    for (retries = UART_TX_POLL_LIMIT; retries; retries--)
    {
        if (instance->tx_data != RT_NULL)
        {
            _uart_tx_poll(instance);
            continue;
        }

        level = rt_hw_interrupt_disable();
        if (instance->tx_data == RT_NULL)
        {
            if (!instance->enabled || nrfx_uart_tx(&instance->uart, data, 1) != NRFX_SUCCESS)
            {
                rt_hw_interrupt_enable(level);
                return -1;
            }
            instance->tx_data = data;
            rt_hw_interrupt_enable(level);
            break;
        }
        rt_hw_interrupt_enable(level);
    }
    if (!retries)
    {
        return -1;
    }

    uart_putc_hook((rt_uint8_t *)&c);

    /* The buffer address identifies this byte across preemption. Never
     * time out a later writer's transfer when this writer resumes.
     */
    for (retries = UART_TX_POLL_LIMIT; retries; retries--)
    {
        if (instance->tx_data != data)
        {
            return 1;
        }
        _uart_tx_poll(instance);
    }

    level = rt_hw_interrupt_disable();
    /* TXDRDY may have arrived during the last delay. */
    if (instance->tx_data == data && !_uart_tx_complete(instance))
    {
        nrfx_uart_tx_abort(&instance->uart);
        result = -1;
    }
    rt_hw_interrupt_enable(level);
    return result;
}

rt_weak int uart_getc_hook(rt_uint8_t *ch)
{
    return -1;
};

static int _uart_getc(struct rt_serial_device *serial)
{
    int ch = -1;
    drv_uart_cfg_t *instance;
    rt_base_t level;

    RT_ASSERT(serial != RT_NULL);

    instance = (drv_uart_cfg_t *)serial->parent.user_data;
    if (instance != RT_NULL)
    {
        level = rt_hw_interrupt_disable();
        if (instance->rx_length)
        {
            ch = instance->rx_byte;
            instance->rx_length--;
        }
        else if (instance->enabled && !instance->rx_int_enabled && instance->rx_state == UART_RX_POLL)
        {
            if (nrf_uart_event_check(instance->uart.p_reg, NRF_UART_EVENT_ERROR))
            {
                nrf_uart_event_clear(instance->uart.p_reg, NRF_UART_EVENT_ERROR);
                (void)nrf_uart_errorsrc_get_and_clear(instance->uart.p_reg);
            }
            if (nrf_uart_event_check(instance->uart.p_reg, NRF_UART_EVENT_RXDRDY))
            {
                nrf_uart_event_clear(instance->uart.p_reg, NRF_UART_EVENT_RXDRDY);
                ch = nrf_uart_rxd_get(instance->uart.p_reg);
            }
        }
        rt_hw_interrupt_enable(level);
    }

    if (-1 != ch)
    {
        return ch;
    }
    else
    {
        if (-1 == uart_getc_hook((rt_uint8_t *)&ch))
        {
            return -1;
        }
        else
        {
            return ch;
        }
    }
}

static struct rt_uart_ops _uart_ops = {
    _uart_cfg,
    _uart_ctrl,
    _uart_putc,
    _uart_getc
};

int rt_hw_uart_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
    rt_err_t result = RT_EOK;

#ifdef BSP_USING_UART0
    _serial_0.config = config;
    _serial_0.ops = &_uart_ops;
    m_uart0_cfg.serial = &_serial_0;
    result = rt_hw_serial_register(&_serial_0, "uart0", \
                            RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX,  &m_uart0_cfg);
#endif  /* BSP_USING_UART0 */
    return result;
}
#endif /* BSP_USING_UART */

