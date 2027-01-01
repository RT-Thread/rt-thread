/*
 * 1kHz 控制回路示例（绝对周期 + 抖动统计）
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rtthread.h>
#include <rtdevice.h>
#include <stdlib.h>

#include "board.h"

#define CTRL_PERIOD_MS      1
#define CTRL_PRIORITY       5
#define CTRL_STACK_SIZE     4096

struct ctrl_stat
{
    rt_uint32_t loops;
    rt_uint32_t overrun;
    rt_uint32_t max_jitter_us;
    rt_uint32_t last_jitter_us;
};

static struct ctrl_stat g_stat;
static rt_thread_t g_ctrl_tid = RT_NULL;
static volatile rt_bool_t g_ctrl_run = RT_FALSE;
static struct rt_mutex g_ctrl_lock;
static struct rt_semaphore g_ctrl_done;

static float g_y = 0.0f;
static float g_integral = 0.0f;
static float g_setpoint = 1.0f;

/* CNTP 时间戳（微秒） */
extern void fmql_gtimer_get_count(rt_uint32_t *lo, rt_uint32_t *hi);
extern rt_uint32_t fmql_gtimer_freq(void);

static rt_uint32_t now_us(void)
{
    rt_uint32_t lo, hi, freq;

    fmql_gtimer_get_count(&lo, &hi);
    freq = fmql_gtimer_freq();
    if (freq == 0)
    {
        freq = 24000000UL;
    }

    return (rt_uint32_t)(((rt_uint64_t)hi << 32 | lo) * 1000000ULL / freq);
}

static void control_thread(void *param)
{
    rt_tick_t next = rt_tick_get();
    rt_uint32_t t_us = now_us();
    const rt_tick_t period = rt_tick_from_millisecond(CTRL_PERIOD_MS);

    while (g_ctrl_run)
    {
        rt_uint32_t t0 = now_us();
        rt_uint32_t jitter;
        float err, u;

        /* 1. 采样（此处为仿真量，实际替换为传感器读取） */
        err = g_setpoint - g_y;

        /* 2. 控制律（PI） */
        g_integral += err * 0.001f;
        if (g_integral > 10.0f) g_integral = 10.0f;
        if (g_integral < -10.0f) g_integral = -10.0f;
        u = 2.0f * err + 1.0f * g_integral;

        /* 3. 输出（实际替换为 PWM / 总线写） */
        g_y += (u - g_y) * 0.01f;

        /* 4. 抖动统计 */
        t_us += CTRL_PERIOD_MS * 1000;
        jitter = (t0 > t_us) ? (t0 - t_us) : (t_us - t0);
        g_stat.last_jitter_us = jitter;
        if (jitter > g_stat.max_jitter_us)
        {
            g_stat.max_jitter_us = jitter;
        }
        g_stat.loops++;

        /* 5. 绝对周期等待；rt_thread_delay_until 自己推进 next。 */
        if (rt_thread_delay_until(&next, period) != RT_EOK)
        {
            g_stat.overrun++;
        }
    }

    /* 由控制线程自己清理状态并通知 stop，生命周期内不删除运行中的线程。 */
    rt_mutex_take(&g_ctrl_lock, RT_WAITING_FOREVER);
    g_ctrl_tid = RT_NULL;
    g_ctrl_run = RT_FALSE;
    rt_mutex_release(&g_ctrl_lock);
    rt_sem_release(&g_ctrl_done);
}

static int ctrl(int argc, char **argv)
{
    if (argc < 2)
    {
        rt_kprintf("usage: ctrl start|stop|stat|set <value>\n");
        return 0;
    }

    if (!rt_strcmp(argv[1], "start"))
    {
        rt_mutex_take(&g_ctrl_lock, RT_WAITING_FOREVER);
        if (g_ctrl_tid == RT_NULL)
        {
            g_ctrl_run = RT_TRUE;
            g_ctrl_tid = rt_thread_create("ctrl", control_thread, RT_NULL,
                                          CTRL_STACK_SIZE, CTRL_PRIORITY, 10);
            if (g_ctrl_tid == RT_NULL)
            {
                rt_kprintf("create ctrl thread failed\n");
                g_ctrl_run = RT_FALSE;
                rt_mutex_release(&g_ctrl_lock);
                return -1;
            }
            rt_thread_startup(g_ctrl_tid);
        }
        rt_mutex_release(&g_ctrl_lock);
        rt_kprintf("ctrl started (1kHz)\n");
    }
    else if (!rt_strcmp(argv[1], "stop"))
    {
        rt_bool_t was_running;

        rt_mutex_take(&g_ctrl_lock, RT_WAITING_FOREVER);
        was_running = (g_ctrl_tid != RT_NULL);
        g_ctrl_run = RT_FALSE;
        rt_mutex_release(&g_ctrl_lock);

        if (was_running)
        {
            /* 等线程退出等待点并完成自清理，不轮询也不强杀。 */
            rt_sem_take(&g_ctrl_done, RT_WAITING_FOREVER);
        }
        rt_kprintf("ctrl stopped\n");
    }
    else if (!rt_strcmp(argv[1], "stat"))
    {
        rt_kprintf("loops=%u overrun=%u jitter(last/max)=%u/%u us y=%.3f\n",
                   g_stat.loops, g_stat.overrun,
                   g_stat.last_jitter_us, g_stat.max_jitter_us, g_y);
    }
    else if (!rt_strcmp(argv[1], "set") && argc >= 3)
    {
        g_setpoint = (float)atof(argv[2]);
        rt_kprintf("setpoint=%.3f\n", g_setpoint);
    }
    else
    {
        rt_kprintf("unknown command\n");
    }

    return 0;
}
MSH_CMD_EXPORT(ctrl, control loop demo: ctrl start|stop|stat|set <value>);

static int ctrl_init(void)
{
    rt_mutex_init(&g_ctrl_lock, "ctrl", RT_IPC_FLAG_PRIO);
    rt_sem_init(&g_ctrl_done, "ctrl", 0, RT_IPC_FLAG_PRIO);
    return 0;
}
INIT_APP_EXPORT(ctrl_init);
