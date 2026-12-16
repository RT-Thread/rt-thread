/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.wdt"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#if defined(WDT0)
    #ifndef WDT
        #define WDT                     WDT0
    #endif
    #define WDT_IRQn                    WDT0_IRQn
#endif

#if !defined(WDT_MODULE) && defined(WDT0_MODULE)
    #define WDT_MODULE                  WDT0_MODULE
#endif

#if defined(CLK_CLKSEL1_WDTSEL_Pos)
    #define DRV_WDT_WDTSEL_Pos      CLK_CLKSEL1_WDTSEL_Pos
#elif defined(CLK_CLKSEL1_WDT0SEL_Pos)
    #define DRV_WDT_WDTSEL_Pos      CLK_CLKSEL1_WDT0SEL_Pos
#elif defined(CLK_WDTSEL_WDT0SEL_Pos)
    #define DRV_WDT_WDTSEL_Pos      CLK_WDTSEL_WDT0SEL_Pos
#elif defined(LPSCC_CLKSEL0_WDTSEL_Pos)
    #define DRV_WDT_WDTSEL_Pos      LPSCC_CLKSEL0_WDTSEL_Pos
#endif

#if defined(CLK_CLKSEL1_WDTSEL_LXT)
    #define DRV_WDT_WDTSEL_LXT      CLK_CLKSEL1_WDTSEL_LXT
#elif defined(CLK_CLKSEL1_WDT0SEL_LXT)
    #define DRV_WDT_WDTSEL_LXT      CLK_CLKSEL1_WDT0SEL_LXT
#elif defined(CLK_WDTSEL_WDT0SEL_LXT)
    #define DRV_WDT_WDTSEL_LXT      CLK_WDTSEL_WDT0SEL_LXT
#elif defined(LPSCC_CLKSEL0_WDTSEL_LXT)
    #define DRV_WDT_WDTSEL_LXT      LPSCC_CLKSEL0_WDTSEL_LXT
#endif

#if defined(CLK_CLKSEL1_WDTSEL_LIRC)
    #define DRV_WDT_WDTSEL_LIRC      CLK_CLKSEL1_WDTSEL_LIRC
#elif defined(CLK_CLKSEL1_WDT0SEL_LIRC)
    #define DRV_WDT_WDTSEL_LIRC      CLK_CLKSEL1_WDT0SEL_LIRC
#elif defined(CLK_WDTSEL_WDT0SEL_LIRC)
    #define DRV_WDT_WDTSEL_LIRC      CLK_WDTSEL_WDT0SEL_LIRC
#elif defined(LPSCC_CLKSEL0_WDTSEL_LIRC)
    #define DRV_WDT_WDTSEL_LIRC      LPSCC_CLKSEL0_WDTSEL_LIRC
#endif

#if defined(CLK_CLKSEL1_WDTSEL_HCLK_DIV2048)
    #define DRV_WDT_WDTSEL_HCLK_DIV2048      CLK_CLKSEL1_WDTSEL_HCLK_DIV2048
#elif defined(CLK_CLKSEL1_WDT0SEL_HCLK_DIV2048)
    #define DRV_WDT_WDTSEL_HCLK_DIV2048      CLK_CLKSEL1_WDT0SEL_HCLK_DIV2048
#elif defined(LPSCC_CLKSEL0_WDTSEL_HCLK1_DIV2048)
    #define DRV_WDT_WDTSEL_HCLK_DIV2048      LPSCC_CLKSEL0_WDTSEL_HCLK1_DIV2048
#endif

/* watchdog timer timeout look up table                                          */
/* clock = LIRC 32000Hz.                                                         */
/*                                                                               */
/*      working hz   toutsel     exp     cycles      timeout (s)                 */
/*      32000        0           4       16          0.0005                      */
/*                   1           6       64          0.0020                      */
/*                   2           8       256         0.0080                      */
/*                   3           10      1024        0.0320                      */
/*                   4           12      4096        0.1280                      */
/*                   5           14      16384       0.5120                      */
/*                   6           16      65536       2.0480                      */
/*                   7           18      262144      8.1920                      */
/*                   8           20      1048576     32.7680                     */
/* clock = LXT 32768Hz.                                                          */
/*                                                                               */
/*      working hz   toutsel     exp     cycles      timeout (s)                 */
/*      32768        0           4       16          0.0005                      */
/*                   1           6       64          0.0020                      */
/*                   2           8       256         0.0078                      */
/*                   3           10      1024        0.0313                      */
/*                   4           12      4096        0.1250                      */
/*                   5           14      16384       0.5000                      */
/*                   6           16      65536       2.0000                      */
/*                   7           18      262144      8.0000                      */
/*                   8           20      1048576     32.000                      */
/* Pick a suitable wdt timeout interval, it is a trade-off between the
   consideration of timeout accuracy and the system performance. The MIN_CYCLES
   parameter is a numerical value of the toutsel setting, and it must be set to
   a correct one which matches to the literal meaning of MIN_TOUTSEL. */
#define MIN_TOUTSEL                 (WDT_TIMEOUT_2POW10)
#define MIN_CYCLES                  (1024)

/* Macros to convert the value between the timeout interval and the soft time iterations. */
#define ROUND_TO_INTEGER(value)         ((int)(((value) * 10 + 5) / 10))
#define CONV_SEC_TO_IT(hz, secs)        (ROUND_TO_INTEGER((float)((secs) * (hz)) / (float)(MIN_CYCLES)))
#define CONV_IT_TO_SEC(hz, iterations)  (ROUND_TO_INTEGER((float)((iterations) * (MIN_CYCLES)) / (float)(hz)))

/* Types / Structures ---------------------------------------------------------*/
struct soft_time_handle
{
    int clock_hz;
    int wanted_sec;
    int report_sec;
    int left_iterations;
    int full_iterations;
    rt_bool_t expired;
    rt_bool_t feed_dog;
};

typedef volatile struct soft_time_handle soft_time_handle_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t wdt_init(rt_watchdog_t *dev);
static rt_err_t wdt_control(rt_watchdog_t *dev, int cmd, void *args);
static rt_uint32_t wdt_get_module_clock(void);
static rt_uint32_t wdt_get_working_hz(void);
static void soft_time_init(soft_time_handle_t *const soft_time);
static void soft_time_setup(rt_uint32_t wanted_sec, rt_uint32_t hz, soft_time_handle_t *const soft_time);
static void soft_time_feed_dog(soft_time_handle_t *const soft_time);
#if defined(RT_USING_PM)
    static rt_err_t wdt_pm_suspend(const struct rt_device *device, rt_uint8_t mode);
    static void wdt_pm_resume(const struct rt_device *device, rt_uint8_t mode);
    static rt_err_t wdt_pm_frequency_change(const struct rt_device *device, rt_uint8_t mode);
    static void soft_time_frequency_change(rt_uint32_t new_hz, soft_time_handle_t *const soft_time);
#endif

/* Static Variables ----------------------------------------------------------*/
static soft_time_handle_t soft_time;
static struct rt_watchdog_device device_wdt;
static struct rt_watchdog_ops ops_wdt =
{
    .init = wdt_init,
    .control = wdt_control,
};
#if defined(RT_USING_PM)
static rt_bool_t s_wdt_was_enabled = RT_FALSE;

static struct rt_device_pm_ops device_pm_ops =
{
    .suspend = wdt_pm_suspend,
    .resume = wdt_pm_resume,
    .frequency_change = wdt_pm_frequency_change
};
#endif

/* Functions Implementation --------------------------------------------------*/

#if defined(RT_USING_PM)

/* device pm suspend() entry. */
static rt_err_t wdt_pm_suspend(const struct rt_device *device, rt_uint8_t mode)
{
    switch (mode)
    {
    case PM_SLEEP_MODE_NONE:
    case PM_SLEEP_MODE_IDLE:
    case PM_SLEEP_MODE_STANDBY:
    case PM_SLEEP_MODE_SHUTDOWN:
        break;

    case PM_SLEEP_MODE_LIGHT:
    case PM_SLEEP_MODE_DEEP:
        s_wdt_was_enabled = (WDT->CTL & WDT_CTL_WDTEN_Msk) ? RT_TRUE : RT_FALSE;
        if (s_wdt_was_enabled)
        {
            WDT->CTL &= ~WDT_CTL_WDTEN_Msk;
        }
        break;

    default:
        break;
    }

    return (int)RT_EOK;
}
static void wdt_pm_resume(const struct rt_device *device, rt_uint8_t mode)
{
    switch (mode)
    {
    case PM_SLEEP_MODE_NONE:
    case PM_SLEEP_MODE_IDLE:
    case PM_SLEEP_MODE_STANDBY:
    case PM_SLEEP_MODE_SHUTDOWN:
        break;

    case PM_SLEEP_MODE_LIGHT:
    case PM_SLEEP_MODE_DEEP:
        if (s_wdt_was_enabled)
        {
            WDT->CTL |= WDT_CTL_WDTEN_Msk;
        }
        break;

    default:
        break;
    }
}
static rt_err_t wdt_pm_frequency_change(const struct rt_device *device, rt_uint8_t mode)
{
#if defined(DRV_WDT_WDTSEL_HCLK_DIV2048)
    rt_uint32_t clk, new_hz;

    new_hz = wdt_get_working_hz();
    clk = wdt_get_module_clock();

    if (clk == DRV_WDT_WDTSEL_HCLK_DIV2048)
    {
        if (new_hz == soft_time.clock_hz)
            return (int)(RT_EOK);

        /* frequency change occurs in critical section */
        soft_time_frequency_change(new_hz, &soft_time);
    }
#endif

    return (int)(RT_EOK);
}

static void soft_time_frequency_change(rt_uint32_t new_hz, soft_time_handle_t *const soft_time)
{
    rt_base_t level;
    soft_time_handle_t new_time;
    rt_bool_t corner_case = RT_FALSE;

    level = rt_hw_interrupt_disable();

    if (soft_time->clock_hz <= 0 || new_hz == 0U)
    {
        rt_hw_interrupt_enable(level);
        return;
    }

    new_time.clock_hz = (int)new_hz;
    new_time.feed_dog = soft_time->feed_dog;
    new_time.expired = soft_time->expired;
    new_time.wanted_sec = soft_time->wanted_sec;
    new_time.full_iterations = CONV_SEC_TO_IT(new_hz, soft_time->wanted_sec);
    new_time.report_sec = CONV_IT_TO_SEC(new_hz, new_time.full_iterations);

    new_time.left_iterations = ROUND_TO_INTEGER((float)soft_time->left_iterations *
                               (float)new_hz / (float)soft_time->clock_hz);

    if ((new_time.left_iterations == 0) && (soft_time->left_iterations > 0))
    {
        new_time.left_iterations++;;
        corner_case = RT_TRUE;
    }

    *soft_time = new_time;
    rt_hw_interrupt_enable(level);

    if (corner_case)
    {
        LOG_W("pm frequency change cause wdt internal left iterations convert to 0.\r  \
               wdt driver will add another 1 iteration for this corner case.");
    }
}
#endif

static void hw_wdt_init(void)
{
    if (WDT_GET_RESET_FLAG(WDT))
    {
        LOG_W("System re-boots from watchdog timer reset.");
        WDT_CLEAR_RESET_FLAG(WDT);
    }

    NVIC_EnableIRQ(WDT_IRQn);
}
int rt_hw_wdt_init(void)
{
    rt_err_t ret;

    hw_wdt_init();

    device_wdt.ops = &ops_wdt;
    ret = rt_hw_watchdog_register(&device_wdt, "wdt", RT_DEVICE_FLAG_RDWR, RT_NULL);
#if defined(RT_USING_PM)
    if (ret == RT_EOK)
    {
        rt_pm_device_register((struct rt_device *)&device_wdt, &device_pm_ops);
    }
#endif

    return (int)ret;
}
INIT_BOARD_EXPORT(rt_hw_wdt_init);

/* Register rt-thread device.init() entry. */
static rt_err_t wdt_init(rt_watchdog_t *dev)
{
    soft_time_init(&soft_time);
    hw_wdt_init();

    return RT_EOK;
}

static rt_uint32_t wdt_get_module_clock(void)
{
    return (CLK_GetModuleClockSource(WDT_MODULE) << DRV_WDT_WDTSEL_Pos);
}

static rt_uint32_t wdt_get_working_hz(void)
{
    rt_uint32_t clk, hz = 0;

    clk = wdt_get_module_clock();

    switch (clk)
    {

    case DRV_WDT_WDTSEL_LIRC:
        hz = __LIRC;
        break;

    case DRV_WDT_WDTSEL_LXT:
        hz = __LXT;
        break;

#if defined(DRV_WDT_WDTSEL_HCLK_DIV2048)
    case DRV_WDT_WDTSEL_HCLK_DIV2048:
        hz = CLK_GetHCLKFreq() / 2048;
        break;
#endif

    default:
        break;
    }

    return hz;
}

static void soft_time_init(soft_time_handle_t *const soft_time)
{
    rt_memset((void *)soft_time, 0, sizeof(struct soft_time_handle));
}

static void soft_time_setup(rt_uint32_t wanted_sec, rt_uint32_t hz, soft_time_handle_t *const soft_time)
{
    rt_base_t level;

    level = rt_hw_interrupt_disable();

    soft_time->expired = RT_FALSE;
    soft_time->feed_dog = RT_FALSE;
    soft_time->wanted_sec = wanted_sec;
    soft_time->full_iterations = CONV_SEC_TO_IT(hz, wanted_sec);
    soft_time->left_iterations = soft_time->full_iterations;
    soft_time->report_sec = CONV_IT_TO_SEC(hz, soft_time->full_iterations);
    soft_time->clock_hz = hz;

    rt_hw_interrupt_enable(level);
}

static void soft_time_feed_dog(soft_time_handle_t *const soft_time)
{
    soft_time->feed_dog = RT_TRUE;
}
static rt_err_t wdt_control(rt_watchdog_t *dev, int cmd, void *args)
{
    rt_uint32_t wanted_sec, hz;
    rt_uint32_t *buf;
    rt_err_t ret = RT_EOK;

    if (dev == RT_NULL)
        return -(RT_EINVAL);

    hz = wdt_get_working_hz();

    switch (cmd)
    {
    case RT_DEVICE_CTRL_WDT_GET_TIMEOUT:

        if (args == RT_NULL)
        {
            ret = -RT_EINVAL;
            break;
        }

        buf = (rt_uint32_t *)args;
        *buf = soft_time.report_sec;
        break;

    case RT_DEVICE_CTRL_WDT_SET_TIMEOUT:

        if (args == RT_NULL)
        {
            ret = -RT_EINVAL;
            break;
        }

        wanted_sec = *((rt_uint32_t *)args);

        if (wanted_sec == 0U || hz == 0U)
        {
            ret = -RT_EINVAL;
            break;
        }

        soft_time_setup(wanted_sec, hz, &soft_time);
        break;

    case RT_DEVICE_CTRL_WDT_GET_TIMELEFT:
    {
        rt_base_t level;
        int left_it;

        if (args == RT_NULL)
        {
            ret = -RT_EINVAL;
            break;
        }

        if (hz == 0U)
        {
            ret = -RT_ERROR;
            break;
        }

        level = rt_hw_interrupt_disable();
        left_it = soft_time.left_iterations;
        rt_hw_interrupt_enable(level);

        if (left_it < 0)
        {
            left_it = 0;
        }

        buf = (rt_uint32_t *)args;
        *buf = (rt_uint32_t)CONV_IT_TO_SEC(hz, left_it);
        break;
    }

    case RT_DEVICE_CTRL_WDT_KEEPALIVE:

        /* Make a mark that the application has fed the watchdog. */
        soft_time_feed_dog(&soft_time);
        break;

    case RT_DEVICE_CTRL_WDT_START:

        WDT_RESET_COUNTER(WDT);
        WDT_Open(WDT, MIN_TOUTSEL, WDT_RESET_DELAY_1026CLK, TRUE, TRUE);
        WDT_EnableInt(WDT);
        break;

    case RT_DEVICE_CTRL_WDT_STOP:

        WDT_Close(WDT);
        break;

    default:
        ret = -RT_ERROR;
    }

    return ret;
}
void WDT_IRQHandler(void)
{
    rt_interrupt_enter();

    /* Clear wdt interrupt flag */
    if (WDT_GET_TIMEOUT_INT_FLAG(WDT))
    {
        WDT_CLEAR_TIMEOUT_INT_FLAG(WDT);
    }
    if (WDT_GET_TIMEOUT_WAKEUP_FLAG(WDT))
    {
        WDT_CLEAR_TIMEOUT_WAKEUP_FLAG(WDT);
    }

    /* The soft time has not reached the configured timeout yet. Clear the wdt counter
       any way to prevent the system from hardware wdt reset. */
    if (soft_time.left_iterations > 0)
    {
        soft_time.left_iterations--;
        WDT_RESET_COUNTER(WDT);
    }

    /* The soft time reaches the configured timeout boundary. Clear the wdt
       counter if he application has fed the dog at least once until now. */
    else
    {
        if ((soft_time.feed_dog) && (!soft_time.expired))
        {
            WDT_RESET_COUNTER(WDT);
            soft_time.feed_dog =  RT_FALSE;
            soft_time.left_iterations = soft_time.full_iterations;
        }
        else
        {
            /* Application does not feed the dog in time. */
            soft_time.expired = RT_TRUE;
        }
    }

    rt_interrupt_leave();
}

void WDT0_IRQHandler(void)
{
    WDT_IRQHandler();
}

