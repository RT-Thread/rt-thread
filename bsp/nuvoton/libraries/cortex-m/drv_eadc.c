/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.eadc"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#if !defined(EADC0) && defined(EADC)
    #define EADC0 EADC
#endif

#define CONFIG_MAX_CHN_NUM  EADC_CH_NUM
#define DEFINE_NU_EADC(_idx)             \
    {                                    \
        .m_module = {                    \
            .name = "eadc" #_idx,       \
            .base = EADC##_idx,          \
        },                               \
        .conv_power = 1,                 \
        .chn_msk = 0,                    \
        .max_chn_num = CONFIG_MAX_CHN_NUM, \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    EADC_START = -1,
#if defined(BSP_USING_EADC0)
    EADC0_IDX,
#endif
#if defined(BSP_USING_EADC1)
    EADC1_IDX,
#endif
#if defined(BSP_USING_EADC2)
    EADC2_IDX,
#endif
    EADC_CNT
};

enum
{
    EADC_CH_0,
    EADC_CH_1,
    EADC_CH_2,
    EADC_CH_3,
    EADC_CH_4,
    EADC_CH_5,
    EADC_CH_6,
    EADC_CH_7,
    EADC_CH_8,
    EADC_CH_9,
    EADC_CH_10,
    EADC_CH_11,
    EADC_CH_12,
    EADC_CH_13,
    EADC_CH_14,
    EADC_CH_15,
    EADC_CH_VBG,        // 16, Band-gap voltage
    EADC_CH_VTEMP,      // 17, Internal Temperature sensor
#if defined(SYS_IVSCTL_AVDDDIV4EN_Msk) 
    EADC_CH_AVDD_DIV4,  // 18, AVDD/4
#endif
    EADC_CH_NUM
};

struct nu_eadc
{
    struct rt_adc_device dev;
    const struct nu_module m_module;
    struct rt_mutex lock;
    rt_uint32_t    conv_power;
    rt_uint32_t    chn_msk;
    rt_uint32_t    max_chn_num;
};
typedef struct nu_eadc *nu_eadc_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_eadc_enabled(struct rt_adc_device *device, rt_int8_t channel, rt_bool_t enabled);
static rt_err_t nu_eadc_convert(struct rt_adc_device *device, rt_int8_t channel, rt_uint32_t *value);
static rt_uint8_t nu_eadc_get_resolution(struct rt_adc_device *device);
static rt_int16_t nu_eadc_get_vref(struct rt_adc_device *device);

/* Static Variables ----------------------------------------------------------*/
static struct nu_eadc nu_eadc_arr [] =
{
#if defined(BSP_USING_EADC0)
    DEFINE_NU_EADC(0),
#endif
#if defined(BSP_USING_EADC1)
    DEFINE_NU_EADC(1),
#endif
#if defined(BSP_USING_EADC2)
    DEFINE_NU_EADC(2),
#endif
};

static const struct rt_adc_ops nu_adc_ops =
{
    .enabled = nu_eadc_enabled,
    .convert = nu_eadc_convert,
    .get_resolution = nu_eadc_get_resolution,
    .get_vref = nu_eadc_get_vref
};
typedef struct rt_adc_ops *rt_adc_ops_t;

static rt_uint32_t s_u32BuiltInBandGapValue = 0;

/* Functions Implementation --------------------------------------------------*/
static rt_uint8_t nu_eadc_get_resolution(struct rt_adc_device *device)
{
    return 12; /* 12-bit */
}

static rt_err_t nu_eadc_enabled(struct rt_adc_device *device, rt_int8_t channel, rt_bool_t enabled)
{
    nu_eadc_t psNuEADC = (nu_eadc_t)device;

    RT_ASSERT(device);

    if (channel < 0 || (rt_uint32_t)channel >= psNuEADC->max_chn_num)
        return -RT_EINVAL;

    if (enabled)
    {
        if (psNuEADC->chn_msk == 0)
        {
            EADC_Open((EADC_T *)psNuEADC->m_module.base, EADC_CTL_DIFFEN_SINGLE_END);
        }

        switch (channel)
        {
        #if defined(SYS_IVSCTL_AVDDDIV4EN_Msk) 
        case EADC_CH_AVDD_DIV4:
            /* Enable AVDD/4 */
            SYS->IVSCTL |= SYS_IVSCTL_AVDDDIV4EN_Msk;
            break;
        #endif

        #if defined(SYS_VREFCTL_VBGFEN_Msk) 
        case EADC_CH_VBG:
            /* Force to enable internal voltage band-gap. */
            SYS->VREFCTL |= SYS_VREFCTL_VBGFEN_Msk;
            break;
        #endif

        case EADC_CH_VTEMP:
            /* Enable temperature sensor */
            SYS->IVSCTL |= SYS_IVSCTL_VTEMPEN_Msk;
            break;

        default:
            break;
        }

        psNuEADC->chn_msk |= (0x1 << channel);
    }
    else
    {
        psNuEADC->chn_msk &= ~(0x1 << channel);

        switch (channel)
        {
        #if defined(SYS_IVSCTL_AVDDDIV4EN_Msk) 
        case EADC_CH_AVDD_DIV4:
            /* Disable AVDD/4 */
            SYS->IVSCTL &= ~SYS_IVSCTL_AVDDDIV4EN_Msk;
            break;
        #endif

        #if defined(SYS_VREFCTL_VBGFEN_Msk) 
        case EADC_CH_VBG:
            /* Force to enable internal voltage band-gap. */
            SYS->VREFCTL &= ~SYS_VREFCTL_VBGFEN_Msk;
            break;
        #endif

        case EADC_CH_VTEMP:
            /* Disable temperature sensor */
            SYS->IVSCTL &= ~SYS_IVSCTL_VTEMPEN_Msk;
            break;

        default:
            break;
        }

        if (psNuEADC->chn_msk == 0)
        {
            EADC_Close((EADC_T *)psNuEADC->m_module.base);
        }
    }

    return RT_EOK;
}

static rt_uint32_t _eadc_convert(nu_eadc_t psNuEADC, rt_uint32_t channel)
{
#define CONFIG_CONV_INTSEL             0
#define CONFIG_EXT_SMPL_TIME           0xff

#if defined(EADC_MCTL1_ACU_Pos)
    #define CONFIG_SMPL_MODULE_ACU_TIMES   (psNuEADC->conv_power << EADC_MCTL1_ACU_Pos)
#endif

    rt_uint32_t u32ConvValue = 0xFFFFFFFFU, u32ModuleNum;
    rt_uint32_t timeout = 100000U;

    if (nu_eadc_enabled((struct rt_adc_device *)psNuEADC, (rt_int8_t)channel, RT_TRUE) != RT_EOK)
    {
        return 0xFFFFFFFFU;
    }

    u32ModuleNum = channel;

    /* Configure the sample module for analog input channel and software trigger source. */
    EADC_ConfigSampleModule((EADC_T *)psNuEADC->m_module.base, u32ModuleNum, EADC_SOFTWARE_TRIGGER, channel);

    /* Set sample module external sampling time to 0xFF */
    EADC_SetExtendSampleTime((EADC_T *)psNuEADC->m_module.base, u32ModuleNum, CONFIG_EXT_SMPL_TIME);

    #if defined(CONFIG_SMPL_MODULE_ACU_TIMES)
    /* Enable Accumulate feature */
    EADC_ENABLE_ACU((EADC_T *)psNuEADC->m_module.base, u32ModuleNum, CONFIG_SMPL_MODULE_ACU_TIMES);

    /* Enable Average feature */
    EADC_ENABLE_AVG((EADC_T *)psNuEADC->m_module.base, u32ModuleNum);
    #endif

    /* Clear the A/D ADINT0 interrupt flag for safe */
    EADC_CLR_INT_FLAG((EADC_T *)psNuEADC->m_module.base, EADC_STATUS2_ADIF0_Msk);

    /* Enable the sample module interrupt. */
    EADC_ENABLE_INT((EADC_T *)psNuEADC->m_module.base, (1U << CONFIG_CONV_INTSEL));
    EADC_ENABLE_SAMPLE_MODULE_INT((EADC_T *)psNuEADC->m_module.base, CONFIG_CONV_INTSEL, (1U << u32ModuleNum));

    EADC_START_CONV((EADC_T *)psNuEADC->m_module.base, (1U << u32ModuleNum));
    while (EADC_GET_INT_FLAG((EADC_T *)psNuEADC->m_module.base, (1U << CONFIG_CONV_INTSEL)) == 0)
    {
        if (--timeout == 0U)
        {
            break;
        }
    }

    /* Disable the sample module interrupt. */
    EADC_DISABLE_SAMPLE_MODULE_INT((EADC_T *)psNuEADC->m_module.base, CONFIG_CONV_INTSEL, (1U << u32ModuleNum));
    EADC_DISABLE_INT((EADC_T *)psNuEADC->m_module.base, (1U << CONFIG_CONV_INTSEL));
    EADC_CLR_INT_FLAG((EADC_T *)psNuEADC->m_module.base, EADC_STATUS2_ADIF0_Msk);

    #if defined(CONFIG_SMPL_MODULE_ACU_TIMES)
    /* Disable Average feature */
    EADC_DISABLE_AVG((EADC_T *)psNuEADC->m_module.base, u32ModuleNum);

    /* Disable Accumulate feature */
    EADC_DISABLE_ACU((EADC_T *)psNuEADC->m_module.base, u32ModuleNum);
    #endif

    if (timeout > 0U)
    {
        u32ConvValue = EADC_GET_CONV_DATA((EADC_T *)psNuEADC->m_module.base, u32ModuleNum);
    }

    LOG_D("u32ConvValue: %08x", u32ConvValue);

    return u32ConvValue;
}

static rt_int16_t nu_eadc_get_vref(struct rt_adc_device *device)
{
    nu_eadc_t psNuEADC = (nu_eadc_t)device;
    rt_uint32_t u32VBG;
    rt_bool_t was_enabled;

    RT_ASSERT(device);

    was_enabled = (psNuEADC->chn_msk & (1U << EADC_CH_VBG)) ? RT_TRUE : RT_FALSE;
    if (rt_mutex_take(&psNuEADC->lock, RT_WAITING_FOREVER) != RT_EOK)
    {
        return -RT_EBUSY;
    }
    u32VBG = _eadc_convert(psNuEADC, EADC_CH_VBG); /* VBG Channel */
    if (!was_enabled)
    {
        nu_eadc_enabled(device, EADC_CH_VBG, RT_FALSE);
    }
    rt_mutex_release(&psNuEADC->lock);

    if (u32VBG == 0U || u32VBG == 0xFFFFFFFFU || s_u32BuiltInBandGapValue == 0U)
    {
        return -RT_ERROR;
    }

    /* Use Conversion result of Band-gap to calculating AVdd */
    /*
      u16Vref    s_u32BuiltInBandGapValue
    ---------- = -------------------------
       3072          i32ConversionData
    */
    LOG_D("u32VBG: %d, AVDD: %d", u32VBG, 3072 * s_u32BuiltInBandGapValue / u32VBG);

    return (rt_int16_t)(3072U * s_u32BuiltInBandGapValue / u32VBG);
}

static rt_err_t nu_eadc_convert(struct rt_adc_device *device, rt_int8_t channel, rt_uint32_t *value)
{
    nu_eadc_t psNuEADC = (nu_eadc_t)device;
    rt_err_t ret = -RT_ERROR;

    RT_ASSERT(device);
    RT_ASSERT(value);

    if (channel < 0 || (rt_uint32_t)channel >= psNuEADC->max_chn_num)
    {
        *value = 0xFFFFFFFFU;
        ret = -RT_EINVAL;
        goto exit_nu_eadc_convert;
    }

    if ((psNuEADC->chn_msk & (1U << channel)) == 0)
    {
        *value = 0xFFFFFFFFU;
        ret = -RT_EBUSY;
        goto exit_nu_eadc_convert;
    }

    if (rt_mutex_take(&psNuEADC->lock, RT_WAITING_FOREVER) != RT_EOK)
    {
        *value = 0xFFFFFFFFU;
        ret = -RT_EBUSY;
        goto exit_nu_eadc_convert;
    }

    *value = _eadc_convert(psNuEADC, (rt_uint32_t)channel);
    rt_mutex_release(&psNuEADC->lock);
    if (*value == 0xFFFFFFFFU)
    {
        ret = -RT_ETIMEOUT;
        goto exit_nu_eadc_convert;
    }

    ret = RT_EOK;

exit_nu_eadc_convert:

    return ret;
}

int rt_hw_eadc_init(void)
{
    int i;
    rt_err_t result;

#if defined(RMC_ISPCTL_ISPEN_Msk)
    /* Invoke ISP function to read built-in band-gap A/D conversion result */
    RMC_Open();
    s_u32BuiltInBandGapValue = RMC_ReadBandGap();
    RMC_Close();
#else
    /* Invoke ISP function to read built-in band-gap A/D conversion result */
    FMC_Open();
    s_u32BuiltInBandGapValue = FMC_ReadBandGap();
    FMC_Close();
#endif

    LOG_D("s_u32BuiltInBandGapValue: %d", s_u32BuiltInBandGapValue);

    for (i = (EADC_START + 1); i < EADC_CNT; i++)
    {
        result = rt_mutex_init(&nu_eadc_arr[i].lock, nu_eadc_arr[i].m_module.name, RT_IPC_FLAG_PRIO);
        RT_ASSERT(result == RT_EOK);

        result = rt_hw_adc_register(&nu_eadc_arr[i].dev, nu_eadc_arr[i].m_module.name, &nu_adc_ops, RT_NULL);
        RT_ASSERT(result == RT_EOK);
    }

    return 0;
}
INIT_BOARD_EXPORT(rt_hw_eadc_init);
