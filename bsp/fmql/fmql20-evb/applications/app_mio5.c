/*
 * MIO5 GPIO 输出：1ms 周期翻转（500us 高 + 500us 低）
 *
 * msh 命令：
 *   mio5 on    启动翻转
 *   mio5 off   停止（保持当前电平）
 *   mio5       查看状态
 *
 * 注意：MIO5 默认是 qspi0_io[3]，本程序会把它改成 GPIO；
 * 运行期间不要再访问 QSPI Flash。
 */
#include <rtthread.h>
#include <rtdevice.h>
#include "drv_gpio.h"

#if defined(BSP_USING_MIO5_TOGGLE)

#define MIO5_PIN            5
#define MIO5_HALF_US        500     /* 半周期 500us -> 1ms 周期 */

static volatile rt_bool_t mio5_run = RT_TRUE;
static rt_uint32_t mio5_toggles;

static void mio5_thread(void *param)
{
    (void)param;

    fmql20_mio5_as_gpio();
    rt_kprintf("[mio5] GPIO out, 1ms period (500us high / 500us low)\n");

    while (1)
    {
        if (mio5_run)
        {
            fmql20_gpio_write(MIO5_PIN, 1);
            fmql20_udelay(MIO5_HALF_US);
            fmql20_gpio_write(MIO5_PIN, 0);
            fmql20_udelay(MIO5_HALF_US);
            mio5_toggles++;
        }
        else
        {
            rt_thread_mdelay(10);
        }
    }
}

static int mio5(int argc, char **argv)
{
    if (argc >= 2)
    {
        if (rt_strcmp(argv[1], "on") == 0)
        {
            mio5_run = RT_TRUE;
            rt_kprintf("mio5 on\n");
        }
        else if (rt_strcmp(argv[1], "off") == 0)
        {
            mio5_run = RT_FALSE;
            fmql20_gpio_write(MIO5_PIN, 0);
            rt_kprintf("mio5 off\n");
        }
        else
        {
            rt_kprintf("usage: mio5 [on|off]\n");
        }
        return 0;
    }

    rt_kprintf("mio5: %s, level=%d, toggles=%u\n",
               mio5_run ? "running" : "stopped",
               fmql20_gpio_read(MIO5_PIN), mio5_toggles);
    rt_kprintf("  MIO_PIN_5=%08x DDR0=%08x DR0=%08x\n",
               *(volatile rt_uint32_t *)(FMQL20_SLCR_BASE + 0x714),
               *(volatile rt_uint32_t *)(FMQL20_GPIO_BASE + 0x04),
               *(volatile rt_uint32_t *)(FMQL20_GPIO_BASE + 0x00));
    return 0;
}
MSH_CMD_EXPORT(mio5, control MIO5 1ms toggle);

static int app_mio5_init(void)
{
    rt_thread_t tid = rt_thread_create("mio5", mio5_thread, RT_NULL,
                                       1024, 30, 10);
    if (tid != RT_NULL)
    {
        rt_thread_startup(tid);
    }
    return 0;
}
INIT_APP_EXPORT(app_mio5_init);
#endif /* BSP_USING_MIO5_TOGGLE */
