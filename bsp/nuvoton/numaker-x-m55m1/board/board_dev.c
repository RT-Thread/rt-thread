/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "drv_sys.h"
#include <rtdevice.h>
#include "board.h"

#undef LOG_TAG
#define LOG_TAG "board.dev"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#if defined(BOARD_USING_NAU8822) && defined(NU_PKG_USING_NAU8822)
#include "acodec_nau8822.h"

static S_NU_NAU8822_CONFIG s_codec_config =
{
    .i2c_bus_name = "i2c3",
    .i2s_bus_name = "sound0",
    .pin_phonejack_en = NU_GET_PININDEX(NU_PD, 1),
    .pin_phonejack_det = NU_GET_PININDEX(NU_PD, 0),
};

static int rt_hw_nau8822_port(void)
{
    if (nu_hw_nau8822_init(&s_codec_config) != RT_EOK)
    {
        return -RT_ERROR;
    }

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_nau8822_port);
#endif /* BOARD_USING_NAU8822 */

#if defined(BOARD_USING_LCD_LT7381) && defined(NU_PKG_USING_LT7381_EBI)
#include "drv_ebi.h"
#include "lcd_lt7381.h"

/* For LT7381 EBI/8080 cycle timing */
#define NU_LT7381_EBI_ACCESS_NS   40
#define NU_LT7381_EBI_WR_IDLE_NS  50
#define NU_LT7381_EBI_WR_AHD_NS   5
#define NU_LT7381_EBI_RD_AHD_NS   5
#define NU_LT7381_EBI_RD_IDLE_NS  NU_LT7381_EBI_WR_IDLE_NS

static int rt_hw_lt7381_port(void)
{
    rt_err_t ret = RT_EOK;

    /* Open ebi BOARD_USING_LT7381_EBI_PORT */
    ret = nu_ebi_init(BOARD_USING_LT7381_EBI_PORT, EBI_BUSWIDTH_16BIT, EBI_TIMING_NORMAL, EBI_OPMODE_ADSEPARATE, EBI_CS_ACTIVE_LOW);
    if (ret != RT_EOK)
    {
        return ret;
    }

    /* Optimization timing */
    ret = nu_ebi_apply_timing(BOARD_USING_LT7381_EBI_PORT,
                              NU_LT7381_EBI_ACCESS_NS,
                              NU_LT7381_EBI_WR_IDLE_NS, NU_LT7381_EBI_WR_AHD_NS,
                              NU_LT7381_EBI_RD_AHD_NS, NU_LT7381_EBI_RD_IDLE_NS);
    if (ret != RT_EOK)
    {
        return ret;
    }

    if (rt_hw_lcd_lt7381_ebi_init(EBI_BANK0_BASE_ADDR + BOARD_USING_LT7381_EBI_PORT * EBI_MAX_SIZE) != RT_EOK)
    {
        return -RT_ERROR;
    }

    if (rt_hw_lcd_lt7381_init() != RT_EOK)
    {
        return -RT_ERROR;
    }

    LOG_D("LT7381 EBI:%d RST:P%c%d BL:P%c%d",
          BOARD_USING_LT7381_EBI_PORT,
          'A' + NU_GET_PORT(BOARD_USING_LT7381_PIN_RESET),
          NU_GET_PINS(BOARD_USING_LT7381_PIN_RESET),
          'A' + NU_GET_PORT(BOARD_USING_LT7381_PIN_BACKLIGHT),
          NU_GET_PINS(BOARD_USING_LT7381_PIN_BACKLIGHT));

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_lt7381_port);
#endif /* BOARD_USING_LCD_LT7381 */

#if defined(BOARD_USING_FT5446) && defined(NU_PKG_USING_TPC_FT5446)
#include "tpc_ft5446.h"

#define FT5446_RST_PIN   NU_GET_PININDEX(NU_PD, 10)
#define FT5446_IRQ_PIN   NU_GET_PININDEX(NU_PF, 6)

extern int tpc_sample(const char *name);
static int rt_hw_ft5446_port(void)
{
    static rt_uint8_t s_ft5446_rst_pin = (rt_uint8_t)FT5446_RST_PIN;
    struct rt_touch_config cfg;

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.dev_name = "i2c1";
    cfg.irq_pin.pin = FT5446_IRQ_PIN;
    cfg.irq_pin.mode = PIN_MODE_INPUT_PULLUP;
    cfg.user_data = &s_ft5446_rst_pin;

    if (rt_hw_ft5446_init("ft5446", &cfg) != RT_EOK)
    {
        return -RT_ERROR;
    }

    return tpc_sample("ft5446");
}
INIT_ENV_EXPORT(rt_hw_ft5446_port);
#endif /* BOARD_USING_FT5446 && NU_PKG_USING_TPC_FT5446 */

#if defined(BOARD_USING_LCD_FSA506) && defined(NU_PKG_USING_FSA506_EBI)
#include "drv_ebi.h"
#include "lcd_fsa506.h"

static int rt_hw_fsa506_port(void)
{
    rt_err_t ret = RT_EOK;

    /* Open ebi BOARD_USING_FSA506_EBI_PORT */
    ret = nu_ebi_init(BOARD_USING_FSA506_EBI_PORT, EBI_BUSWIDTH_16BIT, EBI_TIMING_SLOW, EBI_OPMODE_CACCESS | EBI_OPMODE_ADSEPARATE, EBI_CS_ACTIVE_LOW);
    if (ret != RT_EOK)
    {
        return ret;
    }

    if (rt_hw_lcd_fsa506_ebi_init(EBI_BANK0_BASE_ADDR + BOARD_USING_FSA506_EBI_PORT * EBI_MAX_SIZE) != RT_EOK)
    {
        return -RT_ERROR;
    }

    if (rt_hw_lcd_fsa506_init() != RT_EOK)
    {
        return -RT_ERROR;
    }

    LOG_D("FSA506 EBI:%d RST:P%c%d BL:P%c%d",
          BOARD_USING_FSA506_EBI_PORT,
          'A' + NU_GET_PORT(BOARD_USING_FSA506_PIN_RESET),
          NU_GET_PINS(BOARD_USING_FSA506_PIN_RESET),
          'A' + NU_GET_PORT(BOARD_USING_FSA506_PIN_BACKLIGHT),
          NU_GET_PINS(BOARD_USING_FSA506_PIN_BACKLIGHT));

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_fsa506_port);
#endif /* BOARD_USING_LCD_FSA506 */

#if defined(BOARD_USING_ST1663I) && defined(NU_PKG_USING_TPC_ST1663I)
#include "tpc_st1663i.h"

#define ST1663I_RST_PIN   NU_GET_PININDEX(NU_PD, 10)
#define ST1663I_IRQ_PIN   NU_GET_PININDEX(NU_PF, 6)

extern int tpc_sample(const char *name);
static int rt_hw_st1663i_port(void)
{
    static rt_uint8_t s_st1663i_rst_pin = (rt_uint8_t)ST1663I_RST_PIN;
    struct rt_touch_config cfg;

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.dev_name = "i2c1";
    cfg.irq_pin.pin = ST1663I_IRQ_PIN;
    cfg.irq_pin.mode = PIN_MODE_INPUT_PULLUP;
    cfg.user_data = &s_st1663i_rst_pin;

    if (rt_hw_st1663i_init("st1663i", &cfg) != RT_EOK)
    {
        return -RT_ERROR;
    }

    return tpc_sample("st1663i");
}
INIT_ENV_EXPORT(rt_hw_st1663i_port);
#endif /* BOARD_USING_ST1663I && NU_PKG_USING_TPC_ST1663I */

#if defined(BOARD_USING_SENSOR0)
#include "ccap_sensor.h"

#define SENSOR0_RST_PIN    NU_GET_PININDEX(NU_PG, 11)
#define SENSOR0_PD_PIN     NU_GET_PININDEX(NU_PD, 12)

static ccap_sensor_io s_sensor0_io =
{
    .RstPin          = SENSOR0_RST_PIN,
    .PwrDwnPin       = SENSOR0_PD_PIN,
    .I2cName         = "i2c0"
};

static int rt_hw_sensor0_port(void)
{
    LOG_D("SENSOR0 RST:P%c%d PD:P%c%d",
          'A' + NU_GET_PORT(SENSOR0_RST_PIN),
          NU_GET_PINS(SENSOR0_RST_PIN),
          'A' + NU_GET_PORT(SENSOR0_PD_PIN),
          NU_GET_PINS(SENSOR0_PD_PIN));

    return nu_ccap_sensor_create(&s_sensor0_io, (ccap_sensor_id)BOARD_USING_SENSOR0_ID, "sensor0");
}
INIT_COMPONENT_EXPORT(rt_hw_sensor0_port);
#endif /* BOARD_USING_SENSOR0 */

#if defined(BOARD_USING_MPU6500) && defined(PKG_USING_MPU6XXX)
#include "sensor_inven_mpu6xxx.h"

static int rt_hw_mpu6xxx_port(void)
{
    struct rt_sensor_config cfg;
    rt_base_t mpu_int = NU_GET_PININDEX(NU_PB, 2);

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.intf.dev_name = "lpi2c0";
#if defined(RT_USING_SENSOR_V2)
    cfg.intf.arg = (void *)MPU6XXX_ADDR_DEFAULT;
#else
    cfg.intf.user_data = (void *)MPU6XXX_ADDR_DEFAULT;
#endif
    cfg.irq_pin.pin = mpu_int;
    cfg.irq_pin.mode = PIN_MODE_INPUT_PULLUP;

    return rt_hw_mpu6xxx_init("mpu", &cfg);
}
INIT_APP_EXPORT(rt_hw_mpu6xxx_port);
#endif /* BOARD_USING_MPU6500 */

#if defined(BOARD_USING_ESP8266) && defined(RT_USING_PIN)
static int rt_hw_esp8266_port(void)
{
    rt_base_t esp_rst_pin = NU_GET_PININDEX(NU_PI, 13);

    /* ESP8266 reset pin PI.13 */
    rt_pin_mode(esp_rst_pin, PIN_MODE_OUTPUT);
    rt_pin_write(esp_rst_pin, PIN_HIGH);

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_esp8266_port);
#endif /* BOARD_USING_ESP8266 */

#if defined(BOARD_USING_EXTERNAL_HYPERRAM) && defined(BSP_USING_SPIM0)
#include "nu_spim_hyper.h"

#define NU_HYPERRAM_TRIM_PAT_SIZE      32
#define NU_HYPERRAM_SPIM_DIV           1
#define NU_HYPERRAM_CSM_TIME_NS        4000
#define NU_HYPERRAM_RD_LTCY            7
#define NU_HYPERRAM_WR_LTCY            7
#define NU_HYPERRAM_RD_LTCY_OPTIM      4
#define NU_HYPERRAM_WR_LTCY_OPTIM      4
#define NU_HYPERRAM_CSHI_CYCLE         4
#define NU_HYPERRAM_RST_CNT            0xFF
#define NU_HYPERRAM_CSMAXLT_CIPHER_OFF 21
#define NU_HYPERRAM_CSMAXLT_CIPHER_ON  54

static rt_bool_t s_hyperram_ready = RT_FALSE;

rt_bool_t nu_hyperram_is_ready(void)
{
    return s_hyperram_ready;
}

static void nu_spim_hyper_default_config(SPIM_T *spim, rt_uint32_t csm_ns, rt_uint32_t acct_rd, rt_uint32_t acct_wr)
{
    rt_uint32_t core_freq = (CLK_GetSCLKFreq() / 1000000U);
    rt_uint32_t div = SPIM_HYPER_GET_CLKDIV(spim);
    rt_uint32_t cipher_en = SPIM_HYPER_GET_CIPHER(spim);
    rt_uint32_t csmaxlt = ((csm_ns * core_freq) / 1000U) -
                          (2U * 8U * div) -
                          (((!cipher_en) == SPIM_HYPER_OP_ENABLE) ? NU_HYPERRAM_CSMAXLT_CIPHER_ON : NU_HYPERRAM_CSMAXLT_CIPHER_OFF);

    SPIM_HYPER_SET_CSST(spim, SPIM_HYPER_CSST_3_5_HCLK);
    SPIM_HYPER_SET_CSH(spim, SPIM_HYPER_CSH_3_5_HCLK);
    SPIM_HYPER_SET_CSHI(spim, NU_HYPERRAM_CSHI_CYCLE);
    SPIM_HYPER_SET_CSMAXLT(spim, csmaxlt);
    SPIM_HYPER_SET_RSTNLT(spim, NU_HYPERRAM_RST_CNT);
    SPIM_HYPER_SET_ACCTRD(spim, acct_rd);
    SPIM_HYPER_SET_ACCTWR(spim, acct_wr);
}

static rt_uint8_t nu_hyperram_select_mid_delay(const rt_uint8_t src[], rt_uint32_t size)
{
    rt_uint8_t find_idx = 0, start_idx = 0, max_range = 0;
    rt_uint32_t i, run_len = 1;
    rt_bool_t increasing;

    if (size < 2U)
    {
        return (size == 1U) ? src[0] : 0U;
    }

    increasing = (src[1] > src[0]) ? RT_TRUE : RT_FALSE;

    for (i = 1; i < size; ++i)
    {
        if ((increasing && (src[i] != (rt_uint8_t)(src[i - 1] + 1U))) ||
            (!increasing && (src[i] != (rt_uint8_t)(src[i - 1] - 1U))))
        {
            find_idx = (rt_uint8_t)i;
            run_len = 0;
        }

        run_len++;

        if (run_len >= max_range)
        {
            start_idx = find_idx;
            max_range = (rt_uint8_t)run_len;
        }
    }

    return (max_range > 2U) ?
           src[((start_idx + max_range / 2U) + (((max_range % 2U) != 0U) ? 1U : 0U)) - 1U] :
           src[start_idx];
}

static rt_bool_t nu_hyperram_verify_delay_round(SPIM_T *spim,
                                                rt_uint32_t dmm_addr,
                                                rt_uint32_t retrim_cnt,
                                                rt_uint8_t rd_delay,
                                                const rt_uint8_t *trim_pat,
                                                rt_uint8_t *verify_buf,
                                                rt_size_t verify_buf_size)
{
    rt_uint32_t pat_size;
    rt_uint32_t loop_addr = 0;
    rt_uint32_t k;

    SPIM_HYPER_SetDLLDelayNum(spim, rd_delay);
    rt_memset(verify_buf, 0, verify_buf_size);

    if (retrim_cnt == 1U)
    {
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH | RT_HW_CACHE_INVALIDATE, verify_buf, verify_buf_size);
    }
    else
    {
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE, (void *)dmm_addr, NU_HYPERRAM_TRIM_PAT_SIZE * 2U);
        SPIM_HYPER_EnterDirectMapMode(spim);
    }

    pat_size = ((retrim_cnt >= 2U) && (rd_delay == 0U)) ?
               (NU_HYPERRAM_TRIM_PAT_SIZE - 0x08U) : NU_HYPERRAM_TRIM_PAT_SIZE;

    for (k = 0; k < pat_size; k += 0x08U)
    {
        if (retrim_cnt == 1U)
        {
            if (SPIM_HYPER_DMARead(spim, loop_addr, &verify_buf[k], 8) != SPIM_HYPER_OK)
            {
                return RT_FALSE;
            }
            rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE, verify_buf, verify_buf_size);
        }
        else
        {
            *(volatile rt_uint64_t *)&verify_buf[k] = *(volatile rt_uint64_t *)(dmm_addr + loop_addr);
        }

        if (rt_memcmp(&trim_pat[loop_addr], &verify_buf[k], 0x08U) != 0)
        {
            return RT_FALSE;
        }

        loop_addr += (retrim_cnt >= 3U) ? 0x10U : 0x08U;
    }

    return RT_TRUE;
}

static rt_int32_t nu_hyperram_trim_dll_delay(SPIM_T *spim)
{
    static rt_align(32) rt_uint64_t trim_pattern[(NU_HYPERRAM_TRIM_PAT_SIZE * 2) / 8];
    static rt_align(32) rt_uint64_t verify_buf[NU_HYPERRAM_TRIM_PAT_SIZE / 8];
    rt_uint8_t rd_delay;
    rt_uint8_t rd_delay_res[SPIM_HYPER_MAX_LATENCY] = {0};
    rt_uint32_t val, i, valid_cnt, k;
    rt_uint32_t retrim_cnt;
    const rt_uint32_t retrim_max = 6U;
    rt_uint8_t *pat_ptr = (rt_uint8_t *)trim_pattern;
    rt_uint8_t *vrf_ptr = (rt_uint8_t *)verify_buf;
    rt_uint32_t dmm_addr = SPIM_HYPER_GET_DMMADDR(spim);

    for (k = 0; k < sizeof(trim_pattern); k++)
    {
        val = (k & 0x0FU) ^ (k >> 4) ^ (k >> 3);
        if (k & 0x01U)
        {
            val = ~val;
        }
        pat_ptr[k] = (rt_uint8_t)(~(val ^ (k << 3) ^ (k >> 2)));
    }

    rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, pat_ptr, sizeof(trim_pattern));
    if (SPIM_HYPER_DMAWrite(spim, 0U, pat_ptr, sizeof(trim_pattern)) != SPIM_HYPER_OK)
    {
        return -RT_EIO;
    }

    for (retrim_cnt = 0; retrim_cnt < retrim_max; retrim_cnt++)
    {
        for (rd_delay = 0; rd_delay < SPIM_HYPER_MAX_LATENCY; rd_delay++)
        {
            if (nu_hyperram_verify_delay_round(spim, dmm_addr, retrim_cnt, rd_delay,
                                               pat_ptr, vrf_ptr, sizeof(verify_buf)))
            {
                rd_delay_res[rd_delay]++;
            }
        }
    }

    valid_cnt = 0;
    for (i = 0; i < SPIM_HYPER_MAX_LATENCY; i++)
    {
        if (rd_delay_res[i] == retrim_max)
        {
            rd_delay_res[valid_cnt++] = (rt_uint8_t)i;
        }
    }

    if (valid_cnt == 0U)
    {
        LOG_E("spim0 HyperRAM DLL trim failed: no valid delay found.");
        return -RT_EIO;
    }

    rd_delay = (valid_cnt < 2U) ? rd_delay_res[0] : nu_hyperram_select_mid_delay(rd_delay_res, valid_cnt);
    SPIM_HYPER_SetDLLDelayNum(spim, rd_delay);

    return (rt_int32_t)rd_delay;
}

static int rt_hw_hyperram_init(void)
{
    rt_int32_t rd_delay;
    rt_int32_t reg_val;
    rt_uint32_t hram_reg0;

    s_hyperram_ready = RT_FALSE;

    SPIM_HYPER_Init(SPIM0, SPIM_HYPERRAM_MODE, NU_HYPERRAM_SPIM_DIV);
    SPIM_HYPER_DISABLE_CIPHER(SPIM0);
    nu_spim_hyper_default_config(SPIM0, NU_HYPERRAM_CSM_TIME_NS, NU_HYPERRAM_RD_LTCY, NU_HYPERRAM_WR_LTCY);
    if (SPIM_HYPER_Reset(SPIM0) != SPIM_HYPER_OK)
    {
        LOG_E("spim0 HyperRAM reset failed.");
        return -RT_EIO;
    }

    rd_delay = nu_hyperram_trim_dll_delay(SPIM0);
    if (rd_delay < 0)
    {
        return (int)rd_delay;
    }

    SPIM_HYPER_ExitDirectMapMode(SPIM0);
    reg_val = SPIM_HYPER_ReadHyperRAMReg(SPIM0, SPIM_HYPER_HRAM_CONFIG_REG0);
    if (reg_val < 0)
    {
        LOG_E("spim0 HyperRAM read CR0 failed (%d).", reg_val);
        return -RT_EIO;
    }
    hram_reg0 = (rt_uint32_t)reg_val | 0xF0U;
    if (SPIM_HYPER_WriteHyperRAMReg(SPIM0, SPIM_HYPER_HRAM_CONFIG_REG0, hram_reg0) != SPIM_HYPER_OK)
    {
        LOG_E("spim0 HyperRAM write CR0 failed.");
        return -RT_EIO;
    }
    nu_spim_hyper_default_config(SPIM0, NU_HYPERRAM_CSM_TIME_NS, NU_HYPERRAM_RD_LTCY_OPTIM, NU_HYPERRAM_WR_LTCY_OPTIM);

    SPIM_HYPER_EnterDirectMapMode(SPIM0);
    rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE, (void *)SPIM_HYPER_GET_DMMADDR(SPIM0), NU_HYPERRAM_TRIM_PAT_SIZE * 2U);

    s_hyperram_ready = RT_TRUE;
    LOG_D("spim0 HyperRAM init done (DLL delay: %d)", rd_delay);

    return RT_EOK;
}
INIT_BOARD_EXPORT(rt_hw_hyperram_init);
#endif /* BOARD_USING_EXTERNAL_HYPERRAM */
