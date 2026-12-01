/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "board.h"
#include <rthw.h>
#include <rtdevice.h>
#include <stm32_hal.h>
#include <stm32c5xx_ll_usart.h>

#define DBG_TAG "drv.uart"
#define DBG_LVL DBG_WARNING
#include <rtdbg.h>

static struct rt_serial_device uart2;
static hal_uart_handle_t huart2;

enum uart2_state
{
    UART2_CLOSED,
    UART2_READY,
    UART2_CONFIGURING,
    UART2_CLOSING
};
static volatile enum uart2_state uart2_state;
static rt_bool_t tx_deferred;

/* A buffered write has already placed its bytes in the Serial V2 TX ring. */
static rt_err_t uart2_start_tx(void)
{
    rt_base_t level = rt_hw_interrupt_disable();
    if (uart2_state == UART2_READY)
    {
        LL_USART_EnableIT_TXE_TXFNF(USART2);
        NVIC_EnableIRQ(USART2_IRQn);
    }
    else if (uart2_state == UART2_CONFIGURING)
    {
        tx_deferred = RT_TRUE;
    }
    else
    {
        rt_hw_interrupt_enable(level);
        return -RT_EBUSY;
    }
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static void uart2_ready(uint32_t irq_enabled)
{
    rt_base_t level = rt_hw_interrupt_disable();
    uart2_state = UART2_READY;
    if (tx_deferred)
    {
        LL_USART_EnableIT_TXE_TXFNF(USART2);
        tx_deferred = RT_FALSE;
        irq_enabled = 1U;
    }
    if (irq_enabled)
    {
        NVIC_EnableIRQ(USART2_IRQn);
    }
    rt_hw_interrupt_enable(level);
}

static rt_err_t uart2_msp_init(void)
{
    hal_gpio_config_t pins = {
        .mode = HAL_GPIO_MODE_ALTERNATE,
        .output_type = HAL_GPIO_OUTPUT_PUSHPULL,
        .pull = HAL_GPIO_PULL_NO,
        .speed = HAL_GPIO_SPEED_FREQ_LOW,
        .alternate = HAL_GPIO_AF_7,
    };

    HAL_RCC_GPIOA_EnableClock();
    if (HAL_GPIO_Init(HAL_GPIOA, HAL_GPIO_PIN_2 | HAL_GPIO_PIN_3, &pins) != HAL_OK)
    {
        return -RT_ERROR;
    }
    HAL_RCC_USART2_EnableClock();
    if (HAL_RCC_USART2_SetKernelClkSource(HAL_RCC_USART2_CLK_SRC_PCLK1) != HAL_OK)
    {
        return -RT_ERROR;
    }
    return RT_EOK;
}

static void uart2_release(void)
{
    NVIC_DisableIRQ(USART2_IRQn);
    if (HAL_UART_GetState(&huart2) != HAL_UART_STATE_RESET)
    {
        HAL_UART_DeInit(&huart2);
    }
    HAL_GPIO_DeInit(HAL_GPIOA, HAL_GPIO_PIN_2 | HAL_GPIO_PIN_3);
    HAL_RCC_USART2_DisableClock();
}

static rt_err_t uart2_apply_config(const hal_uart_config_t *config)
{
    if (HAL_UART_SetConfig(&huart2, config) != HAL_OK)
    {
        return -RT_ERROR;
    }

    /* SetConfig preserves UE. SysTick may still be masked during console startup. */
    LL_USART_Enable(USART2);
    for (uint32_t retries = SystemCoreClock / 1000U; retries > 0; retries--)
    {
        if (LL_USART_IsActiveFlag_TEACK(USART2) && LL_USART_IsActiveFlag_REACK(USART2))
        {
            return RT_EOK;
        }
    }
    return -RT_ETIMEOUT;
}

/* With the hardware FIFO disabled, at most two 12-bit frames are in flight. */
static rt_err_t uart2_drain(rt_uint32_t baud_rate)
{
    uint32_t budget = (SystemCoreClock / baud_rate + 1U) * 24U;
    while (budget--)
    {
        if (LL_USART_IsActiveFlag_TC(USART2))
        {
            return RT_EOK;
        }
    }
    return -RT_ETIMEOUT;
}

static rt_err_t uart2_reconfigure(const hal_uart_config_t *config, rt_uint32_t old_baud_rate)
{
    if (LL_USART_IsEnabledIT_TXE_TXFNF(USART2) || LL_USART_IsEnabledIT_TC(USART2))
    {
        return -RT_EBUSY;
    }
    rt_err_t result = uart2_drain(old_baud_rate);
    if (result != RT_EOK)
    {
        return result;
    }

    rt_base_t level = rt_hw_interrupt_disable();
    if (uart2_state != UART2_READY || !LL_USART_IsActiveFlag_TC(USART2) ||
        LL_USART_IsEnabledIT_TXE_TXFNF(USART2) || LL_USART_IsEnabledIT_TC(USART2))
    {
        rt_hw_interrupt_enable(level);
        return -RT_EBUSY;
    }
    uart2_state = UART2_CONFIGURING;
    uint32_t irq_enabled = NVIC_GetEnableIRQ(USART2_IRQn);
    NVIC_DisableIRQ(USART2_IRQn);
    rt_hw_interrupt_enable(level);

    /* HAL can disable UE and change framing before reporting a clock error. */
    uint32_t cr1 = USART2->CR1;
    uint32_t cr2 = USART2->CR2;
    uint32_t cr3 = USART2->CR3;
    uint32_t presc = USART2->PRESC;
    uint32_t brr = USART2->BRR;
    result = uart2_apply_config(config);
    if (result != RT_EOK)
    {
        LL_USART_Disable(USART2);
        USART2->CR2 = cr2;
        USART2->CR3 = cr3;
        USART2->PRESC = presc;
        USART2->BRR = brr;
        USART2->CR1 = cr1;
    }
    uart2_ready(irq_enabled);
    return result;
}

static rt_err_t uart2_configure(struct rt_serial_device *serial, struct serial_configure *cfg)
{
    hal_uart_config_t config = {
        .baud_rate = cfg->baud_rate,
        .clock_prescaler = HAL_UART_PRESCALER_DIV1,
        .direction = HAL_UART_DIRECTION_TX_RX,
        .hw_flow_ctl = HAL_UART_HW_CONTROL_NONE,
        .oversampling = HAL_UART_OVERSAMPLING_16,
        .one_bit_sampling = HAL_UART_ONE_BIT_SAMPLE_DISABLE,
    };
    uint32_t clock = HAL_RCC_GetPCLK1Freq();

    /* USART2 uses PCLK1 with a 16x oversampling divisor in [16, 65535]. */
    if (clock == 0 || cfg->baud_rate < (clock + 65534U) / 65535U || cfg->baud_rate > clock / 16U ||
        cfg->data_bits != DATA_BITS_8 || cfg->flowcontrol != RT_SERIAL_FLOWCONTROL_NONE ||
        cfg->bit_order != BIT_ORDER_LSB || cfg->invert != NRZ_NORMAL ||
        (cfg->stop_bits != STOP_BITS_1 && cfg->stop_bits != STOP_BITS_2))
    {
        return -RT_EINVAL;
    }
    switch (cfg->parity)
    {
    case PARITY_NONE:
        config.parity = HAL_UART_PARITY_NONE;
        break;
    case PARITY_ODD:
        config.parity = HAL_UART_PARITY_ODD;
        break;
    case PARITY_EVEN:
        config.parity = HAL_UART_PARITY_EVEN;
        break;
    default:
        return -RT_EINVAL;
    }
    config.word_length = (cfg->parity == PARITY_NONE) ? HAL_UART_WORD_LENGTH_8_BIT : HAL_UART_WORD_LENGTH_9_BIT;
    config.stop_bits = (cfg->stop_bits == STOP_BITS_1) ? HAL_UART_STOP_BIT_1 : HAL_UART_STOP_BIT_2;

    rt_base_t level = rt_hw_interrupt_disable();
    if (uart2_state != UART2_CLOSED)
    {
        rt_bool_t ready = (uart2_state == UART2_READY);
        rt_hw_interrupt_enable(level);
        return ready ? uart2_reconfigure(&config, serial->config.baud_rate) : -RT_EBUSY;
    }
    uart2_state = UART2_CONFIGURING;
    rt_hw_interrupt_enable(level);

    rt_err_t result = -RT_ERROR;
    if (uart2_msp_init() == RT_EOK && HAL_UART_Init(&huart2, HAL_UART2) == HAL_OK)
    {
        result = uart2_apply_config(&config);
    }
    if (result != RT_EOK)
    {
        uart2_release();
        level = rt_hw_interrupt_disable();
        tx_deferred = RT_FALSE;
        uart2_state = UART2_CLOSED;
        rt_hw_interrupt_enable(level);
        return result;
    }
    NVIC_SetPriority(USART2_IRQn, 1U);
    uart2_ready(0);
    return RT_EOK;
}

static rt_err_t uart2_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    rt_ubase_t flags = (rt_ubase_t)arg;
    rt_ubase_t rx = flags & (RT_DEVICE_FLAG_INT_RX | RT_SERIAL_RX_BLOCKING | RT_SERIAL_RX_NON_BLOCKING);
    rt_ubase_t tx = flags & (RT_DEVICE_FLAG_INT_TX | RT_SERIAL_TX_BLOCKING | RT_SERIAL_TX_NON_BLOCKING);

    switch (cmd)
    {
    case RT_DEVICE_CHECK_OPTMODE:
        return RT_SERIAL_TX_BLOCKING_BUFFER;
    case RT_DEVICE_CTRL_CONFIG:
    case RT_DEVICE_CTRL_SET_INT:
        if (flags & (RT_DEVICE_FLAG_DMA_RX | RT_DEVICE_FLAG_DMA_TX))
        {
            return -RT_ENOSYS;
        }
        if (rx)
        {
            LL_USART_EnableIT_RXNE_RXFNE(USART2);
            NVIC_EnableIRQ(USART2_IRQn);
        }
        /* A buffered TX starts when transmit() has queued data. */
        if (tx && cmd == RT_DEVICE_CTRL_SET_INT && serial->config.tx_bufsz)
        {
            return uart2_start_tx();
        }
        break;
    case RT_DEVICE_CTRL_CLR_INT:
        if (rx)
        {
            LL_USART_DisableIT_RXNE_RXFNE(USART2);
        }
        if (tx)
        {
            rt_base_t level = rt_hw_interrupt_disable();
            tx_deferred = RT_FALSE;
            LL_USART_DisableIT_TXE_TXFNF(USART2);
            LL_USART_DisableIT_TC(USART2);
            rt_hw_interrupt_enable(level);
        }
        break;
    case RT_DEVICE_CTRL_CLOSE:
    {
        rt_base_t level = rt_hw_interrupt_disable();
        uart2_state = UART2_CLOSING;
        tx_deferred = RT_FALSE;
        NVIC_DisableIRQ(USART2_IRQn);
        rt_hw_interrupt_enable(level);
        rt_err_t result = uart2_drain(serial->config.baud_rate);
        uart2_release();
        uart2_state = UART2_CLOSED;
        return result;
    }
    default:
        return -RT_ENOSYS;
    }
    return RT_EOK;
}

static int uart2_putc(struct rt_serial_device *serial, char c)
{
    rt_base_t level;

    for (;;)
    {
        while (!LL_USART_IsActiveFlag_TXE_TXFNF(USART2))
        {
            if (uart2_state != UART2_READY)
            {
                return -RT_EBUSY;
            }
        }
        level = rt_hw_interrupt_disable();
        if (uart2_state != UART2_READY)
        {
            rt_hw_interrupt_enable(level);
            return -RT_EBUSY;
        }
        if (LL_USART_IsActiveFlag_TXE_TXFNF(USART2))
        {
            LL_USART_TransmitData8(USART2, c);
            rt_hw_interrupt_enable(level);
            return 1;
        }
        rt_hw_interrupt_enable(level);
    }
}

static int uart2_getc(struct rt_serial_device *serial)
{
    return LL_USART_IsActiveFlag_RXNE_RXFNE(USART2) ? (int)LL_USART_ReceiveData8(USART2) : -1;
}

static rt_ssize_t uart2_transmit(struct rt_serial_device *serial, rt_uint8_t *buf,
                                 rt_size_t size, rt_uint32_t tx_flag)
{
    if (!size)
    {
        return 0;
    }
    rt_err_t result = uart2_start_tx();
    return result == RT_EOK ? (rt_ssize_t)size : result;
}

static void uart2_tx_irq(void)
{
    rt_base_t level;
    rt_uint8_t ch;

    if (LL_USART_IsEnabledIT_TXE_TXFNF(USART2) && LL_USART_IsActiveFlag_TXE_TXFNF(USART2))
    {
        /* A higher-priority polling writer may have used the available slot. */
        level = rt_hw_interrupt_disable();
        if (LL_USART_IsEnabledIT_TXE_TXFNF(USART2) && LL_USART_IsActiveFlag_TXE_TXFNF(USART2))
        {
            if (rt_hw_serial_control_isr(&uart2, RT_HW_SERIAL_CTRL_GETC, &ch) == RT_EOK)
            {
                LL_USART_TransmitData8(USART2, ch);
            }
            else
            {
                LL_USART_DisableIT_TXE_TXFNF(USART2);
                LL_USART_EnableIT_TC(USART2);
            }
        }
        rt_hw_interrupt_enable(level);
    }
    if (LL_USART_IsEnabledIT_TC(USART2) && LL_USART_IsActiveFlag_TC(USART2))
    {
        /* Keep TC available to drain(). The next TDR write clears it. */
        LL_USART_DisableIT_TC(USART2);
        rt_hw_serial_isr(&uart2, RT_SERIAL_EVENT_TX_DONE);
    }
}

void USART2_IRQHandler(void)
{
    rt_interrupt_enter();

    if (LL_USART_IsEnabledIT_RXNE_RXFNE(USART2))
    {
        for (unsigned int n = 0; n < 1024 && LL_USART_IsActiveFlag_RXNE_RXFNE(USART2); n++)
        {
            rt_uint8_t ch = LL_USART_ReceiveData8(USART2);
            rt_hw_serial_control_isr(&uart2, RT_HW_SERIAL_CTRL_PUTC, &ch);
            rt_hw_serial_isr(&uart2, RT_SERIAL_EVENT_RX_IND);
        }
    }
    uart2_tx_irq();

    /* On C5 the error and CTS flags match their write-one-to-clear ICR bits. */
    uint32_t errors = USART2->ISR & (USART_ISR_ORE | USART_ISR_NE | USART_ISR_FE | USART_ISR_PE | USART_ISR_CTSIF);
    if (errors)
    {
        USART2->ICR = errors;
        if (errors & USART_ISR_ORE)
        {
            LOG_E("uart2 RX overrun");
        }
    }
    rt_interrupt_leave();
}

static const struct rt_uart_ops uart2_ops = {
    .configure = uart2_configure,
    .control = uart2_control,
    .putc = uart2_putc,
    .getc = uart2_getc,
    .transmit = uart2_transmit,
};

int rt_hw_usart_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
    config.rx_bufsz = BSP_UART2_RX_BUFSIZE;
    config.tx_bufsz = BSP_UART2_TX_BUFSIZE;
    uart2.ops = &uart2_ops;
    uart2.config = config;
    return rt_hw_serial_register(&uart2, "uart2", RT_DEVICE_FLAG_RDWR, RT_NULL);
}
