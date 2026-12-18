/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.scuart"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

enum
{
    SCUART_START = -1,
#if defined(BSP_USING_SCUART0)
    SCUART0_IDX,
#endif
#if defined(BSP_USING_SCUART1)
    SCUART1_IDX,
#endif
#if defined(BSP_USING_SCUART2)
    SCUART2_IDX,
#endif
    SCUART_CNT
};

/* Types / Structures ---------------------------------------------------------*/
struct nu_scuart
{
    rt_serial_t dev;
    const struct nu_module m_module;
};
typedef struct nu_scuart *nu_scuart_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_scuart_configure(struct rt_serial_device *serial,
                                    struct serial_configure *cfg);
static rt_err_t nu_scuart_control(struct rt_serial_device *serial, int cmd,
                                  void *arg);
static int nu_scuart_send(struct rt_serial_device *serial, char c);
static int nu_scuart_receive(struct rt_serial_device *serial);
static void nu_scuart_isr(nu_scuart_t psNuSCUart);

/* Static Variables ----------------------------------------------------------*/
static const struct rt_uart_ops nu_scuart_ops = {
    .configure = nu_scuart_configure,
    .control = nu_scuart_control,
    .putc = nu_scuart_send,
    .getc = nu_scuart_receive,
    .dma_transmit = RT_NULL /* not support DMA mode */
};

static const struct serial_configure nu_scuart_default_config =
    RT_SERIAL_CONFIG_DEFAULT;

static struct nu_scuart nu_scuart_arr[] = {
#if defined(BSP_USING_SCUART0)
    {
        .m_module = {
            .name = "scuart0",
            .base = SC0,
            .eIRQn = SC0_IRQn,
            .RstId = SC0_RST,
            .ModId = SC0_MODULE,
        },
    },
#endif
#if defined(BSP_USING_SCUART1)
    {
        .m_module = {
            .name = "scuart1",
            .base = SC1,
            .eIRQn = SC1_IRQn,
            .RstId = SC1_RST,
            .ModId = SC1_MODULE,
        },
    },
#endif
#if defined(BSP_USING_SCUART2)
    {
        .m_module = {
            .name = "scuart2",
            .base = SC2,
            .eIRQn = SC2_IRQn,
            .RstId = SC2_RST,
            .ModId = SC2_MODULE,
        },
    },
#endif
}; /* scuart nu_scuart */

/* Functions Implementation --------------------------------------------------*/
#define DEFINE_SCUART_IRQ_HANDLER(_idx)                    \
    void SC##_idx##_IRQHandler(void)                       \
    {                                                      \
        rt_interrupt_enter();                              \
        nu_scuart_isr(&nu_scuart_arr[SCUART##_idx##_IDX]); \
        rt_interrupt_leave();                              \
    }

#if defined(BSP_USING_SCUART0)
DEFINE_SCUART_IRQ_HANDLER(0)
#endif
#if defined(BSP_USING_SCUART1)
DEFINE_SCUART_IRQ_HANDLER(1)
#endif
#if defined(BSP_USING_SCUART2)
DEFINE_SCUART_IRQ_HANDLER(2)
#endif

/**
 * All SCUART interrupt service routine
 */
static void nu_scuart_isr(nu_scuart_t psNuSCUart)
{
    /* Handle RX event */
    if (SCUART_GET_INT_FLAG((SC_T *)psNuSCUart->m_module.base, SC_INTSTS_RXTOIF_Msk) ||
        SCUART_GET_INT_FLAG((SC_T *)psNuSCUart->m_module.base, SC_INTSTS_RDAIF_Msk))
    {
        rt_hw_serial_isr(&psNuSCUart->dev, RT_SERIAL_EVENT_RX_IND);

        // RDA is the only interrupt enabled in this driver, this status bit
        // automatically cleared after Rx FIFO empty. So no need to clear interrupt
        // status here.
        SCUART_CLR_INT_FLAG((SC_T *)psNuSCUart->m_module.base, SC_INTSTS_RXTOIF_Msk);
    }
}

/**
 * Configure scuart port
 */
static rt_err_t nu_scuart_configure(struct rt_serial_device *serial,
                                    struct serial_configure *cfg)
{
    rt_err_t ret = RT_EOK;
    rt_uint32_t scuart_word_len = 0;
    rt_uint32_t scuart_stop_bit = 0;
    rt_uint32_t scuart_parity = 0;
    nu_scuart_t psNuSCUart = (nu_scuart_t)serial;
    RT_ASSERT(psNuSCUart != RT_NULL);

    /* Check baud rate */
    RT_ASSERT(cfg->baud_rate != 0);

    /* Check word len */
    switch (cfg->data_bits)
    {
    case DATA_BITS_5:
        scuart_word_len = SCUART_CHAR_LEN_5;
        break;

    case DATA_BITS_6:
        scuart_word_len = SCUART_CHAR_LEN_6;
        break;

    case DATA_BITS_7:
        scuart_word_len = SCUART_CHAR_LEN_7;
        break;

    case DATA_BITS_8:
        scuart_word_len = SCUART_CHAR_LEN_8;
        break;

    default:
        LOG_E("Unsupported data length");
        ret = -RT_EINVAL;
        goto exit_nu_scuart_configure;
    }

    /* Check stop bit */
    switch (cfg->stop_bits)
    {
    case STOP_BITS_1:
        scuart_stop_bit = SCUART_STOP_BIT_1;
        break;

    case STOP_BITS_2:
        scuart_stop_bit = SCUART_STOP_BIT_2;
        break;

    default:
        LOG_E("Unsupported stop bit");
        ret = -RT_EINVAL;
        goto exit_nu_scuart_configure;
    }

    /* Check parity */
    switch (cfg->parity)
    {
    case PARITY_NONE:
        scuart_parity = SCUART_PARITY_NONE;
        break;

    case PARITY_ODD:
        scuart_parity = SCUART_PARITY_ODD;
        break;

    case PARITY_EVEN:
        scuart_parity = SCUART_PARITY_EVEN;
        break;

    default:
        LOG_E("Unsupported parity");
        ret = -RT_EINVAL;
        goto exit_nu_scuart_configure;
    }

    SYS_ResetModule(psNuSCUart->m_module.RstId);

    /* Open SCUART and set SCUART baud rate */
    SCUART_Open((SC_T *)psNuSCUart->m_module.base, cfg->baud_rate);

    /* Set line configuration. */
    SCUART_SetLineConfig((SC_T *)psNuSCUart->m_module.base, 0, scuart_word_len, scuart_parity,
                         scuart_stop_bit);

    /* Enable interrupt. */
    NVIC_EnableIRQ(psNuSCUart->m_module.eIRQn);

exit_nu_scuart_configure:

    if (ret != RT_EOK)
    {
        SCUART_Close((SC_T *)psNuSCUart->m_module.base);
    }

    return ret;
}

/**
 * SCUART interrupt control
 */
static rt_err_t nu_scuart_control(struct rt_serial_device *serial, int cmd,
                                  void *arg)
{
    rt_err_t result = RT_EOK;
    rt_uint32_t flag;
    rt_ubase_t ctrl_arg = (rt_ubase_t)arg;
    nu_scuart_t psNuSCUart = (nu_scuart_t)serial;
    RT_ASSERT(psNuSCUart != RT_NULL);

    switch (cmd)
    {
    case RT_DEVICE_CTRL_CLR_INT:

        if (ctrl_arg == RT_DEVICE_FLAG_INT_RX) /* Disable INT-RX */
        {
            flag = SC_INTEN_RDAIEN_Msk | SC_INTEN_RXTOIEN_Msk;
            SCUART_DISABLE_INT((SC_T *)psNuSCUart->m_module.base, flag);
        }
        break;

    case RT_DEVICE_CTRL_SET_INT:

        if (ctrl_arg == RT_DEVICE_FLAG_INT_RX) /* Enable INT-RX */
        {
            flag = SC_INTEN_RDAIEN_Msk | SC_INTEN_RXTOIEN_Msk;
            SCUART_ENABLE_INT((SC_T *)psNuSCUart->m_module.base, flag);
        }
        break;

    case RT_DEVICE_CTRL_CLOSE:

        /* Disable interrupt. */
        NVIC_DisableIRQ(psNuSCUart->m_module.eIRQn);

        /* Close SCUART port */
        SCUART_Close((SC_T *)psNuSCUart->m_module.base);

        break;

    default:

        result = -RT_EINVAL;
        break;
    }
    return result;
}

/**
 * SCUART put char
 */
static int nu_scuart_send(struct rt_serial_device *serial, char c)
{
    nu_scuart_t psNuSCUart = (nu_scuart_t)serial;
    RT_ASSERT(psNuSCUart != RT_NULL);

    /* Waiting if TX-FIFO is full. */
    while (SCUART_IS_TX_FULL((SC_T *)psNuSCUart->m_module.base));

    /* Put char into TX-FIFO */
    SCUART_WRITE((SC_T *)psNuSCUart->m_module.base, c);

    return 1;
}

/**
 * SCUART get char
 */
static int nu_scuart_receive(struct rt_serial_device *serial)
{
    nu_scuart_t psNuSCUart = (nu_scuart_t)serial;
    RT_ASSERT(psNuSCUart != RT_NULL);

    /* Return failure if RX-FIFO is empty. */
    if (SCUART_GET_RX_EMPTY((SC_T *)psNuSCUart->m_module.base))
    {
        return -1;
    }

    /* Get char from RX-FIFO */
    return SCUART_READ((SC_T *)psNuSCUart->m_module.base);
}

/**
 * Hardware SCUART Initialization
 */
static int rt_hw_scuart_init(void)
{
    int i;
    rt_uint32_t flag;
    rt_err_t ret = RT_EOK;

    for (i = (SCUART_START + 1); i < SCUART_CNT; i++)
    {
        flag = RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX;

        nu_scuart_arr[i].dev.ops = &nu_scuart_ops;
        nu_scuart_arr[i].dev.config = nu_scuart_default_config;

        CLK_EnableModuleClock(nu_scuart_arr[i].m_module.ModId);
        SYS_ResetModule(nu_scuart_arr[i].m_module.RstId);

        ret = rt_hw_serial_register(&nu_scuart_arr[i].dev, nu_scuart_arr[i].m_module.name, flag, RT_NULL);
        RT_ASSERT(ret == RT_EOK);
    }

    return (int)ret;
}
INIT_DEVICE_EXPORT(rt_hw_scuart_init);
