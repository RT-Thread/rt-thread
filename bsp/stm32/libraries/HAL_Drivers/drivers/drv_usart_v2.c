/*
 * Copyright (c) 2006-2024 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2021-06-01     KyleChan     first version
 */

#include "board.h"
#include "drv_usart_v2.h"

#ifdef RT_USING_SERIAL_V2

// #define DRV_DEBUG
#define DBG_TAG "drv.usart"
#ifdef DRV_DEBUG
#define DBG_LVL DBG_LOG
#else
#define DBG_LVL DBG_INFO
#endif /* DRV_DEBUG */
#include <rtdbg.h>

#if !defined(BSP_USING_UART1) && !defined(BSP_USING_UART2) && !defined(BSP_USING_UART3) && !defined(BSP_USING_UART4) && !defined(BSP_USING_UART5) && !defined(BSP_USING_UART6) && !defined(BSP_USING_UART7) && !defined(BSP_USING_UART8) && !defined(BSP_USING_LPUART1)
#error "Please define at least one BSP_USING_UARTx"
/* this driver can be disabled at menuconfig -> RT-Thread Components -> Device Drivers */
#endif

#if defined(RT_SERIAL_USING_DMA) && !defined(STM32_UART_NO_DMA)
static rt_err_t stm32_uart_dma_config(struct rt_serial_device *serial, rt_ubase_t flag);
#endif

enum
{
#ifdef BSP_USING_UART1
    UART1_INDEX,
#endif

#ifdef BSP_USING_UART2
    UART2_INDEX,
#endif

#ifdef BSP_USING_UART3
    UART3_INDEX,
#endif

#ifdef BSP_USING_UART4
    UART4_INDEX,
#endif

#ifdef BSP_USING_UART5
    UART5_INDEX,
#endif

#ifdef BSP_USING_UART6
    UART6_INDEX,
#endif

#ifdef BSP_USING_UART7
    UART7_INDEX,
#endif

#ifdef BSP_USING_UART8
    UART8_INDEX,
#endif

#ifdef BSP_USING_LPUART1
    LPUART1_INDEX,
#endif
};

static struct stm32_uart_config uart_config[] = {
#ifdef BSP_USING_UART1
    UART1_CONFIG,
#endif

#ifdef BSP_USING_UART2
    UART2_CONFIG,
#endif

#ifdef BSP_USING_UART3
    UART3_CONFIG,
#endif

#ifdef BSP_USING_UART4
    UART4_CONFIG,
#endif

#ifdef BSP_USING_UART5
    UART5_CONFIG,
#endif

#ifdef BSP_USING_UART6
    UART6_CONFIG,
#endif

#ifdef BSP_USING_UART7
    UART7_CONFIG,
#endif

#ifdef BSP_USING_UART8
    UART8_CONFIG,
#endif

#ifdef BSP_USING_LPUART1
    LPUART1_CONFIG,
#endif
};


static struct stm32_uart uart_obj[sizeof(uart_config) / sizeof(uart_config[0])] = { 0 };

#if defined(BSP_RS485_DE_ENABLE)
#if !defined(RT_USING_PIN)
#error "BSP_RS485_DE_ENABLE requires RT_USING_PIN"
#endif
static rt_bool_t stm32_uart_rs485_enabled(const struct stm32_uart *uart)
{
    return (uart != RT_NULL) && (uart->config != RT_NULL) &&
           (uart->config->rs485_pin != PIN_NONE);
}

static void stm32_uart_rs485_set_dir(struct stm32_uart *uart, rt_bool_t tx_enable)
{
    rt_uint8_t level;

    if (!stm32_uart_rs485_enabled(uart))
    {
        return;
    }

    if (tx_enable)
    {
        level = uart->config->rs485_tx_level ? PIN_HIGH : PIN_LOW;
    }
    else
    {
        level = uart->config->rs485_tx_level ? PIN_LOW : PIN_HIGH;
    }
    rt_pin_write(uart->config->rs485_pin, level);
}

static void stm32_uart_rs485_pin_init(struct stm32_uart *uart)
{
    if (!stm32_uart_rs485_enabled(uart))
    {
        return;
    }

    rt_pin_mode(uart->config->rs485_pin, PIN_MODE_OUTPUT);
    stm32_uart_rs485_set_dir(uart, RT_FALSE);
}

static rt_bool_t stm32_uart_tx_busy(struct stm32_uart *uart)
{
#if defined(HAL_VERSION_MAIN) && (HAL_VERSION_MAIN == 2U)
    return (HAL_UART_GetTxState(&uart->handle) != HAL_UART_TX_STATE_IDLE) ? RT_TRUE : RT_FALSE;
#else
    if ((uart->handle.gState == HAL_UART_STATE_BUSY_TX) ||
        (uart->handle.gState == HAL_UART_STATE_BUSY_TX_RX))
    {
        return RT_TRUE;
    }
    if ((__HAL_UART_GET_IT_SOURCE(&(uart->handle), UART_IT_TXE) != RESET) ||
        (__HAL_UART_GET_IT_SOURCE(&(uart->handle), UART_IT_TC) != RESET))
    {
        return RT_TRUE;
    }

    return RT_FALSE;
#endif /* HAL_VERSION_MAIN == 2U */
}

static void stm32_uart_rs485_try_rx(struct stm32_uart *uart)
{
    if (!stm32_uart_rs485_enabled(uart) || stm32_uart_tx_busy(uart))
    {
        return;
    }

    stm32_uart_rs485_set_dir(uart, RT_FALSE);
}
#else
#define stm32_uart_rs485_set_dir(uart, tx_enable) ((void)0)
#define stm32_uart_rs485_pin_init(uart)           ((void)0)
#define stm32_uart_rs485_try_rx(uart)             ((void)0)
#endif /* BSP_RS485_DE_ENABLE */

#if defined(HAL_VERSION_MAIN) && (HAL_VERSION_MAIN == 2U)
static rt_err_t uart_start_rx(struct stm32_uart *uart)
{
    uart->rx_enabled = RT_TRUE;
    if (HAL_UART_Receive_IT(&uart->handle, &uart->rx_byte, 1) != HAL_OK)
    {
        uart->rx_enabled = RT_FALSE;
        return -RT_EIO;
    }
    return RT_EOK;
}

static void uart_rx_complete(hal_uart_handle_t *handle, uint32_t size, hal_uart_rx_event_types_t event)
{
    struct stm32_uart *uart = rt_container_of(handle, struct stm32_uart, handle);

    RT_UNUSED(event);
    if (size == 1 && uart->rx_enabled)
    {
        rt_hw_serial_control_isr(&uart->serial, RT_HW_SERIAL_CTRL_PUTC, &uart->rx_byte);
        rt_hw_serial_isr(&uart->serial, RT_SERIAL_EVENT_RX_IND);
    }
}

static void uart_tx_complete(hal_uart_handle_t *handle)
{
    struct stm32_uart *uart = rt_container_of(handle, struct stm32_uart, handle);

    /* Serial V2 starts the next byte or wakes the writer when the FIFO is empty. */
    rt_hw_serial_isr(&uart->serial, RT_SERIAL_EVENT_TX_DONE);
    stm32_uart_rs485_try_rx(uart);
}
#endif

static rt_err_t stm32_configure(struct rt_serial_device *serial, struct serial_configure *cfg)
{
    struct stm32_uart *uart;
    RT_ASSERT(serial != RT_NULL);
    RT_ASSERT(cfg != RT_NULL);

    uart = rt_container_of(serial, struct stm32_uart, serial);
#if defined(HAL_VERSION_MAIN) && (HAL_VERSION_MAIN == 2U)
    hal_uart_handle_t *handle = &uart->handle;
    hal_uart_config_t config = {
        .baud_rate = cfg->baud_rate,
        .clock_prescaler = HAL_UART_PRESCALER_DIV1,
        .word_length = HAL_UART_WORD_LENGTH_8_BIT,
        .stop_bits = HAL_UART_STOP_BIT_1,
        .parity = HAL_UART_PARITY_NONE,
        .direction = HAL_UART_DIRECTION_TX_RX,
        .hw_flow_ctl = HAL_UART_HW_CONTROL_NONE,
        .oversampling = HAL_UART_OVERSAMPLING_16,
        .one_bit_sampling = HAL_UART_ONE_BIT_SAMPLE_DISABLE,
    };

    if (!cfg->rx_bufsz || !cfg->tx_bufsz || cfg->data_bits != DATA_BITS_8 || cfg->stop_bits != STOP_BITS_1 ||
        cfg->parity != PARITY_NONE || cfg->flowcontrol != RT_SERIAL_FLOWCONTROL_NONE ||
        cfg->bit_order != BIT_ORDER_LSB || cfg->invert != NRZ_NORMAL)
    {
        return -RT_EINVAL;
    }
    if (HAL_UART_GetState(handle) == HAL_UART_STATE_CONFIGURED)
    {
        return cfg->baud_rate == serial->config.baud_rate ? RT_EOK : -RT_EBUSY;
    }
    if (uart->config->msp_init() != RT_EOK)
    {
        return -RT_ERROR;
    }

    uint32_t clock = HAL_RCC_UART_GetKernelClkFreq((USART_TypeDef *)uart->config->Instance);
    if (!clock || cfg->baud_rate < (clock + 65534U) / 65535U || cfg->baud_rate > clock / 16U)
    {
        uart->config->msp_deinit();
        return -RT_EINVAL;
    }
    if (HAL_UART_Init(handle, uart->config->Instance) != HAL_OK ||
        HAL_UART_SetConfig(handle, &config) != HAL_OK ||
        HAL_UART_RegisterRxCpltCallback(handle, uart_rx_complete) != HAL_OK ||
        HAL_UART_RegisterTxCpltCallback(handle, uart_tx_complete) != HAL_OK)
    {
        if (HAL_UART_GetState(handle) != HAL_UART_STATE_RESET)
        {
            HAL_UART_DeInit(handle);
        }
        uart->config->msp_deinit();
        return -RT_ERROR;
    }

    HAL_CORTEX_NVIC_SetPriority(uart->config->irq_type, HAL_CORTEX_NVIC_PREEMP_PRIORITY_1, HAL_CORTEX_NVIC_SUB_PRIORITY_0);
    HAL_CORTEX_NVIC_EnableIRQ(uart->config->irq_type);
#else
    uart->handle.Instance = uart->config->Instance;
    uart->handle.Init.BaudRate = cfg->baud_rate;
    uart->handle.Init.Mode = UART_MODE_TX_RX;
#ifdef USART_CR1_OVER8
    uart->handle.Init.OverSampling = cfg->baud_rate > 5000000 ? UART_OVERSAMPLING_8 : UART_OVERSAMPLING_16;
#else
    uart->handle.Init.OverSampling = UART_OVERSAMPLING_16;
#endif /* USART_CR1_OVER8 */

    switch (cfg->data_bits)
    {
    case DATA_BITS_8:
        if (cfg->parity == PARITY_ODD || cfg->parity == PARITY_EVEN)
        {
            uart->handle.Init.WordLength = UART_WORDLENGTH_9B;
        }
        else
        {
            uart->handle.Init.WordLength = UART_WORDLENGTH_8B;
        }
        break;
    case DATA_BITS_9:
        uart->handle.Init.WordLength = UART_WORDLENGTH_9B;
        break;
    default:
        uart->handle.Init.WordLength = UART_WORDLENGTH_8B;
        break;
    }

    switch (cfg->stop_bits)
    {
    case STOP_BITS_1:
        uart->handle.Init.StopBits = UART_STOPBITS_1;
        break;
    case STOP_BITS_2:
        uart->handle.Init.StopBits = UART_STOPBITS_2;
        break;
    default:
        uart->handle.Init.StopBits = UART_STOPBITS_1;
        break;
    }

    switch (cfg->parity)
    {
    case PARITY_NONE:
        uart->handle.Init.Parity = UART_PARITY_NONE;
        break;
    case PARITY_ODD:
        uart->handle.Init.Parity = UART_PARITY_ODD;
        break;
    case PARITY_EVEN:
        uart->handle.Init.Parity = UART_PARITY_EVEN;
        break;
    default:
        uart->handle.Init.Parity = UART_PARITY_NONE;
        break;
    }

    switch (cfg->flowcontrol)
    {
    case RT_SERIAL_FLOWCONTROL_NONE:
        uart->handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
        break;
    case RT_SERIAL_FLOWCONTROL_CTSRTS:
        uart->handle.Init.HwFlowCtl = UART_HWCONTROL_RTS_CTS;
        break;
    default:
        uart->handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
        break;
    }

#ifdef RT_SERIAL_USING_DMA
    uart->dma_rx.remaining_cnt = serial->config.dma_ping_bufsz;
#endif

    if (HAL_UART_Init(&uart->handle) != HAL_OK)
    {
        return -RT_ERROR;
    }
#endif /* HAL_VERSION_MAIN == 2U */

    stm32_uart_rs485_pin_init(uart);
    return RT_EOK;
}

static rt_err_t stm32_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    struct stm32_uart *uart;

    rt_ubase_t ctrl_arg = (rt_ubase_t)arg;

    RT_ASSERT(serial != RT_NULL);
    uart = rt_container_of(serial, struct stm32_uart, serial);

    if (ctrl_arg & (RT_DEVICE_FLAG_RX_BLOCKING | RT_DEVICE_FLAG_RX_NON_BLOCKING))
    {
        if (uart->uart_dma_flag & RT_DEVICE_FLAG_DMA_RX)
        {
            ctrl_arg = RT_DEVICE_FLAG_DMA_RX;
        }
        else
        {
            ctrl_arg = RT_DEVICE_FLAG_INT_RX;
        }
    }
    else if (ctrl_arg & (RT_DEVICE_FLAG_TX_BLOCKING | RT_DEVICE_FLAG_TX_NON_BLOCKING))
    {
        if (uart->uart_dma_flag & RT_DEVICE_FLAG_DMA_TX)
        {
            ctrl_arg = RT_DEVICE_FLAG_DMA_TX;
        }
        else
        {
            ctrl_arg = RT_DEVICE_FLAG_INT_TX;
        }
    }

    switch (cmd)
    {
    /* disable interrupt */
    case RT_DEVICE_CTRL_CLR_INT:

#if defined(HAL_VERSION_MAIN) && (HAL_VERSION_MAIN == 2U)
        if (ctrl_arg == RT_DEVICE_FLAG_INT_RX)
        {
            uart->rx_enabled = RT_FALSE;
            HAL_UART_AbortReceive(&uart->handle);
        }
        else if (ctrl_arg == RT_DEVICE_FLAG_INT_TX)
        {
            HAL_UART_AbortTransmit(&uart->handle);
        }
#else
        NVIC_DisableIRQ(uart->config->irq_type);
        if (ctrl_arg == RT_DEVICE_FLAG_INT_RX)
        {
            __HAL_UART_DISABLE_IT(&(uart->handle), UART_IT_RXNE);
        }
        else if (ctrl_arg == RT_DEVICE_FLAG_INT_TX)
        {
            __HAL_UART_DISABLE_IT(&(uart->handle), UART_IT_TXE);
        }
#ifdef RT_SERIAL_USING_DMA
        else if (ctrl_arg == RT_DEVICE_FLAG_DMA_RX)
        {
            __HAL_UART_DISABLE_IT(&(uart->handle), UART_IT_RXNE);

            if (stm32_dma_deinit(&(uart->dma_rx.handle), uart->config->dma_rx, RT_TRUE) != RT_EOK)
            {
                LOG_E("%s dma rx deinit failed", uart->config->name);
            }
        }
        else if (ctrl_arg == RT_DEVICE_FLAG_DMA_TX)
        {
            __HAL_UART_DISABLE_IT(&(uart->handle), UART_IT_TC);

            if (stm32_dma_deinit(&(uart->dma_tx.handle), uart->config->dma_tx, RT_TRUE) != RT_EOK)
            {
                LOG_E("%s dma tx deinit failed", uart->config->name);
            }
        }
#endif
#endif /* HAL_VERSION_MAIN == 2U */
        break;

    case RT_DEVICE_CTRL_SET_INT:

#if defined(HAL_VERSION_MAIN) && (HAL_VERSION_MAIN == 2U)
        if (ctrl_arg == RT_DEVICE_FLAG_INT_RX && !uart->rx_enabled)
        {
            return uart_start_rx(uart);
        }
        if (ctrl_arg == RT_DEVICE_FLAG_INT_TX)
        {
            if (HAL_UART_GetTxState(&uart->handle) != HAL_UART_TX_STATE_IDLE)
            {
                return -RT_EBUSY;
            }
            /* HAL keeps the data pointer until TC. An empty FIFO needs no transfer. */
            if (rt_hw_serial_control_isr(serial, RT_HW_SERIAL_CTRL_GETC, &uart->tx_byte) == RT_EOK)
            {
                stm32_uart_rs485_set_dir(uart, RT_TRUE);
                if (HAL_UART_Transmit_IT(&uart->handle, &uart->tx_byte, 1) != HAL_OK)
                {
                    stm32_uart_rs485_try_rx(uart);
                    return -RT_EIO;
                }
            }
        }
#else
        HAL_NVIC_SetPriority(uart->config->irq_type, 1, 0);

        if (ctrl_arg == RT_DEVICE_FLAG_INT_RX)
        {
            __HAL_UART_ENABLE_IT(&(uart->handle), UART_IT_RXNE);
        }
        else if (ctrl_arg == RT_DEVICE_FLAG_INT_TX)
        {
            __HAL_UART_ENABLE_IT(&(uart->handle), UART_IT_TXE);
        }

        HAL_NVIC_EnableIRQ(uart->config->irq_type);
#endif /* HAL_VERSION_MAIN == 2U */
        break;

    case RT_DEVICE_CTRL_CONFIG:
        if (ctrl_arg & (RT_DEVICE_FLAG_DMA_RX | RT_DEVICE_FLAG_DMA_TX))
        {
#if defined(RT_SERIAL_USING_DMA) && !defined(STM32_UART_NO_DMA)
            return stm32_uart_dma_config(serial, ctrl_arg);
#else
            return -RT_ENOSYS;
#endif
        }
        else
        {
            return stm32_control(serial, RT_DEVICE_CTRL_SET_INT, (void *)ctrl_arg);
        }
        break;

    case RT_DEVICE_CHECK_OPTMODE:
    {
        if (ctrl_arg & RT_DEVICE_FLAG_DMA_TX)
        {
            return RT_SERIAL_TX_BLOCKING_NO_BUFFER;
        }
        else
        {
            return RT_SERIAL_TX_BLOCKING_BUFFER;
        }
    }
    case RT_DEVICE_CTRL_CLOSE:
    {
        uart->error_indicate = RT_NULL;
        stm32_uart_rs485_set_dir(uart, RT_FALSE);
#if defined(HAL_VERSION_MAIN) && (HAL_VERSION_MAIN == 2U)
        HAL_CORTEX_NVIC_DisableIRQ(uart->config->irq_type);
        uart->rx_enabled = RT_FALSE;
        HAL_UART_DeInit(&uart->handle);
        uart->config->msp_deinit();
#else
        HAL_StatusTypeDef status = HAL_UART_DeInit(&uart->handle);
        if (status != HAL_OK)
        {
            LOG_E("(%s) serial deinit error %d!", serial->parent.parent.name, status);
        }
#endif /* HAL_VERSION_MAIN == 2U */
        break;
    }
    case UART_CTRL_SET_ERROR_CALLBACK:
    {
#if defined(HAL_VERSION_MAIN) && (HAL_VERSION_MAIN == 2U)
        return -RT_ENOSYS;
#else
        uart->error_indicate = (rt_err_t (*)(rt_device_t dev, rt_uint32_t error_code))arg;
        break;
#endif
    }
    }

    return RT_EOK;
}

static int stm32_putc(struct rt_serial_device *serial, char c)
{
    struct stm32_uart *uart;
    RT_ASSERT(serial != RT_NULL);

    uart = rt_container_of(serial, struct stm32_uart, serial);
    stm32_uart_rs485_set_dir(uart, RT_TRUE);
#if defined(HAL_VERSION_MAIN) && (HAL_VERSION_MAIN == 2U)
    /* Serial V2 also uses synchronous output for the console and early boot. */
    if (HAL_UART_GetState(&uart->handle) != HAL_UART_STATE_CONFIGURED ||
        HAL_UART_Transmit(&uart->handle, &c, 1, 100) != HAL_OK)
    {
        /* Do not drop DE if a previous DMA/IT TX is still in progress. */
        stm32_uart_rs485_try_rx(uart);
        return -RT_EIO;
    }
#else
    UART_INSTANCE_CLEAR_FUNCTION(&(uart->handle), UART_FLAG_TC);
    UART_SET_TDR(&uart->handle, c);
    while (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_TC) == RESET);
#endif /* HAL_VERSION_MAIN == 2U */
    stm32_uart_rs485_set_dir(uart, RT_FALSE);

    return 1;
}

#if !defined(HAL_VERSION_MAIN) || (HAL_VERSION_MAIN != 2U)
rt_uint32_t stm32_uart_get_mask(rt_uint32_t word_length, rt_uint32_t parity)
{
    rt_uint32_t mask = 0;
    if (word_length == UART_WORDLENGTH_8B)
    {
        if (parity == UART_PARITY_NONE)
        {
            mask = 0x00FFU;
        }
        else
        {
            mask = 0x007FU;
        }
    }
#ifdef UART_WORDLENGTH_9B
    else if (word_length == UART_WORDLENGTH_9B)
    {
        if (parity == UART_PARITY_NONE)
        {
            mask = 0x01FFU;
        }
        else
        {
            mask = 0x00FFU;
        }
    }
#endif
#ifdef UART_WORDLENGTH_7B
    else if (word_length == UART_WORDLENGTH_7B)
    {
        if (parity == UART_PARITY_NONE)
        {
            mask = 0x007FU;
        }
        else
        {
            mask = 0x003FU;
        }
    }
    else
    {
        mask = 0x0000U;
    }
#endif
    return mask;
}
#endif

static int stm32_getc(struct rt_serial_device *serial)
{
    int ch;
    struct stm32_uart *uart;
    RT_ASSERT(serial != RT_NULL);
    uart = rt_container_of(serial, struct stm32_uart, serial);

    ch = -1;
#if defined(HAL_VERSION_MAIN) && (HAL_VERSION_MAIN == 2U)
    rt_uint8_t data;
    if (!uart->rx_enabled && HAL_UART_GetRxState(&uart->handle) == HAL_UART_RX_STATE_IDLE &&
        HAL_UART_GetTxState(&uart->handle) == HAL_UART_TX_STATE_IDLE &&
        HAL_UART_Receive(&uart->handle, &data, 1, 0) == HAL_OK)
    {
        ch = data;
    }
#else
    if (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_RXNE) != RESET)
    {
        ch = UART_GET_RDR(&uart->handle, stm32_uart_get_mask(uart->handle.Init.WordLength, uart->handle.Init.Parity));
    }
#endif /* HAL_VERSION_MAIN == 2U */
    return ch;
}

static rt_ssize_t stm32_transmit(struct rt_serial_device *serial,
                                 rt_uint8_t *buf,
                                 rt_size_t size,
                                 rt_uint32_t tx_flag)
{
    struct stm32_uart *uart;

    RT_ASSERT(serial != RT_NULL);
    RT_ASSERT(buf != RT_NULL);
    uart = rt_container_of(serial, struct stm32_uart, serial);
    stm32_uart_rs485_set_dir(uart, RT_TRUE);

#if defined(RT_SERIAL_USING_DMA) && !defined(STM32_UART_NO_DMA)
    if (uart->uart_dma_flag & RT_DEVICE_FLAG_DMA_TX)
    {
        if (HAL_UART_Transmit_DMA(&uart->handle, buf, size) != HAL_OK)
        {
            /* Start failed (e.g. HAL_BUSY while the previous TX is still running). */
            stm32_uart_rs485_try_rx(uart);
            return -RT_EIO;
        }

        return size;
    }
#endif

    /* NOLINTNEXTLINE(performance-no-int-to-ptr) */
    if (stm32_control(serial, RT_DEVICE_CTRL_SET_INT, (void *)tx_flag) != RT_EOK)
    {
        /* Start failed (e.g. -RT_EBUSY while the previous TX is still running). */
        stm32_uart_rs485_try_rx(uart);
        return -RT_EIO;
    }

    stm32_uart_rs485_try_rx(uart);

    return size;
}

#if defined(RT_SERIAL_USING_DMA) && !defined(STM32_UART_NO_DMA)
/**
 * @brief Resolve effective STM32 UART RX DMA event mode.
 * @param request Requested RX DMA event mode.
 * @param effective Pointer to the output effective mode.
 * @return Operation status.
 */
static rt_err_t stm32_uart_resolve_rx_dma_event_mode(enum rt_serial_rx_dma_event_mode request,
                                                     enum rt_serial_rx_dma_event_mode *effective)
{
    if (effective == RT_NULL)
    {
        return -RT_EINVAL;
    }

    if (request == RT_SERIAL_RX_DMA_EVENT_AUTO)
    {
        *effective = RT_SERIAL_RX_DMA_EVENT_HALF_FULL;
        return RT_EOK;
    }

    if ((request != RT_SERIAL_RX_DMA_EVENT_NONE) &&
        (request != RT_SERIAL_RX_DMA_EVENT_FULL_ONLY) &&
        (request != RT_SERIAL_RX_DMA_EVENT_HALF_FULL))
    {
        return -RT_EINVAL;
    }

    *effective = request;
    return RT_EOK;
}

/**
 * @brief Configure STM32 UART RX DMA transfer event interrupts.
 * @param dma_handle Pointer to the RX DMA handle linked to the UART.
 * @param mode Effective serial RX DMA event mode.
 */
static void stm32_uart_configure_rx_dma_events(DMA_HandleTypeDef *dma_handle, enum rt_serial_rx_dma_event_mode mode)
{
    if (dma_handle == RT_NULL)
    {
        return;
    }

    if (mode == RT_SERIAL_RX_DMA_EVENT_NONE)
    {
        __HAL_DMA_DISABLE_IT(dma_handle, DMA_IT_HT);
        __HAL_DMA_DISABLE_IT(dma_handle, DMA_IT_TC);
    }
    else if (mode == RT_SERIAL_RX_DMA_EVENT_FULL_ONLY)
    {
        __HAL_DMA_DISABLE_IT(dma_handle, DMA_IT_HT);
        __HAL_DMA_ENABLE_IT(dma_handle, DMA_IT_TC);
    }
    else
    {
        __HAL_DMA_ENABLE_IT(dma_handle, DMA_IT_HT);
        __HAL_DMA_ENABLE_IT(dma_handle, DMA_IT_TC);
    }
}

/**
 * @brief Check whether one STM32 UART RX DMA event should be handled.
 * @param serial Pointer to the serial device.
 * @param isr_flag UART RX DMA ISR source flag.
 * @return RT_TRUE if the event should be handled.
 */
static rt_bool_t stm32_uart_rx_dma_event_enabled(struct rt_serial_device *serial, rt_uint8_t isr_flag)
{
    enum rt_serial_rx_dma_event_mode mode;

    RT_ASSERT(serial != RT_NULL);

    if (isr_flag == UART_RX_DMA_IT_IDLE_FLAG)
    {
        return RT_TRUE;
    }

    if (stm32_uart_resolve_rx_dma_event_mode(serial->config.rx_dma_event_mode, &mode) != RT_EOK)
    {
        return RT_FALSE;
    }

    if (isr_flag == UART_RX_DMA_IT_HT_FLAG)
    {
        return (mode == RT_SERIAL_RX_DMA_EVENT_HALF_FULL) ? RT_TRUE : RT_FALSE;
    }

    if (isr_flag == UART_RX_DMA_IT_TC_FLAG)
    {
        return (mode != RT_SERIAL_RX_DMA_EVENT_NONE) ? RT_TRUE : RT_FALSE;
    }

    return RT_FALSE;
}

static void dma_recv_isr(struct rt_serial_device *serial, rt_uint8_t isr_flag)
{
    struct stm32_uart *uart;
    rt_size_t recv_len, counter;

    RT_ASSERT(serial != RT_NULL);

    if (stm32_uart_rx_dma_event_enabled(serial, isr_flag) != RT_TRUE)
    {
        return;
    }

    uart = rt_container_of(serial, struct stm32_uart, serial);

    counter = __HAL_DMA_GET_COUNTER(&(uart->dma_rx.handle));

    if (counter <= uart->dma_rx.remaining_cnt)
    {
        recv_len = uart->dma_rx.remaining_cnt - counter;
    }
    else
    {
        recv_len = serial->config.dma_ping_bufsz + uart->dma_rx.remaining_cnt - counter;
    }
    if (recv_len)
    {
#if defined(__DCACHE_PRESENT) && (__DCACHE_PRESENT == 1U)
        rt_uint8_t *ptr = NULL;
        rt_hw_serial_control_isr(serial, RT_HW_SERIAL_CTRL_GET_DMA_PING_BUF, (void *)&ptr);
        SCB_InvalidateDCache_by_Addr((uint32_t *)ptr, serial->config.dma_ping_bufsz);
#endif /* defined(__DCACHE_PRESENT) && (__DCACHE_PRESENT == 1U) */
        uart->dma_rx.remaining_cnt = counter;
        rt_hw_serial_isr(serial, RT_SERIAL_EVENT_RX_DMADONE | (recv_len << 8));
    }
}
#endif /* RT_SERIAL_USING_DMA */

/**
 * Uart common interrupt process. This need add to uart ISR.
 *
 * @param serial serial device
 */
static void uart_isr(struct rt_serial_device *serial)
{
    struct stm32_uart *uart;

    RT_ASSERT(serial != RT_NULL);
    uart = rt_container_of(serial, struct stm32_uart, serial);
#if defined(HAL_VERSION_MAIN) && (HAL_VERSION_MAIN == 2U)
    HAL_UART_IRQHandler(&uart->handle);
    /* HAL may end the receive after calling RxCplt when an overrun occurs. */
    if (uart->rx_enabled && HAL_UART_GetRxState(&uart->handle) == HAL_UART_RX_STATE_IDLE)
    {
        uart_start_rx(uart);
    }
#else
    /* If the Read data register is not empty and the RXNE interrupt is enabled  (RDR) */
    if ((__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_RXNE)) && (__HAL_UART_GET_IT_SOURCE(&(uart->handle), UART_IT_RXNE)))
    {
        rt_uint8_t chr;
        rt_uint32_t rx_drain_limit = 1024;
        rt_uint32_t mask = stm32_uart_get_mask(uart->handle.Init.WordLength, uart->handle.Init.Parity);
        do
        {
            chr = UART_GET_RDR(&uart->handle, mask);
            rt_hw_serial_control_isr(serial, RT_HW_SERIAL_CTRL_PUTC, (void *)&chr);
            rt_hw_serial_isr(serial, RT_SERIAL_EVENT_RX_IND);
            rx_drain_limit--;
        } while (__HAL_UART_GET_FLAG(&uart->handle, UART_FLAG_RXNE) && rx_drain_limit > 0);
    }
    /* If the Transmit data register is empty and the TXE interrupt enable is enabled  (TDR) */
    if ((__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_TXE)) && (__HAL_UART_GET_IT_SOURCE(&(uart->handle), UART_IT_TXE)))
    {
        rt_uint8_t put_char = 0;
        if (rt_hw_serial_control_isr(serial, RT_HW_SERIAL_CTRL_GETC, (void *)&put_char) == RT_EOK)
        {
            UART_SET_TDR(&uart->handle, put_char);
        }
        else
        {
            __HAL_UART_DISABLE_IT(&(uart->handle), UART_IT_TXE);
            __HAL_UART_ENABLE_IT(&(uart->handle), UART_IT_TC);
        }
    }
    if (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_TC) && (__HAL_UART_GET_IT_SOURCE(&(uart->handle), UART_IT_TC)))
    {
        if (uart->uart_dma_flag & RT_DEVICE_FLAG_DMA_TX)
        {
            /* The HAL_UART_TxCpltCallback will be triggered */
            HAL_UART_IRQHandler(&(uart->handle));
        }
        else
        {
            /* Transmission complete interrupt disable ( CR1 Register) */
            __HAL_UART_DISABLE_IT(&(uart->handle), UART_IT_TC);
            rt_hw_serial_isr(serial, RT_SERIAL_EVENT_TX_DONE);
            /* Clear Transmission complete interrupt flag ( ISR Register ) */
            UART_INSTANCE_CLEAR_FUNCTION(&(uart->handle), UART_FLAG_TC);
        }
        stm32_uart_rs485_try_rx(uart);
    }

#ifdef RT_SERIAL_USING_DMA
    if ((uart->uart_dma_flag & RT_DEVICE_FLAG_DMA_RX) && (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_IDLE)) && (__HAL_UART_GET_IT_SOURCE(&(uart->handle), UART_IT_IDLE)))
    {
        dma_recv_isr(serial, UART_RX_DMA_IT_IDLE_FLAG);
        __HAL_UART_CLEAR_IDLEFLAG(&uart->handle);
    }
#endif /* RT_SERIAL_USING_DMA */

    if (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_ORE))
    {
        LOG_E("(%s) serial device Overrun error!", serial->parent.parent.name);
        __HAL_UART_CLEAR_OREFLAG(&uart->handle);
    }
    if (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_NE))
    {
        __HAL_UART_CLEAR_NEFLAG(&uart->handle);
    }
    if (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_FE))
    {
        __HAL_UART_CLEAR_FEFLAG(&uart->handle);
    }
    if (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_PE))
    {
        __HAL_UART_CLEAR_PEFLAG(&uart->handle);
    }
#if !defined(SOC_SERIES_STM32L4) && !defined(SOC_SERIES_STM32WL) && !defined(SOC_SERIES_STM32F7) && !defined(SOC_SERIES_STM32F0) && !defined(SOC_SERIES_STM32L0) && !defined(SOC_SERIES_STM32G0) && !defined(SOC_SERIES_STM32H7) && !defined(SOC_SERIES_STM32G4) && !defined(SOC_SERIES_STM32MP1) && !defined(SOC_SERIES_STM32WB) && !defined(SOC_SERIES_STM32L5) && !defined(SOC_SERIES_STM32U5) && !defined(SOC_SERIES_STM32H5) && !defined(SOC_SERIES_STM32H7RS) && !defined(SOC_SERIES_STM32N6)
#ifdef SOC_SERIES_STM32F3
    if (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_LBDF))
    {
        UART_INSTANCE_CLEAR_FUNCTION(&(uart->handle), UART_FLAG_LBDF);
    }
#elif defined(UART_FLAG_LBD)
    if (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_LBD))
    {
        UART_INSTANCE_CLEAR_FUNCTION(&(uart->handle), UART_FLAG_LBD);
    }
#endif
#endif
    if (__HAL_UART_GET_FLAG(&(uart->handle), UART_FLAG_CTS))
    {
        UART_INSTANCE_CLEAR_FUNCTION(&(uart->handle), UART_FLAG_CTS);
    }
#endif /* HAL_VERSION_MAIN == 2U */
}

#if defined(BSP_USING_UART1)
void USART1_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    uart_isr(&(uart_obj[UART1_INDEX].serial));

    /* leave interrupt */
    rt_interrupt_leave();
}
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART1_RX_USING_DMA)
void UART1_DMA_RX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART1_INDEX].dma_rx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART1_RX_USING_DMA) */
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART1_TX_USING_DMA)
void UART1_DMA_TX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART1_INDEX].dma_tx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART1_TX_USING_DMA) */
#endif /* BSP_USING_UART1 */

#if defined(BSP_USING_UART2)
void USART2_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    uart_isr(&(uart_obj[UART2_INDEX].serial));

    /* leave interrupt */
    rt_interrupt_leave();
}
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART2_RX_USING_DMA)
void UART2_DMA_RX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART2_INDEX].dma_rx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART2_RX_USING_DMA) */
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART2_TX_USING_DMA)
void UART2_DMA_TX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART2_INDEX].dma_tx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART2_TX_USING_DMA) */
#endif /* BSP_USING_UART2 */

#if defined(BSP_USING_UART3)
void USART3_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    uart_isr(&(uart_obj[UART3_INDEX].serial));

    /* leave interrupt */
    rt_interrupt_leave();
}
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART3_RX_USING_DMA)
void UART3_DMA_RX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART3_INDEX].dma_rx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(BSP_UART_USING_DMA_RX) && defined(BSP_UART3_RX_USING_DMA) */
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART3_TX_USING_DMA)
void UART3_DMA_TX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART3_INDEX].dma_tx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(BSP_UART_USING_DMA_TX) && defined(BSP_UART3_TX_USING_DMA) */
#endif /* BSP_USING_UART3*/

#if defined(BSP_USING_UART4)
void UART4_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    uart_isr(&(uart_obj[UART4_INDEX].serial));

    /* leave interrupt */
    rt_interrupt_leave();
}
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART4_RX_USING_DMA)
void UART4_DMA_RX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART4_INDEX].dma_rx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(BSP_UART_USING_DMA_RX) && defined(BSP_UART4_RX_USING_DMA) */

#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART4_TX_USING_DMA)
void UART4_DMA_TX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART4_INDEX].dma_tx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(BSP_UART_USING_DMA_TX) && defined(BSP_UART4_TX_USING_DMA) */
#endif /* BSP_USING_UART4*/

#if defined(BSP_USING_UART5)
void UART5_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    uart_isr(&(uart_obj[UART5_INDEX].serial));

    /* leave interrupt */
    rt_interrupt_leave();
}
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART5_RX_USING_DMA)
void UART5_DMA_RX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART5_INDEX].dma_rx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART5_RX_USING_DMA) */
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART5_TX_USING_DMA)
void UART5_DMA_TX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART5_INDEX].dma_tx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART5_TX_USING_DMA) */
#endif /* BSP_USING_UART5*/

#if defined(BSP_USING_UART6)
void USART6_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    uart_isr(&(uart_obj[UART6_INDEX].serial));

    /* leave interrupt */
    rt_interrupt_leave();
}
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART6_RX_USING_DMA)
void UART6_DMA_RX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART6_INDEX].dma_rx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART6_RX_USING_DMA) */
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART6_TX_USING_DMA)
void UART6_DMA_TX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART6_INDEX].dma_tx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART6_TX_USING_DMA) */
#endif /* BSP_USING_UART6*/

#if defined(BSP_USING_UART7)
void UART7_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    uart_isr(&(uart_obj[UART7_INDEX].serial));

    /* leave interrupt */
    rt_interrupt_leave();
}
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART7_RX_USING_DMA)
void UART7_DMA_RX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART7_INDEX].dma_rx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART7_RX_USING_DMA) */
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART7_TX_USING_DMA)
void UART7_DMA_TX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART7_INDEX].dma_tx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART7_TX_USING_DMA) */
#endif /* BSP_USING_UART7*/

#if defined(BSP_USING_UART8)
void UART8_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    uart_isr(&(uart_obj[UART8_INDEX].serial));

    /* leave interrupt */
    rt_interrupt_leave();
}
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART8_RX_USING_DMA)
void UART8_DMA_RX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART8_INDEX].dma_rx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART8_RX_USING_DMA) */
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_UART8_TX_USING_DMA)
void UART8_DMA_TX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[UART8_INDEX].dma_tx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_UART8_TX_USING_DMA) */
#endif /* BSP_USING_UART8*/

#if defined(BSP_USING_LPUART1)
void LPUART1_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    uart_isr(&(uart_obj[LPUART1_INDEX].serial));

    /* leave interrupt */
    rt_interrupt_leave();
}
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_LPUART1_RX_USING_DMA)
void LPUART1_DMA_RX_IRQHandler(void)
{
    /* enter interrupt */
    rt_interrupt_enter();

    HAL_DMA_IRQHandler(&uart_obj[LPUART1_INDEX].dma_rx.handle);

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif /* defined(RT_SERIAL_USING_DMA) && defined(BSP_LPUART1_RX_USING_DMA) */
#endif /* BSP_USING_LPUART1*/

#if defined(SOC_SERIES_STM32G0)
#if defined(BSP_USING_UART2)
#if defined(STM32G0B1xx) || defined(STM32G0C1xx)
void USART2_LPUART2_IRQHandler(void)
{
    USART2_IRQHandler();
}
#endif /* defined(STM32G0B1xx) || defined(STM32G0C1xx) */
#endif /* defined(BSP_USING_UART2) */
#if defined(BSP_USING_UART3) || defined(BSP_USING_UART4) || defined(BSP_USING_UART5) || defined(BSP_USING_UART6) || defined(BSP_USING_LPUART1)
#if defined(STM32G070xx)
void USART3_4_IRQHandler(void)
#elif defined(STM32G071xx) || defined(STM32G081xx)
void USART3_4_LPUART1_IRQHandler(void)
#elif defined(STM32G0B0xx)
void USART3_4_5_6_IRQHandler(void)
#elif defined(STM32G0B1xx) || defined(STM32G0C1xx)
void USART3_4_5_6_LPUART1_IRQHandler(void)
#endif /* defined(STM32G070xx) */
{
#if defined(BSP_USING_UART3)
    USART3_IRQHandler();
#endif
#if defined(BSP_USING_UART4)
    UART4_IRQHandler();
#endif
#if defined(BSP_USING_UART5)
    UART5_IRQHandler();
#endif
#if defined(BSP_USING_UART6)
    USART6_IRQHandler();
#endif
#if defined(BSP_USING_LPUART1)
    LPUART1_IRQHandler();
#endif
}
#endif /* defined(BSP_USING_UART3) || defined(BSP_USING_UART4) || defined(BSP_USING_UART5) || defined(BSP_USING_UART6) */
#if defined(RT_SERIAL_USING_DMA)
void UART_DMA_RX_TX_IRQHandler(void)
{
#if defined(BSP_USING_UART1) && defined(BSP_UART1_TX_USING_DMA)
    UART1_DMA_TX_IRQHandler();
#endif
#if defined(BSP_USING_UART1) && defined(BSP_UART1_RX_USING_DMA)
    UART1_DMA_RX_IRQHandler();
#endif
#if defined(BSP_USING_UART2) && defined(BSP_UART2_TX_USING_DMA)
    UART2_DMA_TX_IRQHandler();
#endif
#if defined(BSP_USING_UART2) && defined(BSP_UART2_RX_USING_DMA)
    UART2_DMA_RX_IRQHandler();
#endif
}
#endif /* defined(RT_SERIAL_USING_DMA) */
#endif /* defined(SOC_SERIES_STM32G0) */

static void stm32_uart_get_config(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
#ifdef BSP_USING_UART1
    uart_obj[UART1_INDEX].serial.config = config;
    uart_obj[UART1_INDEX].uart_dma_flag = 0;

    uart_obj[UART1_INDEX].serial.config.rx_bufsz = BSP_UART1_RX_BUFSIZE;
    uart_obj[UART1_INDEX].serial.config.tx_bufsz = BSP_UART1_TX_BUFSIZE;

#ifdef BSP_UART1_RX_USING_DMA
    uart_obj[UART1_INDEX].serial.config.dma_ping_bufsz = BSP_UART1_DMA_PING_BUFSIZE;
    uart_obj[UART1_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_RX;
    static const struct stm32_dma_config uart1_dma_rx = UART1_DMA_RX_CONFIG;
    uart_config[UART1_INDEX].dma_rx = &uart1_dma_rx;
#endif

#ifdef BSP_UART1_TX_USING_DMA
    uart_obj[UART1_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_TX;
    static const struct stm32_dma_config uart1_dma_tx = UART1_DMA_TX_CONFIG;
    uart_config[UART1_INDEX].dma_tx = &uart1_dma_tx;
#endif
#endif

#ifdef BSP_USING_UART2
    uart_obj[UART2_INDEX].serial.config = config;
    uart_obj[UART2_INDEX].uart_dma_flag = 0;

    uart_obj[UART2_INDEX].serial.config.rx_bufsz = BSP_UART2_RX_BUFSIZE;
    uart_obj[UART2_INDEX].serial.config.tx_bufsz = BSP_UART2_TX_BUFSIZE;

#ifdef BSP_UART2_RX_USING_DMA
    uart_obj[UART2_INDEX].serial.config.dma_ping_bufsz = BSP_UART2_DMA_PING_BUFSIZE;
    uart_obj[UART2_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_RX;
    static const struct stm32_dma_config uart2_dma_rx = UART2_DMA_RX_CONFIG;
    uart_config[UART2_INDEX].dma_rx = &uart2_dma_rx;
#endif

#ifdef BSP_UART2_TX_USING_DMA
    uart_obj[UART2_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_TX;
    static const struct stm32_dma_config uart2_dma_tx = UART2_DMA_TX_CONFIG;
    uart_config[UART2_INDEX].dma_tx = &uart2_dma_tx;
#endif
#endif

#ifdef BSP_USING_UART3
    uart_obj[UART3_INDEX].serial.config = config;
    uart_obj[UART3_INDEX].uart_dma_flag = 0;

    uart_obj[UART3_INDEX].serial.config.rx_bufsz = BSP_UART3_RX_BUFSIZE;
    uart_obj[UART3_INDEX].serial.config.tx_bufsz = BSP_UART3_TX_BUFSIZE;

#ifdef BSP_UART3_RX_USING_DMA
    uart_obj[UART3_INDEX].serial.config.dma_ping_bufsz = BSP_UART3_DMA_PING_BUFSIZE;
    uart_obj[UART3_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_RX;
    static const struct stm32_dma_config uart3_dma_rx = UART3_DMA_RX_CONFIG;
    uart_config[UART3_INDEX].dma_rx = &uart3_dma_rx;
#endif

#ifdef BSP_UART3_TX_USING_DMA
    uart_obj[UART3_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_TX;
    static const struct stm32_dma_config uart3_dma_tx = UART3_DMA_TX_CONFIG;
    uart_config[UART3_INDEX].dma_tx = &uart3_dma_tx;
#endif
#endif

#ifdef BSP_USING_UART4
    uart_obj[UART4_INDEX].serial.config = config;
    uart_obj[UART4_INDEX].uart_dma_flag = 0;

    uart_obj[UART4_INDEX].serial.config.rx_bufsz = BSP_UART4_RX_BUFSIZE;
    uart_obj[UART4_INDEX].serial.config.tx_bufsz = BSP_UART4_TX_BUFSIZE;

#ifdef BSP_UART4_RX_USING_DMA
    uart_obj[UART4_INDEX].serial.config.dma_ping_bufsz = BSP_UART4_DMA_PING_BUFSIZE;
    uart_obj[UART4_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_RX;
    static const struct stm32_dma_config uart4_dma_rx = UART4_DMA_RX_CONFIG;
    uart_config[UART4_INDEX].dma_rx = &uart4_dma_rx;
#endif

#ifdef BSP_UART4_TX_USING_DMA
    uart_obj[UART4_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_TX;
    static const struct stm32_dma_config uart4_dma_tx = UART4_DMA_TX_CONFIG;
    uart_config[UART4_INDEX].dma_tx = &uart4_dma_tx;
#endif
#endif

#ifdef BSP_USING_UART5
    uart_obj[UART5_INDEX].serial.config = config;
    uart_obj[UART5_INDEX].uart_dma_flag = 0;

    uart_obj[UART5_INDEX].serial.config.rx_bufsz = BSP_UART5_RX_BUFSIZE;
    uart_obj[UART5_INDEX].serial.config.tx_bufsz = BSP_UART5_TX_BUFSIZE;

#ifdef BSP_UART5_RX_USING_DMA
    uart_obj[UART5_INDEX].serial.config.dma_ping_bufsz = BSP_UART5_DMA_PING_BUFSIZE;
    uart_obj[UART5_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_RX;
    static const struct stm32_dma_config uart5_dma_rx = UART5_DMA_RX_CONFIG;
    uart_config[UART5_INDEX].dma_rx = &uart5_dma_rx;
#endif

#ifdef BSP_UART5_TX_USING_DMA
    uart_obj[UART5_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_TX;
    static const struct stm32_dma_config uart5_dma_tx = UART5_DMA_TX_CONFIG;
    uart_config[UART5_INDEX].dma_tx = &uart5_dma_tx;
#endif
#endif

#ifdef BSP_USING_UART6
    uart_obj[UART6_INDEX].serial.config = config;
    uart_obj[UART6_INDEX].uart_dma_flag = 0;

    uart_obj[UART6_INDEX].serial.config.rx_bufsz = BSP_UART6_RX_BUFSIZE;
    uart_obj[UART6_INDEX].serial.config.tx_bufsz = BSP_UART6_TX_BUFSIZE;

#ifdef BSP_UART6_RX_USING_DMA
    uart_obj[UART6_INDEX].serial.config.dma_ping_bufsz = BSP_UART6_DMA_PING_BUFSIZE;
    uart_obj[UART6_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_RX;
    static const struct stm32_dma_config uart6_dma_rx = UART6_DMA_RX_CONFIG;
    uart_config[UART6_INDEX].dma_rx = &uart6_dma_rx;
#endif

#ifdef BSP_UART6_TX_USING_DMA
    uart_obj[UART6_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_TX;
    static const struct stm32_dma_config uart6_dma_tx = UART6_DMA_TX_CONFIG;
    uart_config[UART6_INDEX].dma_tx = &uart6_dma_tx;
#endif
#endif

#ifdef BSP_USING_UART7
    uart_obj[UART7_INDEX].serial.config = config;
    uart_obj[UART7_INDEX].uart_dma_flag = 0;

    uart_obj[UART7_INDEX].serial.config.rx_bufsz = BSP_UART7_RX_BUFSIZE;
    uart_obj[UART7_INDEX].serial.config.tx_bufsz = BSP_UART7_TX_BUFSIZE;

#ifdef BSP_UART7_RX_USING_DMA
    uart_obj[UART7_INDEX].serial.config.dma_ping_bufsz = BSP_UART7_DMA_PING_BUFSIZE;
    uart_obj[UART7_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_RX;
    static const struct stm32_dma_config uart7_dma_rx = UART7_DMA_RX_CONFIG;
    uart_config[UART7_INDEX].dma_rx = &uart7_dma_rx;
#endif

#ifdef BSP_UART7_TX_USING_DMA
    uart_obj[UART7_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_TX;
    static const struct stm32_dma_config uart7_dma_tx = UART7_DMA_TX_CONFIG;
    uart_config[UART7_INDEX].dma_tx = &uart7_dma_tx;
#endif
#endif

#ifdef BSP_USING_UART8
    uart_obj[UART8_INDEX].serial.config = config;
    uart_obj[UART8_INDEX].uart_dma_flag = 0;

    uart_obj[UART8_INDEX].serial.config.rx_bufsz = BSP_UART8_RX_BUFSIZE;
    uart_obj[UART8_INDEX].serial.config.tx_bufsz = BSP_UART8_TX_BUFSIZE;

#ifdef BSP_UART8_RX_USING_DMA
    uart_obj[UART8_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_RX;
    static const struct stm32_dma_config uart8_dma_rx = UART8_DMA_RX_CONFIG;
    uart_config[UART8_INDEX].dma_rx = &uart8_dma_rx;
#endif

#ifdef BSP_UART8_TX_USING_DMA
    uart_obj[UART8_INDEX].serial.config.dma_ping_bufsz = BSP_UART8_DMA_PING_BUFSIZE;
    uart_obj[UART8_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_TX;
    static const struct stm32_dma_config uart8_dma_tx = UART8_DMA_TX_CONFIG;
    uart_config[UART8_INDEX].dma_tx = &uart8_dma_tx;
#endif
#endif

#ifdef BSP_USING_LPUART1
    uart_obj[LPUART1_INDEX].serial.config = config;
    uart_obj[LPUART1_INDEX].uart_dma_flag = 0;

    uart_obj[LPUART1_INDEX].serial.config.rx_bufsz = BSP_LPUART1_RX_BUFSIZE;
    uart_obj[LPUART1_INDEX].serial.config.tx_bufsz = BSP_LPUART1_TX_BUFSIZE;

#ifdef BSP_LPUART1_RX_USING_DMA
    uart_obj[LPUART1_INDEX].serial.config.dma_ping_bufsz = BSP_LPUART1_DMA_PING_BUFSIZE;
    uart_obj[LPUART1_INDEX].uart_dma_flag |= RT_DEVICE_FLAG_DMA_RX;
    static const struct stm32_dma_config lpuart1_dma_rx = LPUART1_DMA_CONFIG;
    uart_config[LPUART1_INDEX].dma_rx = &lpuart1_dma_rx;
#endif
#endif
}

#if defined(RT_SERIAL_USING_DMA) && !defined(STM32_UART_NO_DMA)
static rt_err_t stm32_uart_dma_config(struct rt_serial_device *serial, rt_ubase_t flag)
{
    DMA_HandleTypeDef *DMA_Handle;
    const struct stm32_dma_config *dma_config;
    struct stm32_uart *uart;
    enum rt_serial_rx_dma_event_mode event_mode;

    RT_ASSERT(serial != RT_NULL);
    RT_ASSERT(flag == RT_DEVICE_FLAG_DMA_TX || flag == RT_DEVICE_FLAG_DMA_RX);
    uart = rt_container_of(serial, struct stm32_uart, serial);

    if (RT_DEVICE_FLAG_DMA_RX == flag)
    {
        DMA_Handle = &uart->dma_rx.handle;
        dma_config = uart->config->dma_rx;
        if (stm32_uart_resolve_rx_dma_event_mode(serial->config.rx_dma_event_mode, &event_mode) != RT_EOK)
        {
            LOG_E("%s invalid uart dma rx event mode", uart->config->name);
            return -RT_EINVAL;
        }
    }
    else /* RT_DEVICE_FLAG_DMA_TX == flag */
    {
        DMA_Handle = &uart->dma_tx.handle;
        dma_config = uart->config->dma_tx;
    }
    LOG_D("%s dma config start", uart->config->name);

    if (RT_DEVICE_FLAG_DMA_RX == flag)
    {
        if (stm32_dma_setup(DMA_Handle,
                            &(uart->handle),
                            &uart->handle.hdmarx,
                            dma_config) != RT_EOK)
        {
            LOG_E("%s dma rx config failed", uart->config->name);
            return -RT_ERROR;
        }
    }
    else if (RT_DEVICE_FLAG_DMA_TX == flag)
    {
        if (stm32_dma_setup(DMA_Handle,
                            &(uart->handle),
                            &uart->handle.hdmatx,
                            dma_config) != RT_EOK)
        {
            LOG_E("%s dma tx config failed", uart->config->name);
            return -RT_ERROR;
        }
    }

    /* enable interrupt */
    if (flag == RT_DEVICE_FLAG_DMA_RX)
    {
        rt_uint8_t *ptr = NULL;
        rt_hw_serial_control_isr(serial, RT_HW_SERIAL_CTRL_GET_DMA_PING_BUF, (void *)&ptr);

        /* Start DMA transfer */
        if (HAL_UART_Receive_DMA(&(uart->handle), ptr, serial->config.dma_ping_bufsz) != HAL_OK)
        {
            /* Transfer error in reception process */
            LOG_E("%s uart dma rx start failed", uart->config->name);
            if (stm32_dma_deinit(DMA_Handle, dma_config, RT_FALSE) != RT_EOK)
            {
                LOG_E("%s uart dma rx rollback failed", uart->config->name);
            }
            uart->handle.hdmarx = RT_NULL;
            DMA_Handle->Parent = RT_NULL;
            return -RT_ERROR;
        }
        stm32_uart_configure_rx_dma_events(DMA_Handle, event_mode);
        CLEAR_BIT(uart->handle.Instance->CR3, USART_CR3_EIE);
        __HAL_UART_ENABLE_IT(&(uart->handle), UART_IT_IDLE);
    }

    HAL_NVIC_SetPriority(uart->config->irq_type, 1, 0);
    HAL_NVIC_EnableIRQ(uart->config->irq_type);

    LOG_D("%s dma %s instance: %x", uart->config->name, flag == RT_DEVICE_FLAG_DMA_RX ? "RX" : "TX", DMA_Handle->Instance);
    LOG_D("%s dma config done", uart->config->name);

    return RT_EOK;
}

/**
  * @brief  UART error callbacks
  * @param  huart: UART handle
  * @note   This example shows a simple way to report transfer error, and you can
  *         add your own implementation.
  * @retval None
  */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    RT_ASSERT(huart != NULL);
    struct stm32_uart *uart = (struct stm32_uart *)huart;
    LOG_D("%s: %s %d\n", __FUNCTION__, uart->config->name, huart->ErrorCode);
    UNUSED(uart);
    if (uart->error_indicate != RT_NULL)
    {
        uart->error_indicate(&uart->serial.parent, huart->ErrorCode);
    }
    stm32_uart_rs485_try_rx(uart);
}

/**
  * @brief  Rx Transfer completed callback
  * @param  huart: UART handle
  * @note   This example shows a simple way to report end of DMA Rx transfer, and
  *         you can add your own implementation.
  * @retval None
  */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    struct stm32_uart *uart;
    RT_ASSERT(huart != NULL);
    uart = (struct stm32_uart *)huart;
    dma_recv_isr(&uart->serial, UART_RX_DMA_IT_TC_FLAG);
}

/**
  * @brief  Rx Half transfer completed callback
  * @param  huart: UART handle
  * @note   This example shows a simple way to report end of DMA Rx Half transfer,
  *         and you can add your own implementation.
  * @retval None
  */
void HAL_UART_RxHalfCpltCallback(UART_HandleTypeDef *huart)
{
    struct stm32_uart *uart;
    RT_ASSERT(huart != NULL);
    uart = (struct stm32_uart *)huart;
    dma_recv_isr(&uart->serial, UART_RX_DMA_IT_HT_FLAG);
}

/**
  * @brief  HAL_UART_TxCpltCallback
  * @param  huart: UART handle
  * @note   This callback can be called by two functions, first in UART_EndTransmit_IT when
  *         UART Tx complete and second in UART_DMATransmitCplt function in DMA Circular mode.
  * @retval None
  */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    struct stm32_uart *uart;
    struct rt_serial_device *serial;
    rt_size_t trans_total_index;
    rt_base_t level;

    RT_ASSERT(huart != NULL);
    uart = (struct stm32_uart *)huart;
    serial = &uart->serial;
    RT_ASSERT(serial != RT_NULL);

    level = rt_hw_interrupt_disable();
    trans_total_index = __HAL_DMA_GET_COUNTER(&(uart->dma_tx.handle));
    rt_hw_interrupt_enable(level);

    if (trans_total_index)
    {
        return;
    }

    rt_hw_serial_isr(serial, RT_SERIAL_EVENT_TX_DMADONE);
    stm32_uart_rs485_try_rx(uart);
}
#endif /* RT_SERIAL_USING_DMA */

static const struct rt_uart_ops stm32_uart_ops = {
    .configure = stm32_configure,
    .control = stm32_control,
    .putc = stm32_putc,
    .getc = stm32_getc,
    .transmit = stm32_transmit
};

int rt_hw_usart_init(void)
{
    rt_err_t result = 0;
    rt_size_t obj_num = sizeof(uart_obj) / sizeof(struct stm32_uart);

    stm32_uart_get_config();
    for (rt_uint32_t i = 0; i < obj_num; i++)
    {
        /* init UART object */
        uart_obj[i].config = &uart_config[i];
        uart_obj[i].serial.ops = &stm32_uart_ops;
        stm32_uart_rs485_pin_init(&uart_obj[i]);
        /* register UART device */
        result = rt_hw_serial_register(&uart_obj[i].serial,
                                       uart_obj[i].config->name,
                                       RT_DEVICE_FLAG_RDWR,
                                       NULL);
        RT_ASSERT(result == RT_EOK);
    }

    return result;
}

#endif /* RT_USING_SERIAL_V2 */
