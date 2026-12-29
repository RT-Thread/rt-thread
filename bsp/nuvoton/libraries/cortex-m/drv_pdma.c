/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_pdma.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
//#define DRV_DEBUG
#define LOG_TAG "drv.pdma"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#ifndef NU_PDMA_MEMFUN_ACTOR_MAX
#define NU_PDMA_MEMFUN_ACTOR_MAX (2)
#endif
#define NU_PDMA_SG_TBL_MAXSIZE (NU_PDMA_SG_LIMITED_DISTANCE / sizeof(DSCT_T))

#define NU_PDMA_CH_MAX (PDMA_CNT * PDMA_CH_MAX)
#define NU_PDMA_CH_Msk ((1 << PDMA_CH_MAX) - 1)

#define NU_PDMA_GET_MOD_CHIDX(ch)        ((((rt_uint32_t)(ch)) & NU_PDMA_CHN_IDX_Msk) >> NU_PDMA_CHN_IDX_Pos)
#define NU_PDMA_GET_MOD_IDX(ch)          ((((rt_uint32_t)(ch)) & NU_PDMA_IDX_Msk) >> NU_PDMA_IDX_Pos)
#define NU_PDMA_GET_BASE(ch)             ((PDMA_T *)nu_pdma_arr[NU_PDMA_GET_MOD_IDX(ch)].m_module.base)
#define NU_PDMA_GET_ARRAY_IDX(iModChnID) ((NU_PDMA_GET_IDX(iModChnID) * PDMA_CH_MAX) + NU_PDMA_GET_CHN_ID(iModChnID))
#define DEF_SGTBL_TOKEN_NUM              (RT_ALIGN(NU_PDMA_SGTBL_POOL_SIZE, 32) / 32)

#define DEFINE_NU_PDMA(_idx)            \
    {                                   \
        .m_module = {                   \
            .name = "pdma" #_idx,       \
            .base = (void *)PDMA##_idx, \
            .RstId = PDMA##_idx##_RST,  \
            .eIRQn = PDMA##_idx##_IRQn, \
        }                               \
    }

#define MAKE_PDMA_ISR(x)                  \
    void PDMA##x##_IRQHandler(void)       \
    {                                     \
        rt_interrupt_enter();             \
        pdma_isr(PDMA##x, PDMA##x##_IDX); \
        rt_interrupt_leave();             \
    }

/* Types / Structures ---------------------------------------------------------*/
struct nu_pdma_periph_ctl
{
    rt_uint32_t m_u32Peripheral;
    nu_pdma_memctrl_t m_eMemCtl;
};
typedef struct nu_pdma_periph_ctl nu_pdma_periph_ctl_t;

struct nu_pdma_chn
{
    struct nu_pdma_chn_cb m_sCB_Event;
    struct nu_pdma_chn_cb m_sCB_Trigger;
    struct nu_pdma_chn_cb m_sCB_Disable;

    nu_pdma_desc_t *m_ppsSgtbl;
    rt_uint32_t m_u32WantedSGTblNum;

    rt_uint32_t m_u32EventFilter;
    rt_uint32_t m_u32IdleTimeout_us;
    nu_pdma_periph_ctl_t m_spPeripCtl;
};
typedef struct nu_pdma_chn nu_pdma_chn_t;

struct nu_pdma_memfun_actor
{
    int m_i32ModChnID;
    rt_uint32_t m_u32Result;
    rt_sem_t m_psSemMemFun;
};
typedef struct nu_pdma_memfun_actor *nu_pdma_memfun_actor_t;

struct nu_pdma
{
    const struct nu_module m_module;
    rt_uint32_t m_u32SGTblToken[DEF_SGTBL_TOKEN_NUM];
    DSCT_T *m_psSGTbl;
};
typedef struct nu_pdma *nu_pdma_t;

/* Static Function Prototypes ------------------------------------------------*/
static int nu_pdma_peripheral_query(rt_uint32_t u32PeriphType);
static void nu_pdma_init(void);
static void nu_pdma_channel_enable(int i32ModChnID);
static void nu_pdma_channel_disable(int i32ModChnID);
static void nu_pdma_channel_reset(int i32ModChnID);
static rt_err_t nu_pdma_timeout_set(int i32ModChnID, int i32Timeout_us);
static void nu_pdma_periph_ctrl_fill(int i32ModChnID, int i32CtlPoolIdx);
static rt_size_t nu_pdma_memfun(void *dest, void *src, rt_uint32_t u32DataWidth, unsigned int u32TransferCnt, nu_pdma_memctrl_t eMemCtl);
static void nu_pdma_memfun_cb(void *pvUserData, rt_uint32_t u32Events);
static void nu_pdma_memfun_actor_init(void);
static int nu_pdma_memfun_employ(void);

/* Static Variables ----------------------------------------------------------*/
static volatile int nu_pdma_inited = 0;
static volatile rt_uint32_t nu_pdma_chn_mask_arr[PDMA_CNT] = { 0 };
static nu_pdma_chn_t nu_pdma_chn_arr[NU_PDMA_CH_MAX];
static volatile rt_uint32_t nu_pdma_memfun_actor_mask = 0;
static volatile rt_uint32_t nu_pdma_memfun_actor_maxnum = 0;
static rt_sem_t nu_pdma_memfun_actor_pool_sem = RT_NULL;
static rt_mutex_t nu_pdma_memfun_actor_pool_lock = RT_NULL;

static struct nu_pdma nu_pdma_arr[PDMA_CNT] = {
#if defined(PDMA0)
    DEFINE_NU_PDMA(0),
#endif
#if defined(PDMA1)
    DEFINE_NU_PDMA(1),
#endif
#if defined(LPPDMA)
    { .m_module = {
          .name = "lppdma",
          .base = (void *)LPPDMA,
          .RstId = SYS_LPPDMA0RST,
          .eIRQn = LPPDMA_IRQn,
      } },
#endif
};

static const nu_pdma_periph_ctl_t g_nu_pdma_peripheral_ctl_pool[] = {
// M2M
#if defined(PDMA_MEM)
    { PDMA_MEM, eMemCtl_SrcInc_DstInc },
#endif

// M2P
#if defined(PDMA_UART0_TX)
    { PDMA_UART0_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_UART1_TX)
    { PDMA_UART1_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_UART2_TX)
    { PDMA_UART2_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_UART3_TX)
    { PDMA_UART3_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_UART4_TX)
    { PDMA_UART4_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_UART5_TX)
    { PDMA_UART5_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_UART6_TX)
    { PDMA_UART6_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_UART7_TX)
    { PDMA_UART7_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_UART8_TX)
    { PDMA_UART8_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_UART9_TX)
    { PDMA_UART9_TX, eMemCtl_SrcInc_DstFix },
#endif

#if defined(PDMA_USCI0_TX)
    { PDMA_USCI0_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_USCI1_TX)
    { PDMA_USCI1_TX, eMemCtl_SrcInc_DstFix },
#endif

#if defined(PDMA_QSPI0_TX)
    { PDMA_QSPI0_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_QSPI1_TX)
    { PDMA_QSPI1_TX, eMemCtl_SrcInc_DstFix },
#endif

#if defined(PDMA_SPI0_TX)
    { PDMA_SPI0_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_SPI1_TX)
    { PDMA_SPI1_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_SPI2_TX)
    { PDMA_SPI2_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_SPI3_TX)
    { PDMA_SPI3_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_SPI4_TX)
    { PDMA_SPI4_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_SPI5_TX)
    { PDMA_SPI5_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_SPI6_TX)
    { PDMA_SPI6_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_SPI7_TX)
    { PDMA_SPI7_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_SPI8_TX)
    { PDMA_SPI8_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_SPI9_TX)
    { PDMA_SPI9_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_SPI10_TX)
    { PDMA_SPI10_TX, eMemCtl_SrcInc_DstFix },
#endif

#if defined(PDMA_I2S0_TX)
    { PDMA_I2S0_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_I2S1_TX)
    { PDMA_I2S1_TX, eMemCtl_SrcInc_DstFix },
#endif

#if defined(PDMA_DAC0_TX)
    { PDMA_DAC0_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_DAC1_TX)
    { PDMA_DAC1_TX, eMemCtl_SrcInc_DstFix },
#endif

#if defined(PDMA_EPWM0_CH0_TX)
    { PDMA_EPWM0_CH0_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_EPWM0_CH1_TX)
    { PDMA_EPWM0_CH1_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_EPWM0_CH2_TX)
    { PDMA_EPWM0_CH2_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_EPWM0_CH3_TX)
    { PDMA_EPWM0_CH3_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_EPWM0_CH4_TX)
    { PDMA_EPWM0_CH4_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_EPWM1_CH0_TX)
    { PDMA_EPWM1_CH0_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_EPWM1_CH1_TX)
    { PDMA_EPWM1_CH1_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_EPWM1_CH2_TX)
    { PDMA_EPWM1_CH2_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_EPWM1_CH3_TX)
    { PDMA_EPWM1_CH3_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_EPWM1_CH4_TX)
    { PDMA_EPWM1_CH4_TX, eMemCtl_SrcInc_DstFix },
#endif

#if defined(PDMA_LLSI0_TX)
    { PDMA_LLSI0_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_LLSI1_TX)
    { PDMA_LLSI1_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_LLSI2_TX)
    { PDMA_LLSI2_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_LLSI3_TX)
    { PDMA_LLSI3_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_LLSI4_TX)
    { PDMA_LLSI4_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_LLSI5_TX)
    { PDMA_LLSI5_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_LLSI6_TX)
    { PDMA_LLSI6_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_LLSI7_TX)
    { PDMA_LLSI7_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_LLSI8_TX)
    { PDMA_LLSI8_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_LLSI9_TX)
    { PDMA_LLSI9_TX, eMemCtl_SrcInc_DstFix },
#endif
#if defined(PDMA_ELLSI0_TX)
    { PDMA_ELLSI0_TX, eMemCtl_SrcInc_DstFix },
#endif

// P2M
#if defined(PDMA_UART0_RX)
    { PDMA_UART0_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_UART1_RX)
    { PDMA_UART1_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_UART2_RX)
    { PDMA_UART2_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_UART3_RX)
    { PDMA_UART3_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_UART4_RX)
    { PDMA_UART4_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_UART5_RX)
    { PDMA_UART5_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_UART6_RX)
    { PDMA_UART6_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_UART7_RX)
    { PDMA_UART7_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_UART8_RX)
    { PDMA_UART8_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_UART9_RX)
    { PDMA_UART9_RX, eMemCtl_SrcFix_DstInc },
#endif

#if defined(PDMA_USCI0_RX)
    { PDMA_USCI0_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_USCI1_RX)
    { PDMA_USCI1_RX, eMemCtl_SrcFix_DstInc },
#endif

#if defined(PDMA_QSPI0_RX)
    { PDMA_QSPI0_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_QSPI1_RX)
    { PDMA_QSPI1_RX, eMemCtl_SrcFix_DstInc },
#endif

#if defined(PDMA_SPI0_RX)
    { PDMA_SPI0_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_SPI1_RX)
    { PDMA_SPI1_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_SPI2_RX)
    { PDMA_SPI2_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_SPI3_RX)
    { PDMA_SPI3_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_SPI4_RX)
    { PDMA_SPI4_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_SPI5_RX)
    { PDMA_SPI5_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_SPI6_RX)
    { PDMA_SPI6_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_SPI7_RX)
    { PDMA_SPI7_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_SPI8_RX)
    { PDMA_SPI8_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_SPI9_RX)
    { PDMA_SPI9_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_SPI10_RX)
    { PDMA_SPI10_RX, eMemCtl_SrcFix_DstInc },
#endif

#if defined(PDMA_EPWM0_P1_RX)
    { PDMA_EPWM0_P1_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_EPWM0_P2_RX)
    { PDMA_EPWM0_P2_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_EPWM0_P3_RX)
    { PDMA_EPWM0_P3_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_EPWM1_P1_RX)
    { PDMA_EPWM1_P1_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_EPWM1_P2_RX)
    { PDMA_EPWM1_P2_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_EPWM1_P3_RX)
    { PDMA_EPWM1_P3_RX, eMemCtl_SrcFix_DstInc },
#endif

#if defined(PDMA_I2S0_RX)
    { PDMA_I2S0_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_I2S1_RX)
    { PDMA_I2S1_RX, eMemCtl_SrcFix_DstInc },
#endif

#if defined(PDMA_EADC0_RX)
    { PDMA_EADC0_RX, eMemCtl_SrcFix_DstInc },
#endif
#if defined(PDMA_EADC1_RX)
    { PDMA_EADC1_RX, eMemCtl_SrcFix_DstInc },
#endif

#if defined(LPPDMA)
#if defined(LPPDMA_MEM)
    { NU_PDMA_SET_REQ_SRC_ID(LPPDMA_IDX, LPPDMA_MEM), eMemCtl_SrcInc_DstInc },
#endif
#if defined(LPPDMA_LPUART0_TX)
    { NU_PDMA_SET_REQ_SRC_ID(LPPDMA_IDX, LPPDMA_LPUART0_TX), eMemCtl_SrcInc_DstFix },
#endif
#if defined(LPPDMA_LPSPI0_TX)
    { NU_PDMA_SET_REQ_SRC_ID(LPPDMA_IDX, LPPDMA_LPSPI0_TX), eMemCtl_SrcInc_DstFix },
#endif
#if defined(LPPDMA_LPUART0_RX)
    { NU_PDMA_SET_REQ_SRC_ID(LPPDMA_IDX, LPPDMA_LPUART0_RX), eMemCtl_SrcFix_DstInc },
#endif
#if defined(LPPDMA_LPSPI0_RX)
    { NU_PDMA_SET_REQ_SRC_ID(LPPDMA_IDX, LPPDMA_LPSPI0_RX), eMemCtl_SrcFix_DstInc },
#endif
#if defined(LPPDMA_DMIC0_RX)
    { NU_PDMA_SET_REQ_SRC_ID(LPPDMA_IDX, LPPDMA_DMIC0_RX), eMemCtl_SrcFix_DstInc },
#endif
#endif
};

static struct nu_pdma_memfun_actor nu_pdma_memfun_actor_arr[NU_PDMA_MEMFUN_ACTOR_MAX];

/* Functions Implementation --------------------------------------------------*/
int nu_pdma_non_transfer_count_get(rt_int32_t i32ModChnID);
#define NU_PERIPHERAL_SIZE (sizeof(g_nu_pdma_peripheral_ctl_pool) / sizeof(nu_pdma_periph_ctl_t))

static int nu_pdma_check_is_nonallocated(rt_uint32_t i32ModChnID)
{
    rt_uint32_t mod_idx = NU_PDMA_GET_MOD_IDX(i32ModChnID);

    RT_ASSERT(mod_idx < PDMA_CNT);
    return !(nu_pdma_chn_mask_arr[mod_idx] & (1 << NU_PDMA_GET_MOD_CHIDX(i32ModChnID)));
}

static int nu_pdma_peripheral_query(rt_uint32_t u32PeriphType)
{
    int idx = 0;

    while (idx < NU_PERIPHERAL_SIZE)
    {
        if (g_nu_pdma_peripheral_ctl_pool[idx].m_u32Peripheral == u32PeriphType)
        {
            return idx;
        }
        idx++;
    }

    // Not such peripheral
    return -1;
}

static void nu_pdma_periph_ctrl_fill(int i32ModChnID, int i32CtlPoolIdx)
{
    nu_pdma_chn_t *psPdmaChann = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)];

    psPdmaChann->m_spPeripCtl.m_u32Peripheral = NU_PDMA_GET_REQ_SRC_ID(g_nu_pdma_peripheral_ctl_pool[i32CtlPoolIdx].m_u32Peripheral);
    psPdmaChann->m_spPeripCtl.m_eMemCtl = g_nu_pdma_peripheral_ctl_pool[i32CtlPoolIdx].m_eMemCtl;
}

/**
 * Hardware PDMA Initialization
 */
static void nu_pdma_init(void)
{
    int i, latest = 0;
    if (nu_pdma_inited)
    {
        return;
    }

    rt_memset(nu_pdma_chn_arr, 0x00, sizeof(nu_pdma_chn_arr));

    for (i = (PDMA_START + 1); i < PDMA_CNT; i++)
    {
        if (nu_pdma_arr[i].m_module.base == RT_NULL)
        {
            /* Mark all channels occupied for unavailable PDMA module. */
            nu_pdma_chn_mask_arr[i] = (rt_uint32_t)(~0ul);
            continue;
        }

        PDMA_T *pdma = (PDMA_T *)nu_pdma_arr[i].m_module.base;
#if defined(LPPDMA) && defined(LPPDMA_CH_MAX)
        if (i == LPPDMA_IDX)
        {
            nu_pdma_chn_mask_arr[i] = ~((1UL << LPPDMA_CH_MAX) - 1UL);
        }
        else
#endif
        {
            nu_pdma_chn_mask_arr[i] = ~(NU_PDMA_CH_Msk);
        }
        nu_pdma_arr[i].m_psSGTbl = rt_malloc_align(sizeof(DSCT_T) * NU_PDMA_SGTBL_POOL_SIZE, 32);
        RT_ASSERT(nu_pdma_arr[i].m_psSGTbl != RT_NULL);

        /* Initialize sg table array. */
        rt_memset(nu_pdma_arr[i].m_psSGTbl, 0x00, sizeof(DSCT_T) * NU_PDMA_SGTBL_POOL_SIZE);

        /* Initialize sg table token pool. */
        rt_memset(&nu_pdma_arr[i].m_u32SGTblToken[0], 0xff, sizeof(rt_uint32_t) * DEF_SGTBL_TOKEN_NUM);
        if (NU_PDMA_SGTBL_POOL_SIZE % 32)
        {
            latest = (NU_PDMA_SGTBL_POOL_SIZE) / 32;
            nu_pdma_arr[i].m_u32SGTblToken[latest] ^= ~((1 << (NU_PDMA_SGTBL_POOL_SIZE % 32)) - 1);
        }

        SYS_ResetModule(nu_pdma_arr[i].m_module.RstId);

        /* Initialize PDMA setting */
        PDMA_Open(pdma, PDMA_CH_Msk);
        PDMA_Close(pdma);

        /* Enable PDMA interrupt */
        NVIC_EnableIRQ(nu_pdma_arr[i].m_module.eIRQn);

#if defined(PDMA_SCATBA_SCATBA_Msk)
        /* Assign first SG table address as PDMA SG table base address */
        pdma->SCATBA = (rt_uint32_t)nu_pdma_arr[i].m_psSGTbl;

        LOG_I("Set %s SCATBA address to 0x%08x.", nu_pdma_arr[i].m_module.name, pdma->SCATBA);
#endif
    }

    nu_pdma_inited = 1;
}

static inline void nu_pdma_channel_enable(int i32ModChnID)
{
    rt_base_t level;
    PDMA_T *pdma = NU_PDMA_GET_BASE(i32ModChnID);
    int u32ModChannId = NU_PDMA_GET_MOD_CHIDX(i32ModChnID);

    level = rt_hw_interrupt_disable();
    /* Clean descriptor table control register. */
    pdma->DSCT[u32ModChannId].CTL = 0UL;

    /* Enable the channel */
    pdma->CHCTL |= (1UL << u32ModChannId);
    rt_hw_interrupt_enable(level);
}

static inline void nu_pdma_channel_disable(int i32ModChnID)
{
    rt_base_t level;
    PDMA_T *pdma = NU_PDMA_GET_BASE(i32ModChnID);

    level = rt_hw_interrupt_disable();
    pdma->CHCTL &= ~(1UL << NU_PDMA_GET_MOD_CHIDX(i32ModChnID));
    rt_hw_interrupt_enable(level);
}

static inline void nu_pdma_channel_reset(int i32ModChnID)
{
    PDMA_T *pdma = NU_PDMA_GET_BASE(i32ModChnID);
    int u32ModChannId = NU_PDMA_GET_MOD_CHIDX(i32ModChnID);
    rt_uint32_t timeout = 0x100000UL;

    pdma->CHRST = (1UL << u32ModChannId);

    /* Wait for cleared channel CHCTL. */
    while ((pdma->CHCTL & (1UL << u32ModChannId)) && (timeout-- > 0U))
    {
    }
}

void nu_pdma_channel_reset_user(int i32ChannID)
{
    nu_pdma_channel_reset(i32ChannID);
}

void nu_pdma_channel_terminate(int i32ModChnID)
{
    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_pdma_channel_terminate;
    }

    /* Reset specified channel. */
    nu_pdma_channel_reset(i32ModChnID);

    /* Enable specified channel after reset. */
    nu_pdma_channel_enable(i32ModChnID);

exit_pdma_channel_terminate:

    return;
}

static rt_err_t nu_pdma_timeout_set(int i32ModChnID, int i32Timeout_us)
{
#if !defined(PDMA_INTSTS_REQTOFn_Msk)
    return RT_EOK;
#else
    rt_err_t ret = -RT_EINVAL;
    PDMA_T *pdma = RT_NULL;
    rt_uint32_t u32ModChannId;

#if defined(LPPDMA)
    if (NU_PDMA_GET_MOD_IDX(i32ModChnID) == LPPDMA_IDX)
    {
        return RT_EOK;
    }
#endif

    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_timeout_set;
    }

    pdma = NU_PDMA_GET_BASE(i32ModChnID);

    u32ModChannId = NU_PDMA_GET_MOD_CHIDX(i32ModChnID);

    nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_u32IdleTimeout_us = i32Timeout_us;

    if (i32Timeout_us > 0)
    {
        rt_uint32_t u32ToClk_Max = 1000000UL / (CLK_GetHCLKFreq() / (1UL << 8));
        rt_uint32_t u32Divider;
        rt_uint32_t u32TOutCnt;

        if (u32ToClk_Max == 0)
        {
            u32ToClk_Max = 1;
        }
        u32Divider = (i32Timeout_us / u32ToClk_Max) / (1UL << 16);
        u32TOutCnt = (i32Timeout_us / u32ToClk_Max) % (1UL << 16);

        LOG_D("[%d] CLK_GetHCLKFreq(): %d, u32ToClk_Max: %d, u32Divider: %d, u32TOutCnt:%d",
              u32ModChannId, CLK_GetHCLKFreq(), u32ToClk_Max, u32Divider, u32TOutCnt);

        PDMA_DisableTimeout(pdma, 1 << u32ModChannId);
        PDMA_EnableInt(pdma, u32ModChannId, PDMA_INT_TIMEOUT); // Interrupt type

        if (u32Divider > 7)
        {
            u32Divider = 7;
            u32TOutCnt = 0xFFFFU;
        }

#if defined(PDMA_TOUTPSC_TOUTPSC1_Pos)
        if (i32Timeout_us && u32ModChannId <= 1)
        {
            rt_uint32_t shift = PDMA_TOUTPSC_TOUTPSC1_Pos * u32ModChannId;
            pdma->TOUTPSC = (pdma->TOUTPSC & ~(0x7UL << shift)) | (u32Divider << shift);
            PDMA_SetTimeOut(pdma, u32ModChannId, 1, u32TOutCnt);
        }
        else
        {
            PDMA_DisableInt(pdma, u32ModChannId, PDMA_INT_TIMEOUT); // Interrupt type
            PDMA_DisableTimeout(pdma, 1 << u32ModChannId);
        }
#else
        if (u32ModChannId < 8)
        {
            rt_uint32_t shift = 4UL * u32ModChannId;
            pdma->TOUTPSC0_7 = (pdma->TOUTPSC0_7 & ~(0x7UL << shift)) | (u32Divider << shift);
        }
        else
        {
            rt_uint32_t shift = 4UL * (u32ModChannId % 8);
            pdma->TOUTPSC8_15 = (pdma->TOUTPSC8_15 & ~(0x7UL << shift)) | (u32Divider << shift);
        }

        PDMA_SetTimeOut(pdma, u32ModChannId, 1, u32TOutCnt);
#endif

        ret = RT_EOK;
    }
    else
    {
        PDMA_DisableInt(pdma, u32ModChannId, PDMA_INT_TIMEOUT); // Interrupt type
        PDMA_DisableTimeout(pdma, 1 << u32ModChannId);
        ret = RT_EOK;
    }

exit_nu_pdma_timeout_set:

    return ret;
#endif
}

static void _nu_pdma_sgtbls_free(int i32ModChnID, nu_pdma_chn_t *psPdmaChann);

int nu_pdma_channel_allocate(rt_int32_t i32PeripType)
{
    int i32PeripCtlIdx, j, end_idx;

    nu_pdma_init();

    if ((j = NU_PDMA_GET_IDX(i32PeripType)) >= PDMA_CNT)
    {
        goto exit_nu_pdma_channel_allocate;
    }

    if ((i32PeripCtlIdx = nu_pdma_peripheral_query(i32PeripType)) < 0)
    {
        goto exit_nu_pdma_channel_allocate;
    }

    end_idx = PDMA_CNT;
#if defined(LPPDMA)
    if (j == LPPDMA_IDX)
    {
        end_idx = LPPDMA_IDX + 1;
    }
    else
    {
        end_idx = LPPDMA_IDX;
    }
#endif

    for (; j < end_idx; j++)
    {
        pdma_chid_t mod_chn_id;
        rt_base_t level;
        rt_bool_t allocated = RT_FALSE;

        level = rt_hw_interrupt_disable();
        /* Find the position of first '0' in nu_pdma_chn_mask_arr[j]. */
        mod_chn_id.u16ChnIdx = nu_cto(nu_pdma_chn_mask_arr[j]);
        if (mod_chn_id.u16ChnIdx < PDMA_CH_MAX)
        {
            mod_chn_id.u16ModIdx = j;
            nu_pdma_chn_mask_arr[j] |= (1UL << mod_chn_id.u16ChnIdx);
            allocated = RT_TRUE;
        }
        rt_hw_interrupt_enable(level);

        if (allocated)
        {
            rt_memset(&nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(mod_chn_id.u32ChID)], 0x00, sizeof(nu_pdma_chn_t));

            /* Set idx number of g_nu_pdma_peripheral_ctl_pool */
            nu_pdma_periph_ctrl_fill(mod_chn_id.u32ChID, i32PeripCtlIdx);

            /* Reset channel */
            nu_pdma_channel_terminate(mod_chn_id.u32ChID);

            return mod_chn_id.u32ChID;
        }
    }

exit_nu_pdma_channel_allocate:

    // No channel available
    return -RT_ERROR;
}

rt_err_t nu_pdma_channel_free(int i32ModChnID)
{
    rt_err_t ret = -RT_EINVAL;

    if (!nu_pdma_inited)
    {
        goto exit_nu_pdma_channel_free;
    }

    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_channel_free;
    }

    if ((NU_PDMA_GET_MOD_IDX(i32ModChnID) < PDMA_CNT) && (NU_PDMA_GET_MOD_IDX(i32ModChnID) >= 0))
    {
        rt_base_t level;
        nu_pdma_chn_t *psPdmaChann = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)];

        nu_pdma_channel_disable(i32ModChnID);
        _nu_pdma_sgtbls_free(i32ModChnID, psPdmaChann);

        level = rt_hw_interrupt_disable();
        nu_pdma_chn_mask_arr[NU_PDMA_GET_MOD_IDX(i32ModChnID)] &= ~(1UL << NU_PDMA_GET_MOD_CHIDX(i32ModChnID));
        rt_hw_interrupt_enable(level);
        ret = RT_EOK;
    }

exit_nu_pdma_channel_free:

    return ret;
}

rt_err_t nu_pdma_filtering_set(int i32ModChnID, rt_uint32_t u32EventFilter)
{
    rt_err_t ret = -RT_EINVAL;
    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_filtering_set;
    }

    nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_u32EventFilter = u32EventFilter;

    ret = RT_EOK;

exit_nu_pdma_filtering_set:

    return ret;
}

rt_uint32_t nu_pdma_filtering_get(int i32ModChnID)
{
    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_filtering_get;
    }

    return nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_u32EventFilter;

exit_nu_pdma_filtering_get:

    return 0;
}

rt_err_t nu_pdma_callback_register(int i32ModChnID, nu_pdma_chn_cb_t psChnCb)
{
    rt_err_t ret = -RT_EINVAL;
    nu_pdma_chn_cb_t psChnCb_Current = RT_NULL;

    RT_ASSERT(psChnCb != RT_NULL);

    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_callback_register;
    }

    switch (psChnCb->m_eCBType)
    {
    case eCBType_Event:
        psChnCb_Current = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_sCB_Event;
        break;
    case eCBType_Trigger:
        psChnCb_Current = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_sCB_Trigger;
        break;
    case eCBType_Disable:
        psChnCb_Current = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_sCB_Disable;
        break;
    default:
        goto exit_nu_pdma_callback_register;
    }

    psChnCb_Current->m_pfnCBHandler = psChnCb->m_pfnCBHandler;
    psChnCb_Current->m_pvUserData = psChnCb->m_pvUserData;

    ret = RT_EOK;

exit_nu_pdma_callback_register:

    return ret;
}

nu_pdma_cb_handler_t nu_pdma_callback_hijack(int i32ModChnID, nu_pdma_cbtype_t eCBType, nu_pdma_chn_cb_t psChnCb_Hijack)
{
    nu_pdma_chn_cb_t psChnCb_Current = RT_NULL;
    struct nu_pdma_chn_cb sChnCB_Tmp;

    RT_ASSERT(psChnCb_Hijack != RT_NULL);

    sChnCB_Tmp.m_pfnCBHandler = RT_NULL;

    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_callback_hijack;
    }

    switch (eCBType)
    {
    case eCBType_Event:
        psChnCb_Current = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_sCB_Event;
        break;
    case eCBType_Trigger:
        psChnCb_Current = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_sCB_Trigger;
        break;
    case eCBType_Disable:
        psChnCb_Current = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_sCB_Disable;
        break;
    default:
        goto exit_nu_pdma_callback_hijack;
    }

    /* Backup */
    sChnCB_Tmp.m_pfnCBHandler = psChnCb_Current->m_pfnCBHandler;
    sChnCB_Tmp.m_pvUserData = psChnCb_Current->m_pvUserData;

    /* Update */
    psChnCb_Current->m_pfnCBHandler = psChnCb_Hijack->m_pfnCBHandler;
    psChnCb_Current->m_pvUserData = psChnCb_Hijack->m_pvUserData;

    /* Restore */
    psChnCb_Hijack->m_pfnCBHandler = sChnCB_Tmp.m_pfnCBHandler;
    psChnCb_Hijack->m_pvUserData = sChnCB_Tmp.m_pvUserData;

exit_nu_pdma_callback_hijack:

    return sChnCB_Tmp.m_pfnCBHandler;
}

int nu_pdma_non_transfer_count_get(rt_int32_t i32ModChnID)
{
    PDMA_T *pdma = NU_PDMA_GET_BASE(i32ModChnID);
    return ((pdma->DSCT[NU_PDMA_GET_MOD_CHIDX(i32ModChnID)].CTL & PDMA_DSCT_CTL_TXCNT_Msk) >> PDMA_DSCT_CTL_TXCNT_Pos) + 1;
}

int nu_pdma_transferred_byte_get(rt_int32_t i32ModChnID, rt_int32_t i32TriggerByteLen)
{
    int i32BitWidth = 0;
    int cur_txcnt = 0;
    PDMA_T *pdma;

    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_transferred_byte_get;
    }

    pdma = NU_PDMA_GET_BASE(i32ModChnID);

    i32BitWidth = pdma->DSCT[NU_PDMA_GET_MOD_CHIDX(i32ModChnID)].CTL & PDMA_DSCT_CTL_TXWIDTH_Msk;
    i32BitWidth = (i32BitWidth == PDMA_WIDTH_8) ? 1 : (i32BitWidth == PDMA_WIDTH_16) ? 2
                                                  : (i32BitWidth == PDMA_WIDTH_32)   ? 4
                                                                                     : 0;

    cur_txcnt = nu_pdma_non_transfer_count_get(i32ModChnID);

    return (i32TriggerByteLen - (cur_txcnt)*i32BitWidth);

exit_nu_pdma_transferred_byte_get:

    return -1;
}

nu_pdma_memctrl_t nu_pdma_channel_memctrl_get(int i32ModChnID)
{
    nu_pdma_memctrl_t eMemCtrl = eMemCtl_Undefined;

    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_channel_memctrl_get;
    }

    eMemCtrl = nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_spPeripCtl.m_eMemCtl;

exit_nu_pdma_channel_memctrl_get:

    return eMemCtrl;
}

rt_err_t nu_pdma_channel_memctrl_set(int i32ModChnID, nu_pdma_memctrl_t eMemCtrl)
{
    rt_err_t ret = -RT_EINVAL;
    nu_pdma_chn_t *psPdmaChann = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)];

    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_channel_memctrl_set;
    }
    else if ((eMemCtrl < eMemCtl_SrcFix_DstFix) || (eMemCtrl > eMemCtl_SrcInc_DstInc))
    {
        goto exit_nu_pdma_channel_memctrl_set;
    }

    /* PDMA_MEM/SAR_FIX/BURST mode is not supported. */
    if ((psPdmaChann->m_spPeripCtl.m_u32Peripheral == PDMA_MEM) &&
        ((eMemCtrl == eMemCtl_SrcFix_DstInc) || (eMemCtrl == eMemCtl_SrcFix_DstFix)))
    {
        goto exit_nu_pdma_channel_memctrl_set;
    }

    nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_spPeripCtl.m_eMemCtl = eMemCtrl;

    ret = RT_EOK;

exit_nu_pdma_channel_memctrl_set:

    return ret;
}

static void nu_pdma_channel_memctrl_fill(nu_pdma_memctrl_t eMemCtl, rt_uint32_t *pu32SrcCtl, rt_uint32_t *pu32DstCtl)
{
    switch ((int)eMemCtl)
    {
    case eMemCtl_SrcFix_DstFix:
        *pu32SrcCtl = PDMA_SAR_FIX;
        *pu32DstCtl = PDMA_DAR_FIX;
        break;
    case eMemCtl_SrcFix_DstInc:
        *pu32SrcCtl = PDMA_SAR_FIX;
        *pu32DstCtl = PDMA_DAR_INC;
        break;
    case eMemCtl_SrcInc_DstFix:
        *pu32SrcCtl = PDMA_SAR_INC;
        *pu32DstCtl = PDMA_DAR_FIX;
        break;
    case eMemCtl_SrcInc_DstInc:
        *pu32SrcCtl = PDMA_SAR_INC;
        *pu32DstCtl = PDMA_DAR_INC;
        break;
    default:
        break;
    }
}

/* This is for Scatter-gather DMA. */
rt_err_t nu_pdma_desc_setup(int i32ModChnID, nu_pdma_desc_t dma_desc, rt_uint32_t u32DataWidth, rt_uint32_t u32AddrSrc,
                            rt_uint32_t u32AddrDst, rt_int32_t i32TransferCnt, nu_pdma_desc_t next, rt_uint32_t u32BeSilent)
{
    nu_pdma_periph_ctl_t *psPeriphCtl = RT_NULL;
    PDMA_T *pdma = RT_NULL;
    int isPdmaDescReg = 0;

    rt_uint32_t u32SrcCtl = 0;
    rt_uint32_t u32DstCtl = 0;

    rt_err_t ret = -RT_EINVAL;

    LOG_D("[%s] ch=%d, desc=0x%08x, width=%d, src=0x%08x, dst=0x%08x, cnt=%d, next=0x%08x, silent=%d",
          __func__, i32ModChnID, (rt_uint32_t)dma_desc, u32DataWidth, u32AddrSrc, u32AddrDst,
          i32TransferCnt, (rt_uint32_t)next, u32BeSilent);

    if (!dma_desc)
    {
        LOG_E("[%s] ch=%d: dma_desc is NULL.", __func__, i32ModChnID);
        goto exit_nu_pdma_desc_setup;
    }
    else if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        LOG_E("[%s] ch=%d: channel is not allocated.", __func__, i32ModChnID);
        goto exit_nu_pdma_desc_setup;
    }
    else if (!(u32DataWidth == 8 || u32DataWidth == 16 || u32DataWidth == 32))
    {
        LOG_E("[%s] ch=%d: invalid data width %d (must be 8/16/32).", __func__, i32ModChnID, u32DataWidth);
        goto exit_nu_pdma_desc_setup;
    }
    else if ((u32AddrSrc % (u32DataWidth / 8)) || (u32AddrDst % (u32DataWidth / 8)))
    {
        LOG_E("[%s] ch=%d: unaligned address src=0x%08x, dst=0x%08x for width %d.",
              __func__, i32ModChnID, u32AddrSrc, u32AddrDst, u32DataWidth);
        goto exit_nu_pdma_desc_setup;
    }
    else if ((i32TransferCnt <= 0) || (i32TransferCnt > NU_PDMA_MAX_TXCNT))
    {
        LOG_E("[%s] ch=%d: transfer count %d out of range (1..%d).",
              __func__, i32ModChnID, i32TransferCnt, NU_PDMA_MAX_TXCNT);
        goto exit_nu_pdma_desc_setup;
    }

    pdma = NU_PDMA_GET_BASE(i32ModChnID);

    for (int i = 0; i < PDMA_CH_MAX; i++)
    {
        if ((nu_pdma_desc_t)&pdma->DSCT[i] == dma_desc)
        {
            isPdmaDescReg = 1;
            break;
        }
    }

    psPeriphCtl = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_spPeripCtl;

    nu_pdma_channel_memctrl_fill(psPeriphCtl->m_eMemCtl, &u32SrcCtl, &u32DstCtl);

    dma_desc->CTL = ((i32TransferCnt - 1) << PDMA_DSCT_CTL_TXCNT_Pos) |
                    ((u32DataWidth == 8) ? PDMA_WIDTH_8 : (u32DataWidth == 16) ? PDMA_WIDTH_16
                                                                               : PDMA_WIDTH_32) |
                    u32SrcCtl |
                    u32DstCtl |
                    ((isPdmaDescReg) ? PDMA_OP_STOP : PDMA_OP_BASIC);

    dma_desc->SA = u32AddrSrc;
    dma_desc->DA = u32AddrDst;
    dma_desc->NEXT = 0; /* Terminating node by default. */

    if (psPeriphCtl->m_u32Peripheral == PDMA_MEM)
    {
        /* For M2M transfer */
        dma_desc->CTL |= (PDMA_REQ_BURST | PDMA_BURST_32);
    }
    else
    {
        /* For P2M and M2P transfer */
        dma_desc->CTL |= (PDMA_REQ_SINGLE);
    }

    if (next)
    {
        /* Link to Next and modify to scatter-gather DMA mode. */
#if defined(PDMA_SCATBA_SCATBA_Msk)
        dma_desc->NEXT = (rt_uint32_t)next - (pdma->SCATBA);
#else
        dma_desc->NEXT = (rt_uint32_t)next;
#endif
        dma_desc->CTL = (dma_desc->CTL & ~PDMA_DSCT_CTL_OPMODE_Msk) | PDMA_OP_SCATTER;
    }

    /* Be silent */
    if (u32BeSilent)
    {
        dma_desc->CTL |= PDMA_DSCT_CTL_TBINTDIS_Msk;
    }

    LOG_D("[%s] ch=%d: desc setup done, CTL=0x%08x, SA=0x%08x, DA=0x%08x, NEXT=0x%08x",
          __func__, i32ModChnID, dma_desc->CTL, dma_desc->SA, dma_desc->DA, dma_desc->NEXT);

    ret = RT_EOK;

exit_nu_pdma_desc_setup:

    return ret;
}

static int nu_pdma_sgtbls_token_allocate(nu_pdma_t psPDMA)
{
    int idx, i;

    for (i = 0; i < DEF_SGTBL_TOKEN_NUM; i++)
    {
        if ((idx = nu_ctz(psPDMA->m_u32SGTblToken[i])) != 32)
        {
            psPDMA->m_u32SGTblToken[i] &= ~(1 << idx);
            idx += i * 32;

            return idx;
        }
    }

    /* No available */
    return -1;
}

static void nu_pdma_sgtbls_token_free(nu_pdma_t psPDMA, nu_pdma_desc_t psSgtbls)
{
    int idx = (int)(psSgtbls - &psPDMA->m_psSGTbl[0]);
    RT_ASSERT(idx >= 0);
    RT_ASSERT((idx + 1) <= NU_PDMA_SGTBL_POOL_SIZE);
    psPDMA->m_u32SGTblToken[idx / 32] |= (1 << (idx % 32));
}

void nu_pdma_sgtbls_free(int i32ModChnID, nu_pdma_desc_t *ppsSgtbls, int num)
{
    int i;
    rt_base_t level;
    rt_uint32_t mod_idx = NU_PDMA_GET_MOD_IDX(i32ModChnID);

    RT_ASSERT(ppsSgtbls != RT_NULL);
    RT_ASSERT(num <= NU_PDMA_SG_TBL_MAXSIZE);

    level = rt_hw_interrupt_disable();

    for (i = 0; i < num; i++)
    {
        if (ppsSgtbls[i] != RT_NULL)
        {
            nu_pdma_sgtbls_token_free(&nu_pdma_arr[mod_idx], ppsSgtbls[i]);
        }

        ppsSgtbls[i] = RT_NULL;
    }

    rt_hw_interrupt_enable(level);
}

rt_err_t nu_pdma_sgtbls_allocate(int i32ModChnID, nu_pdma_desc_t *ppsSgtbls, int num)
{
    int i, idx;
    rt_base_t level;
    rt_uint32_t mod_idx = NU_PDMA_GET_MOD_IDX(i32ModChnID);

    RT_ASSERT(ppsSgtbls);
    RT_ASSERT(num <= NU_PDMA_SG_TBL_MAXSIZE);

    level = rt_hw_interrupt_disable();

    for (i = 0; i < num; i++)
    {
        ppsSgtbls[i] = RT_NULL;
        /* Get token. */
        if ((idx = nu_pdma_sgtbls_token_allocate(&nu_pdma_arr[mod_idx])) < 0)
        {
            goto fail_nu_pdma_sgtbls_allocate;
        }

        ppsSgtbls[i] = (nu_pdma_desc_t)&nu_pdma_arr[mod_idx].m_psSGTbl[idx];
    }

    rt_hw_interrupt_enable(level);

    return RT_EOK;

fail_nu_pdma_sgtbls_allocate:

    /* Release allocated tables. */
    nu_pdma_sgtbls_free(i32ModChnID, ppsSgtbls, i);

    rt_hw_interrupt_enable(level);

    LOG_E("No available sgtbl.");
    return -RT_ERROR;
}

static rt_err_t nu_pdma_sgtbls_valid(int i32ModChnID, nu_pdma_desc_t head)
{
#if !defined(PDMA_SCATBA_SCATBA_Msk)
    return RT_EOK;
#else
    PDMA_T *pdma = NU_PDMA_GET_BASE(i32ModChnID);

    rt_uint32_t node_addr;
    nu_pdma_desc_t node = head;

    do
    {
        node_addr = (rt_uint32_t)node;
        if ((node_addr < pdma->SCATBA) || (node_addr - pdma->SCATBA) >= NU_PDMA_SG_LIMITED_DISTANCE)
        {
            LOG_E("The distance is over %d between 0x%08x and 0x%08x.", NU_PDMA_SG_LIMITED_DISTANCE, pdma->SCATBA, node);
            LOG_E("Please use nu_pdma_sgtbl_allocate to allocate valid sg-table.");
            return -RT_ERROR;
        }

        node = (nu_pdma_desc_t)(node->NEXT + pdma->SCATBA);

    } while (((rt_uint32_t)node != pdma->SCATBA) && (node != head));

    return RT_EOK;
#endif
}

static void _nu_pdma_transfer(int i32ModChnID, rt_uint32_t u32Peripheral, nu_pdma_desc_t head, rt_uint32_t u32IdleTimeout_us)
{
    PDMA_T *pdma = NU_PDMA_GET_BASE(i32ModChnID);
    nu_pdma_chn_t *psPdmaChann = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)];

#if defined(RT_USING_CACHE) && defined(__DCACHE_PRESENT) && (__DCACHE_PRESENT == 1U)
    {
        nu_pdma_desc_t next = head;
        while (next != RT_NULL)
        {
            rt_uint32_t u32TxCnt = ((next->CTL & PDMA_DSCT_CTL_TXCNT_Msk) >> PDMA_DSCT_CTL_TXCNT_Pos) + 1U;
            rt_uint32_t u32DataWidth = (1UL << ((next->CTL & PDMA_DSCT_CTL_TXWIDTH_Msk) >> PDMA_DSCT_CTL_TXWIDTH_Pos));
            rt_uint32_t u32SrcCtl = (next->CTL & PDMA_DSCT_CTL_SAINC_Msk);
            rt_uint32_t u32DstCtl = (next->CTL & PDMA_DSCT_CTL_DAINC_Msk);
            rt_uint32_t u32FlushLen = u32TxCnt * u32DataWidth;
            nu_pdma_desc_t next_desc = (nu_pdma_desc_t)next->NEXT;

            if (u32SrcCtl == PDMA_SAR_INC)
            {
                rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH | RT_HW_CACHE_INVALIDATE, (void *)next->SA, (int)u32FlushLen);
            }
            if (u32DstCtl == PDMA_DAR_INC)
            {
                rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH | RT_HW_CACHE_INVALIDATE, (void *)next->DA, (int)u32FlushLen);
            }
            rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH | RT_HW_CACHE_INVALIDATE, (void *)next, (int)sizeof(DSCT_T));

            next = next_desc;
            if (next == head)
            {
                break;
            }
        }
    }
#endif

#if defined(PDMA_INTSTS_REQTOFn_Msk)
    PDMA_DisableTimeout(pdma, 1 << NU_PDMA_GET_MOD_CHIDX(i32ModChnID));
#endif

    PDMA_EnableInt(pdma, NU_PDMA_GET_MOD_CHIDX(i32ModChnID), PDMA_INT_TRANS_DONE);

#if defined(PDMA_INTSTS_REQTOFn_Msk)
    nu_pdma_timeout_set(i32ModChnID, u32IdleTimeout_us);
#endif

    /* Set scatter-gather mode and head */
    /* Take care the head structure, you should make sure cache-coherence. */
    PDMA_SetTransferMode(pdma,
                         NU_PDMA_GET_MOD_CHIDX(i32ModChnID),
                         u32Peripheral,
                         (head->NEXT != 0) ? 1 : 0,
                         (rt_uint32_t)head);

    /* If peripheral is M2M, trigger it. */
    if (u32Peripheral == PDMA_MEM)
    {
        PDMA_Trigger(pdma, NU_PDMA_GET_MOD_CHIDX(i32ModChnID));
    }
    else if (psPdmaChann->m_sCB_Trigger.m_pfnCBHandler)
    {
        psPdmaChann->m_sCB_Trigger.m_pfnCBHandler(psPdmaChann->m_sCB_Trigger.m_pvUserData, psPdmaChann->m_sCB_Trigger.m_u32Reserved);
    }
}

static void _nu_pdma_sgtbls_free(int i32ModChnID, nu_pdma_chn_t *psPdmaChann)
{
    if (psPdmaChann->m_ppsSgtbl)
    {
        nu_pdma_sgtbls_free(i32ModChnID, psPdmaChann->m_ppsSgtbl, psPdmaChann->m_u32WantedSGTblNum);
        rt_free_align((void *)psPdmaChann->m_ppsSgtbl);
        psPdmaChann->m_ppsSgtbl = RT_NULL;
    }
    psPdmaChann->m_u32WantedSGTblNum = 0;
}

static rt_err_t _nu_pdma_transfer_chain(int i32ModChnID, rt_uint32_t u32DataWidth, rt_uint32_t u32AddrSrc, rt_uint32_t u32AddrDst, rt_uint32_t u32TransferCnt, rt_uint32_t u32IdleTimeout_us)
{
    int i = 0;
    rt_err_t ret = -RT_ERROR;
    nu_pdma_periph_ctl_t *psPeriphCtl = RT_NULL;
    nu_pdma_chn_t *psPdmaChann = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)];

    nu_pdma_memctrl_t eMemCtl = nu_pdma_channel_memctrl_get(i32ModChnID);

    rt_uint32_t u32Offset = 0;
    rt_uint32_t u32TxCnt = 0;

    if (u32TransferCnt == 0)
    {
        return -RT_EINVAL;
    }

    psPeriphCtl = &psPdmaChann->m_spPeripCtl;

    rt_uint32_t needed = (u32TransferCnt + NU_PDMA_MAX_TXCNT - 1U) / NU_PDMA_MAX_TXCNT;

    if (needed > psPdmaChann->m_u32WantedSGTblNum)
    {
        _nu_pdma_sgtbls_free(i32ModChnID, psPdmaChann);

        psPdmaChann->m_ppsSgtbl = (nu_pdma_desc_t *)rt_malloc_align(sizeof(nu_pdma_desc_t) * needed, 32);

        if (!psPdmaChann->m_ppsSgtbl)
        {
            goto exit__nu_pdma_transfer_chain;
        }

        psPdmaChann->m_u32WantedSGTblNum = needed;

        ret = nu_pdma_sgtbls_allocate(i32ModChnID, psPdmaChann->m_ppsSgtbl, psPdmaChann->m_u32WantedSGTblNum);
        if (ret != RT_EOK)
        {
            goto exit__nu_pdma_transfer_chain;
        }
    }

    for (i = 0; i < needed; i++)
    {
        u32TxCnt = (u32TransferCnt > NU_PDMA_MAX_TXCNT) ? NU_PDMA_MAX_TXCNT : u32TransferCnt;

        ret = nu_pdma_desc_setup(i32ModChnID,
                                 psPdmaChann->m_ppsSgtbl[i],
                                 u32DataWidth,
                                 (eMemCtl & 0x2ul) ? u32AddrSrc + u32Offset : u32AddrSrc, /* Src address is Inc or not. */
                                 (eMemCtl & 0x1ul) ? u32AddrDst + u32Offset : u32AddrDst, /* Dst address is Inc or not. */
                                 u32TxCnt,
                                 ((i + 1) == needed) ? RT_NULL : psPdmaChann->m_ppsSgtbl[i + 1],
                                 ((i + 1) == needed) ? 0 : 1); // Silent, w/o TD interrupt

        if (ret != RT_EOK)
        {
            goto exit__nu_pdma_transfer_chain;
        }

        u32TransferCnt -= u32TxCnt;
        u32Offset += (u32TxCnt * u32DataWidth / 8);
    }

    _nu_pdma_transfer(i32ModChnID, psPeriphCtl->m_u32Peripheral, psPdmaChann->m_ppsSgtbl[0], u32IdleTimeout_us);

    ret = RT_EOK;

    return ret;

exit__nu_pdma_transfer_chain:

    _nu_pdma_sgtbls_free(i32ModChnID, psPdmaChann);

    return ret;
}

rt_err_t nu_pdma_transfer(int i32ModChnID, rt_uint32_t u32DataWidth, rt_uint32_t u32AddrSrc, rt_uint32_t u32AddrDst, rt_uint32_t u32TransferCnt, rt_uint32_t u32IdleTimeout_us)
{
    rt_err_t ret = -RT_EINVAL;
    PDMA_T *pdma = NU_PDMA_GET_BASE(i32ModChnID);
    nu_pdma_desc_t head;
    nu_pdma_chn_t *psPdmaChann;

    nu_pdma_periph_ctl_t *psPeriphCtl = RT_NULL;

    if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_transfer;
    }
    else if (!u32TransferCnt)
    {
        goto exit_nu_pdma_transfer;
    }
    else if (u32TransferCnt > NU_PDMA_MAX_TXCNT)
    {
        return _nu_pdma_transfer_chain(i32ModChnID, u32DataWidth, u32AddrSrc, u32AddrDst, u32TransferCnt, u32IdleTimeout_us);
    }

    psPdmaChann = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)];
    psPeriphCtl = &psPdmaChann->m_spPeripCtl;

    head = &pdma->DSCT[NU_PDMA_GET_MOD_CHIDX(i32ModChnID)];

    ret = nu_pdma_desc_setup(i32ModChnID,
                             head,
                             u32DataWidth,
                             u32AddrSrc,
                             u32AddrDst,
                             u32TransferCnt,
                             RT_NULL,
                             0);
    if (ret != RT_EOK)
    {
        goto exit_nu_pdma_transfer;
    }

    _nu_pdma_transfer(i32ModChnID, psPeriphCtl->m_u32Peripheral, head, u32IdleTimeout_us);

    ret = RT_EOK;

exit_nu_pdma_transfer:

    return ret;
}

rt_err_t nu_pdma_sg_transfer(int i32ModChnID, nu_pdma_desc_t head, rt_uint32_t u32IdleTimeout_us)
{
    rt_err_t ret = -RT_EINVAL;
    nu_pdma_periph_ctl_t *psPeriphCtl = RT_NULL;

    if (!head)
    {
        goto exit_nu_pdma_sg_transfer;
    }
    else if (nu_pdma_check_is_nonallocated(i32ModChnID))
    {
        goto exit_nu_pdma_sg_transfer;
    }
    else if ((ret = nu_pdma_sgtbls_valid(i32ModChnID, head)) != RT_EOK) /* Check SG-tbls. */
    {
        goto exit_nu_pdma_sg_transfer;
    }

    psPeriphCtl = &nu_pdma_chn_arr[NU_PDMA_GET_ARRAY_IDX(i32ModChnID)].m_spPeripCtl;

    _nu_pdma_transfer(i32ModChnID, psPeriphCtl->m_u32Peripheral, head, u32IdleTimeout_us);

    ret = RT_EOK;

exit_nu_pdma_sg_transfer:

    return ret;
}

static void nu_pdma_isr_dispatch_channel(PDMA_T *pdma, int module_id, int ch_idx,
                                         rt_uint32_t abtsts, rt_uint32_t tdsts,
                                         rt_uint32_t unalignsts, rt_uint32_t reqto_ch)
{
    rt_uint32_t ch_mask = (1UL << ch_idx);
    int flat_idx = ch_idx + (module_id * PDMA_CH_MAX);
    nu_pdma_chn_t *dma_chn = &nu_pdma_chn_arr[flat_idx];
    int ch_event = 0;

    if (!(nu_pdma_chn_mask_arr[module_id] & ch_mask) || (dma_chn->m_sCB_Event.m_pfnCBHandler == RT_NULL))
    {
        return;
    }

    if (abtsts & ch_mask)
    {
        ch_event |= NU_PDMA_EVENT_ABORT;
    }
    if (tdsts & ch_mask)
    {
        ch_event |= NU_PDMA_EVENT_TRANSFER_DONE;
    }
    if (unalignsts & ch_mask)
    {
        ch_event |= NU_PDMA_EVENT_ALIGNMENT;
    }
#if defined(PDMA_INTSTS_REQTOFn_Msk)
    if (reqto_ch & ch_mask)
    {
        PDMA_DisableTimeout(pdma, ch_mask);
        ch_event |= NU_PDMA_EVENT_TIMEOUT;
    }
#else
    RT_UNUSED(pdma);
    RT_UNUSED(reqto_ch);
#endif

    if (dma_chn->m_sCB_Disable.m_pfnCBHandler != RT_NULL)
    {
        dma_chn->m_sCB_Disable.m_pfnCBHandler(dma_chn->m_sCB_Disable.m_pvUserData, dma_chn->m_sCB_Disable.m_u32Reserved);
    }
    if (dma_chn->m_u32EventFilter & ch_event)
    {
        dma_chn->m_sCB_Event.m_pfnCBHandler(dma_chn->m_sCB_Event.m_pvUserData, ch_event);
    }

#if defined(PDMA_INTSTS_REQTOFn_Msk)
    if (reqto_ch & ch_mask)
    {
        nu_pdma_timeout_set(NU_PDMA_SET_REQ_SRC_ID(module_id, ch_idx), dma_chn->m_u32IdleTimeout_us);
    }
#endif
}

void pdma_isr(PDMA_T *pdma, int idx)
{
    int i;

    rt_uint32_t intsts = PDMA_GET_INT_STATUS(pdma);
    rt_uint32_t abtsts = PDMA_GET_ABORT_STS(pdma);
    rt_uint32_t tdsts = PDMA_GET_TD_STS(pdma);
    rt_uint32_t unalignsts = PDMA_GET_ALIGN_STS(pdma);
#if defined(PDMA_INTSTS_REQTOFn_Msk)
    rt_uint32_t reqto = intsts & PDMA_INTSTS_REQTOFn_Msk;
    rt_uint32_t reqto_ch = (reqto >> PDMA_INTSTS_REQTOFn_Pos);
#else
    rt_uint32_t reqto = 0;
    rt_uint32_t reqto_ch = 0;
#endif
    rt_uint32_t allch_sts = (reqto_ch | tdsts | abtsts | unalignsts);

    if (intsts & PDMA_INTSTS_ABTIF_Msk)
    {
        PDMA_CLR_ABORT_FLAG(pdma, abtsts);
    }
    if (intsts & PDMA_INTSTS_TDIF_Msk)
    {
        PDMA_CLR_TD_FLAG(pdma, tdsts);
    }
    if (intsts & PDMA_INTSTS_ALIGNF_Msk)
    {
        PDMA_CLR_ALIGN_FLAG(pdma, unalignsts);
    }
    if (reqto)
    {
        pdma->INTSTS = reqto;
    }

    while ((i = nu_ctz(allch_sts)) < PDMA_CH_MAX)
    {
        nu_pdma_isr_dispatch_channel(pdma, idx, i, abtsts, tdsts, unalignsts, reqto_ch);
        allch_sts &= ~(1UL << i);
    }
}

#if defined(PDMA0)
MAKE_PDMA_ISR(0);
#endif

#if defined(PDMA1)
MAKE_PDMA_ISR(1);
#endif

#if defined(LPPDMA)
void LPPDMA_IRQHandler(void)
{
    rt_interrupt_enter();
    pdma_isr((PDMA_T *)LPPDMA, LPPDMA_IDX);
    rt_interrupt_leave();
}
#endif

static void nu_pdma_memfun_actor_init(void)
{
    int i = 0;
    nu_pdma_init();
    for (i = 0; i < NU_PDMA_MEMFUN_ACTOR_MAX; i++)
    {
        rt_memset(&nu_pdma_memfun_actor_arr[i], 0, sizeof(struct nu_pdma_memfun_actor));
        if (-(RT_ERROR) != (nu_pdma_memfun_actor_arr[i].m_i32ModChnID = nu_pdma_channel_allocate(PDMA_MEM)))
        {
            nu_pdma_memfun_actor_arr[i].m_psSemMemFun = rt_sem_create("memactor_sem", 0, RT_IPC_FLAG_FIFO);
            RT_ASSERT(nu_pdma_memfun_actor_arr[i].m_psSemMemFun != RT_NULL);
        }
        else
        {
            break;
        }
    }
    if (i > 0)
    {
        nu_pdma_memfun_actor_maxnum = i;
        nu_pdma_memfun_actor_mask = ~(((1 << i) - 1));

        nu_pdma_memfun_actor_pool_sem = rt_sem_create("mempool_sem", nu_pdma_memfun_actor_maxnum, RT_IPC_FLAG_FIFO);
        RT_ASSERT(nu_pdma_memfun_actor_pool_sem != RT_NULL);

        nu_pdma_memfun_actor_pool_lock = rt_mutex_create("mempool_lock", RT_IPC_FLAG_PRIO);
        RT_ASSERT(nu_pdma_memfun_actor_pool_lock != RT_NULL);
    }
}

static void nu_pdma_memfun_cb(void *pvUserData, rt_uint32_t u32Events)
{
    rt_err_t result = RT_EOK;

    nu_pdma_memfun_actor_t psMemFunActor = (nu_pdma_memfun_actor_t)pvUserData;
    psMemFunActor->m_u32Result = u32Events;

    result = rt_sem_release(psMemFunActor->m_psSemMemFun);
    RT_ASSERT(result == RT_EOK);
}

static int nu_pdma_memfun_employ(void)
{
    int idx = -1;
    rt_err_t result = RT_EOK;

    /* Headhunter */
    if (nu_pdma_memfun_actor_pool_sem &&
        ((result = rt_sem_take(nu_pdma_memfun_actor_pool_sem, RT_WAITING_FOREVER)) == RT_EOK))
    {
        RT_ASSERT(result == RT_EOK);

        result = rt_mutex_take(nu_pdma_memfun_actor_pool_lock, RT_WAITING_FOREVER);
        RT_ASSERT(result == RT_EOK);

        /* Find the position of first '0' in nu_pdma_memfun_actor_mask. */
        idx = nu_cto(nu_pdma_memfun_actor_mask);
        if (idx != 32)
        {
            nu_pdma_memfun_actor_mask |= (1 << idx);
        }
        else
        {
            idx = -1;
        }
        result = rt_mutex_release(nu_pdma_memfun_actor_pool_lock);
        RT_ASSERT(result == RT_EOK);
    }

    return idx;
}

static rt_size_t nu_pdma_memfun(void *dest, void *src, rt_uint32_t u32DataWidth, unsigned int u32TransferCnt, nu_pdma_memctrl_t eMemCtl)
{
    nu_pdma_memfun_actor_t psMemFunActor = RT_NULL;
    struct nu_pdma_chn_cb sChnCB;
    rt_err_t result = -RT_ERROR;

    int idx;
    rt_size_t ret = 0;

    /* Employ actor */
    idx = nu_pdma_memfun_employ();
    if (idx < 0)
    {
        return 0;
    }

    psMemFunActor = &nu_pdma_memfun_actor_arr[idx];

    /* Set PDMA memory control to eMemCtl. */
    nu_pdma_channel_memctrl_set(psMemFunActor->m_i32ModChnID, eMemCtl);

    /* Register ISR callback function */
    sChnCB.m_eCBType = eCBType_Event;
    sChnCB.m_pfnCBHandler = nu_pdma_memfun_cb;
    sChnCB.m_pvUserData = (void *)psMemFunActor;

    nu_pdma_filtering_set(psMemFunActor->m_i32ModChnID, NU_PDMA_EVENT_ABORT | NU_PDMA_EVENT_TRANSFER_DONE);
    nu_pdma_callback_register(psMemFunActor->m_i32ModChnID, &sChnCB);

    psMemFunActor->m_u32Result = 0;

    /* Trigger it */
    result = nu_pdma_transfer(psMemFunActor->m_i32ModChnID,
                              u32DataWidth,
                              (rt_uint32_t)src,
                              (rt_uint32_t)dest,
                              u32TransferCnt,
                              0);
    if (result == RT_EOK)
    {
        /* Wait it done. */
        result = rt_sem_take(psMemFunActor->m_psSemMemFun, RT_WAITING_FOREVER);
        RT_ASSERT(result == RT_EOK);

        /* Give result if get NU_PDMA_EVENT_TRANSFER_DONE.*/
        if (psMemFunActor->m_u32Result & NU_PDMA_EVENT_TRANSFER_DONE)
        {
            ret += u32TransferCnt;
        }
        else
        {
            ret += (u32TransferCnt - nu_pdma_non_transfer_count_get(psMemFunActor->m_i32ModChnID));
        }

        /* Terminate it if get ABORT event */
        if (psMemFunActor->m_u32Result & NU_PDMA_EVENT_ABORT)
        {
            nu_pdma_channel_terminate(psMemFunActor->m_i32ModChnID);
        }

#if defined(RT_USING_CACHE)
        if ((eMemCtl == eMemCtl_SrcInc_DstInc) || (eMemCtl == eMemCtl_SrcFix_DstInc))
        {
            rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE, dest, (rt_uint32_t)(u32TransferCnt * (u32DataWidth / 8)));
        }
#endif
    }

    result = rt_mutex_take(nu_pdma_memfun_actor_pool_lock, RT_WAITING_FOREVER);
    RT_ASSERT(result == RT_EOK);

    nu_pdma_memfun_actor_mask &= ~(1 << idx);

    result = rt_mutex_release(nu_pdma_memfun_actor_pool_lock);
    RT_ASSERT(result == RT_EOK);

    /* Fire actor */
    result = rt_sem_release(nu_pdma_memfun_actor_pool_sem);
    RT_ASSERT(result == RT_EOK);

    return ret;
}

rt_size_t nu_pdma_mempush(void *dest, void *src, rt_uint32_t data_width, unsigned int transfer_count)
{
    if (data_width == 8 || data_width == 16 || data_width == 32)
    {
        return nu_pdma_memfun(dest, src, data_width, transfer_count, eMemCtl_SrcInc_DstFix);
    }
    return 0;
}

void *nu_pdma_memcpy(void *dest, void *src, unsigned int count)
{
    int i = 0;
    rt_uint32_t u32Offset = 0;
    rt_uint32_t u32Remaining = count;

    for (i = 4; (i > 0) && (u32Remaining > 0); i >>= 1)
    {
        rt_uint32_t u32src = (rt_uint32_t)src + u32Offset;
        rt_uint32_t u32dest = (rt_uint32_t)dest + u32Offset;

        if (((u32src % i) == (u32dest % i)) &&
            ((u32src % i) == 0) &&
            (RT_ALIGN_DOWN(u32Remaining, i) >= i))
        {
            rt_uint32_t u32TXCnt = u32Remaining / i;
            if (u32TXCnt != nu_pdma_memfun((void *)u32dest, (void *)u32src, i * 8, u32TXCnt, eMemCtl_SrcInc_DstInc))
            {
                goto exit_nu_pdma_memcpy;
            }

            u32Offset += (u32TXCnt * i);
            u32Remaining -= (u32TXCnt * i);
        }
    }

    if (count == u32Offset)
    {
        return dest;
    }

exit_nu_pdma_memcpy:

    return RT_NULL;
}

/**
 * PDMA memfun actor initialization
 */
int rt_hw_pdma_memfun_init(void)
{
    nu_pdma_memfun_actor_init();
    return 0;
}
INIT_DEVICE_EXPORT(rt_hw_pdma_memfun_init);
