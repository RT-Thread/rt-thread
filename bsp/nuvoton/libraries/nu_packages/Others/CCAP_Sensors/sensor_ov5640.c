/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#include <rtdevice.h>

#include "ccap_sensor.h"

#define DBG_ENABLE
#define DBG_LEVEL        DBG_LOG
#define DBG_SECTION_NAME "sensor.ov5640"
#define DBG_COLOR
#include <rtdbg.h>

#define DEF_OV5640_ADDR (0x78 >> 1)
#define CONFIG_FLICKER_60HZ

static const sensor_reg_val s_sRegValue_Init[] = {
    { 0x3103, 0x11 },
    { 0x3008, 0x82 },
    { 0x3008, 0x42 },
    { 0x3103, 0x03 },
    { 0x3017, 0xff },
    { 0x3018, 0xff },
    { 0x3034, 0x1a },
    { 0x3035, 0x11 },
    { 0x3036, 0x46 },
    { 0x3037, 0x14 }, //PLL div=1,2,3,4,6,8
    { 0x3108, 0x01 },
    { 0x3630, 0x2e },
    { 0x3632, 0xe2 },
    { 0x3633, 0x23 },
    { 0x3621, 0xe0 },
    { 0x3704, 0xa0 },
    { 0x3703, 0x5a },
    { 0x3715, 0x78 },
    { 0x3717, 0x01 },
    { 0x370b, 0x60 },
    { 0x3705, 0x1a },
    { 0x3905, 0x02 },
    { 0x3906, 0x10 },
    { 0x3901, 0x0a },
    { 0x3731, 0x12 },
    { 0x3600, 0x08 },
    { 0x3601, 0x33 },
    { 0x302d, 0x60 },
    { 0x3620, 0x52 },
    { 0x371b, 0x20 },
    { 0x471c, 0x50 },
    { 0x3a18, 0x00 },
    { 0x3a19, 0xf8 },
    { 0x3635, 0x1c },
    { 0x3634, 0x40 },
    { 0x3622, 0x01 },
    { 0x3c01, 0x34 },
    { 0x3c04, 0x28 },
    { 0x3c05, 0x98 },
    { 0x3c06, 0x00 },
    { 0x3c07, 0x08 },
    { 0x3c08, 0x00 },
    { 0x3c09, 0x1c },
    { 0x3c0a, 0x9c },
    { 0x3c0b, 0x40 },
    { 0x3820, 0x41 },
    { 0x3821, 0x07 },
    { 0x3814, 0x31 },
    { 0x3815, 0x31 },

    { 0x3800, 0x00 }, //OV5640_REG_TIMING_HS, 0
    { 0x3801, 0x00 },

    { 0x3802, 0x00 }, //OV5640_REG_TIMING_VS, 4
    { 0x3803, 0x04 },

    { 0x3804, 0x0a }, //OV5640_REG_TIMING_HW, 2623
    { 0x3805, 0x3f },

    { 0x3806, 0x07 }, //OV5640_REG_TIMING_VH, 1947
    { 0x3807, 0x9b },

    { 0x3808, 0x02 }, //OV5640_REG_TIMING_DVPHO, 640
    { 0x3809, 0x80 },

    { 0x380a, 0x01 }, //OV5640_REG_TIMING_DVPVO, 480
    { 0x380b, 0xe0 },

    { 0x380c, 0x07 }, //OV5640_REG_TIMING_HTS, 1896
    { 0x380d, 0x68 },

    { 0x380e, 0x03 }, //OV5640_REG_TIMING_HTS, 987
    { 0x380f, 0xd8 },

    { 0x3810, 0x00 }, //OV5640_REG_TIMING_HOFFS, 16
    { 0x3811, 0x10 },

    { 0x3812, 0x00 }, //OV5640_REG_TIMING_HOFFS, 6
    { 0x3813, 0x06 },

    { 0x3618, 0x00 },
    { 0x3612, 0x29 },
    { 0x3708, 0x62 },
    { 0x3709, 0x52 },
    { 0x370c, 0x03 },
    { 0x3a02, 0x03 },
    { 0x3a03, 0xd8 },
    { 0x3a08, 0x01 },
    { 0x3a09, 0x27 },
    { 0x3a0a, 0x00 },
    { 0x3a0b, 0xf6 },
    { 0x3a0e, 0x03 },
    { 0x3a0d, 0x04 },
    { 0x3a14, 0x03 },
    { 0x3a15, 0xd8 },
    { 0x4001, 0x02 },
    { 0x4004, 0x02 },
    { 0x3000, 0x00 },
    { 0x3002, 0x1c },
    { 0x3004, 0xff },
    { 0x3006, 0xc3 },
    { 0x300e, 0x58 },
    { 0x302e, 0x00 },
    { 0x4300, 0x30 }, //yuv422
    { 0x501f, 0x00 },
    { 0x4713, 0x03 },
    { 0x4407, 0x04 },
    { 0x460b, 0x35 },
    { 0x460c, 0x22 },
    { 0x3824, 0x02 },
    { 0x5000, 0xa7 },
    { 0x5001, 0xa3 },
    { 0x5180, 0xff },
    { 0x5181, 0xf2 },
    { 0x5182, 0x00 },
    { 0x5183, 0x14 },
    { 0x5184, 0x25 },
    { 0x5185, 0x24 },
    { 0x5186, 0x09 },
    { 0x5187, 0x09 },
    { 0x5188, 0x09 },
    { 0x5189, 0x75 },
    { 0x518a, 0x54 },
    { 0x518b, 0xe0 },
    { 0x518c, 0xb2 },
    { 0x518d, 0x42 },
    { 0x518e, 0x3d },
    { 0x518f, 0x56 },
    { 0x5190, 0x46 },
    { 0x5191, 0xf8 },
    { 0x5192, 0x04 },
    { 0x5193, 0x70 },
    { 0x5194, 0xf0 },
    { 0x5195, 0xf0 },
    { 0x5196, 0x03 },
    { 0x5197, 0x01 },
    { 0x5198, 0x04 },
    { 0x5199, 0x12 },
    { 0x519a, 0x04 },
    { 0x519b, 0x00 },
    { 0x519c, 0x06 },
    { 0x519d, 0x82 },
    { 0x519e, 0x38 },
    { 0x5381, 0x1c },
    { 0x5382, 0x5a },
    { 0x5383, 0x06 },
    { 0x5384, 0x0a },
    { 0x5385, 0x7e },
    { 0x5386, 0x88 },
    { 0x5387, 0x7c },
    { 0x5388, 0x6c },
    { 0x5389, 0x10 },
    { 0x538a, 0x01 },
    { 0x538b, 0x98 },
    { 0x5300, 0x08 },
    { 0x5301, 0x30 },
    { 0x5302, 0x10 },
    { 0x5303, 0x00 },
    { 0x5304, 0x08 },
    { 0x5305, 0x30 },
    { 0x5306, 0x08 },
    { 0x5307, 0x16 },
    { 0x5309, 0x08 },
    { 0x530a, 0x30 },
    { 0x530b, 0x04 },
    { 0x530c, 0x06 },
    { 0x5480, 0x01 },
    { 0x5481, 0x08 },
    { 0x5482, 0x14 },
    { 0x5483, 0x28 },
    { 0x5484, 0x51 },
    { 0x5485, 0x65 },
    { 0x5486, 0x71 },
    { 0x5487, 0x7d },
    { 0x5488, 0x87 },
    { 0x5489, 0x91 },
    { 0x548a, 0x9a },
    { 0x548b, 0xaa },
    { 0x548c, 0xb8 },
    { 0x548d, 0xcd },
    { 0x548e, 0xdd },
    { 0x548f, 0xea },
    { 0x5490, 0x1d },
    { 0x5580, 0x02 },
    { 0x5583, 0x40 },
    { 0x5584, 0x10 },
    { 0x5589, 0x10 },
    { 0x558a, 0x00 },
    { 0x558b, 0xf8 },
    { 0x5800, 0x23 },
    { 0x5801, 0x15 },
    { 0x5802, 0x10 },
    { 0x5803, 0x10 },
    { 0x5804, 0x15 },
    { 0x5805, 0x23 },
    { 0x5806, 0x0c },
    { 0x5807, 0x08 },
    { 0x5808, 0x05 },
    { 0x5809, 0x05 },
    { 0x580a, 0x08 },
    { 0x580b, 0x0c },
    { 0x580c, 0x07 },
    { 0x580d, 0x03 },
    { 0x580e, 0x00 },
    { 0x580f, 0x00 },
    { 0x5810, 0x03 },
    { 0x5811, 0x07 },
    { 0x5812, 0x07 },
    { 0x5813, 0x03 },
    { 0x5814, 0x00 },
    { 0x5815, 0x00 },
    { 0x5816, 0x03 },
    { 0x5817, 0x07 },
    { 0x5818, 0x0b },
    { 0x5819, 0x08 },
    { 0x581a, 0x05 },
    { 0x581b, 0x05 },
    { 0x581c, 0x07 },
    { 0x581d, 0x0b },
    { 0x581e, 0x2a },
    { 0x581f, 0x16 },
    { 0x5820, 0x11 },
    { 0x5821, 0x11 },
    { 0x5822, 0x15 },
    { 0x5823, 0x29 },
    { 0x5824, 0xbf },
    { 0x5825, 0xaf },
    { 0x5826, 0x9f },
    { 0x5827, 0xaf },
    { 0x5828, 0xdf },
    { 0x5829, 0x6f },
    { 0x582a, 0x8e },
    { 0x582b, 0xab },
    { 0x582c, 0x9e },
    { 0x582d, 0x7f },
    { 0x582e, 0x4f },
    { 0x582f, 0x89 },
    { 0x5830, 0x86 },
    { 0x5831, 0x98 },
    { 0x5832, 0x6f },
    { 0x5833, 0x4f },
    { 0x5834, 0x6e },
    { 0x5835, 0x7b },
    { 0x5836, 0x7e },
    { 0x5837, 0x6f },
    { 0x5838, 0xde },
    { 0x5839, 0xbf },
    { 0x583a, 0x9f },
    { 0x583b, 0xbf },
    { 0x583c, 0xec },
    { 0x5025, 0x00 },
    { 0x3a0f, 0x30 },
    { 0x3a10, 0x28 },
    { 0x3a1b, 0x30 },
    { 0x3a1e, 0x26 },
    { 0x3a11, 0x60 },
    { 0x3a1f, 0x14 },
    { 0x3008, 0x02 },
};

static const sensor_reg_val s_sRegValue_1080P_YUV[] = {
    { 0x3035, 0x21 },

#if 0
    {0x3036, 0x54},
    {0x3037, 0x11},  //PLL div=1,2,3,4,6,8
#else //PCLK = 9x Mhz
    { 0x3036, 0x40 },
    { 0x3037, 0x04 }, //PLL div=1,2,3,4,6,8
#endif

    { 0x3C07, 0x07 },
    { 0x3820, 0x40 },
    { 0x3821, 0x06 },
    { 0x3814, 0x11 },
    { 0x3815, 0x11 },
    { 0x3803, 0x00 },

    { 0x3800, 0x00 },
    { 0x3801, 0x02 },
    { 0x3804, 0x07 }, //1920
    { 0x3805, 0x90 },

    { 0x3802, 0x00 },
    { 0x3803, 0x02 },
    { 0x3806, 0x04 }, //1080
    { 0x3807, 0x48 },

    { 0x3808, 0x07 }, // width
    { 0x3809, 0x80 },
    { 0x380A, 0x04 }, // height
    { 0x380B, 0x38 },

    { 0x380C, 0x07 },
    { 0x380D, 0xD0 },

    { 0x380E, 0x04 },
    { 0x380F, 0xb0 },

    { 0x3810, 0x00 },
    { 0x3811, 0x04 },
    { 0x3812, 0x00 },
    { 0x3813, 0x04 },
    { 0x3618, 0x04 },
    { 0x3612, 0x2B },
    { 0x3708, 0x21 },
    { 0x3709, 0x12 },
    { 0x370C, 0x00 },
    { 0x3A02, 0x07 },
    { 0x3A03, 0xB0 },
    { 0x3A0E, 0x06 },
    { 0x3A0D, 0x08 },
    { 0x3A14, 0x07 },
    { 0x3A15, 0xD0 },
    { 0x4004, 0x06 },
    { 0x4713, 0x02 },
    { 0x4407, 0x0C },
    { 0x460B, 0x37 },
    { 0x460C, 0x20 },
    { 0x3824, 0x01 },
    { 0x5001, 0x83 },
    { 0x3008, 0x02 },
    { 0x3035, 0x51 },
    { 0x3821, 0x06 },
    { 0x3002, 0x1c },
    { 0x3006, 0xc3 },
    { 0x4713, 0x02 },
    { 0x4407, 0x0c },
    { 0x460b, 0x35 },
    { 0x460c, 0x20 },
    { 0x3824, 0x01 },
    { 0x4003, 0x08 },

    { 0x3821, 0x01 }, //mirror
};

static rt_err_t ov5640_read_version(struct rt_i2c_bus_device *i2cdev, void *pvPriv)
{
#define DEF_CHIP_VER 0xB0
    sensor_priv *pdev = (sensor_priv *)pvPriv;
    uint8_t au8TxData[4] = { 0x30, 0x2A, 0, 0 };
    uint8_t u8ID;
    ccap_sensor_i2c_read(i2cdev, pdev->u16DevAddr, (rt_uint8_t *)&au8TxData[0], pdev->u16AddrBL, &u8ID, pdev->u16ValBL);
    LOG_I("OV5640 Chip Version: (0x%02X) %s (0xB0)", u8ID, (u8ID == DEF_CHIP_VER) ? "=" : "!=");
    if (!(u8ID == DEF_CHIP_VER))
    {
        LOG_E("OV5640 init failed!!");
        return -RT_ERROR;
    }

    return RT_EOK;
}

static rt_err_t ccap_sensor_set_mode_ov5640(struct rt_i2c_bus_device *i2cdev, void *pvPriv, sensor_mode_info *psInfo)
{
    sensor_priv *pdev = (sensor_priv *)pvPriv;
    uint8_t au8TxData[4];
    int i;
    sensor_reg_val *psRegVal_Init;

    RT_ASSERT(i2cdev);
    RT_ASSERT(pdev);
    RT_ASSERT(psInfo);

    LOG_I("OV5640 Sensor ID:%d, Width:%d, Height:%d, FMT:%08x",
          pdev->eId,
          psInfo->sViewInfo.u32Width,
          psInfo->sViewInfo.u32Height,
          psInfo->sViewInfo.u32PixFmt);

    /* Inject init sensor table */
    for (i = 0; i < sizeof(s_sRegValue_Init) / sizeof(sensor_reg_val); i++)
    {
        const sensor_reg_val *psRegVal = &s_sRegValue_Init[i];
        au8TxData[0] = (uint8_t)(((psRegVal->u16Addr) & 0xFF00) >> 8); //addr [15:8]
        au8TxData[1] = (uint8_t)((psRegVal->u16Addr) & 0x00FF);        //addr [7:0]
        au8TxData[2] = (uint8_t)((psRegVal->u16Val) & 0x00FF);         //data [7:0]

        if (ccap_sensor_i2c_write(i2cdev, pdev->u16DevAddr, (rt_uint8_t *)&au8TxData[0], pdev->u16AddrBL + pdev->u16ValBL) != RT_EOK)
        {
            LOG_E("[Failed] 0x%02X@0x%04X", psRegVal->u16Val, psRegVal->u16Addr);
            return -RT_ERROR;
        }

        LOG_I("0x%02X[W]: 0x%02X@0x%04X", pdev->u16DevAddr, psRegVal->u16Val, psRegVal->u16Addr);

        if ((psRegVal->u16Addr == 0x3008) && (psRegVal->u16Val == 0x82))
        {
            rt_thread_mdelay(500);
            LOG_I("Delay A loop for Reset Device");
        }
        else if (0)
        {
            ccap_sensor_i2c_read(i2cdev, pdev->u16DevAddr, (rt_uint8_t *)&au8TxData[0], pdev->u16AddrBL, (rt_uint8_t *)&au8TxData[pdev->u16AddrBL], pdev->u16ValBL);

            LOG_I("0x%02X[R]: 0x%02X@0x%04X", pdev->u16DevAddr, psRegVal->u16Val, psRegVal->u16Addr);
        }
    }

    LOG_I("Inject mode sensor table - Begin");
    /* Inject mode sensor table */
    for (i = 0; i < psInfo->u32RegArrSize; i++)
    {
        const sensor_reg_val *psRegVal = &psInfo->psRegArr[i];
        au8TxData[0] = (uint8_t)(((psRegVal->u16Addr) & 0xFF00) >> 8); //addr [15:8]
        au8TxData[1] = (uint8_t)((psRegVal->u16Addr) & 0x00FF);        //addr [7:0]
        au8TxData[2] = (uint8_t)((psRegVal->u16Val) & 0x00FF);         //data [7:0]

        if (ccap_sensor_i2c_write(i2cdev, pdev->u16DevAddr, (rt_uint8_t *)&au8TxData[0], pdev->u16AddrBL + pdev->u16ValBL) != RT_EOK)
        {
            LOG_E("[Failed] 0x%02X@0x%04X", psRegVal->u16Val, psRegVal->u16Addr);
            return -RT_ERROR;
        }

        LOG_I("0x%02X[W]: 0x%02X@0x%04X", pdev->u16DevAddr, psRegVal->u16Val, psRegVal->u16Addr);

        if ((psRegVal->u16Addr == 0x3008) && (psRegVal->u16Val == 0x82))
        {
            rt_thread_mdelay(100);
            LOG_I("Delay A loop for Reset Device");
        }
        else if (0)
        {
            ccap_sensor_i2c_read(i2cdev, pdev->u16DevAddr, (rt_uint8_t *)&au8TxData[0], pdev->u16AddrBL, (rt_uint8_t *)&au8TxData[pdev->u16AddrBL], pdev->u16ValBL);

            LOG_I("0x%02X[R]: 0x%02X@0x%04X", pdev->u16DevAddr, psRegVal->u16Val, psRegVal->u16Addr);
        }
    }
    LOG_I("Inject mode sensor table - End");

    return ov5640_read_version(i2cdev, pvPriv);
}

static sensor_mode_info ov5640_modeinfo[] = {
    /* Second setting table, 1920x1080xYUV */
    {
        .sViewInfo.u32Width = 1920,
        .sViewInfo.u32Height = 1080,
        .sViewInfo.pu8FarmAddr = RT_NULL, /*Unused*/
        .psRegArr = &s_sRegValue_1080P_YUV[0],
        .u32RegArrSize = 0, //sizeof(s_sRegValue_1080P_YUV) / sizeof(sensor_reg_val),
        .u32SenClk = 60000000,
        .sViewInfo.u32PixFmt = (CCAP_PAR_INDATORD_YUYV | CCAP_PAR_INFMT_YUV422),
        .u32Polarity = (CCAP_PAR_SENTYPE_CCIR601 | CCAP_PAR_VSP_HIGH | CCAP_PAR_HSP_LOW | CCAP_PAR_PCLKP_HIGH),
    },
};

static const sensor_priv ov5640_priv = {
    .eId = evCCAPSNR_OV5640,
    .psModeInfo = &ov5640_modeinfo[0],
    .ModeInfoSize = sizeof(ov5640_modeinfo) / sizeof(sensor_mode_info),
    .u16AddrBL = 2,
    .u16ValBL = 1,
    .u16DevAddr = DEF_OV5640_ADDR,
    .pfnSetMode = ccap_sensor_set_mode_ov5640,
    .RstActLow = RT_TRUE,
    .RstHoldTimeInMs = 40,
    .PwrDwnActLow = RT_FALSE,
};

static ccap_sensor_dev_t nu_create_ov5640(ccap_sensor_io *psIo, const char *szName)
{
    rt_err_t ret;
    ccap_sensor_dev_t pdev = rt_malloc(sizeof(ccap_sensor_dev));

    RT_ASSERT(pdev);
    RT_ASSERT(psIo);
    RT_ASSERT(szName);

    pdev->psIo = psIo;
    ret = ccap_sensor_register(&pdev->device, szName, (void *)&ov5640_priv);

    if (ret != RT_EOK)
    {
        rt_free(pdev);
        pdev = RT_NULL;
    }

    return pdev;
}

static int nu_sensor_ov5640_init(void)
{
    g_pfnSensorCreateList[evCCAPSNR_OV5640] = nu_create_ov5640;
    return 0;
}
INIT_BOARD_EXPORT(nu_sensor_ov5640_init);
